#include <systems/audio_system.h>

#include <algorithm>

using namespace Halley;

class AudioSystem final : public AudioSystemBase<AudioSystem>, public IAudioSystemInterface {
public:
	void preInit()
	{
		getWorld().setInterface(static_cast<IAudioSystemInterface*>(this));
	}

	void init()
	{
		if (auto* devService = tryGetDevService()) {
			initConsoleCommands(*devService);

			if (devService->isDevMode()) {
				devService->loadAudioEventLogging(*getAPI().audio);
			}
		}
	}

	void onEntitiesAdded(Span<SourceFamily> es)
	{
		for (auto& e: es) {
			initSource(e);
		}
	}

	void onEntitiesRemoved(Span<SourceFamily> es)
	{
		for (auto& e: es) {
			deInitSource(e);
		}
	}

	void onEntitiesReloaded(Span<SourceFamily*> es)
	{
		for (auto& e: es) {
			if (!e->audioSource.emitter) {
				initSource(*e);
			}
		}
	}

	void update(Time t)
	{
		if (!getWorld().isBackground()) {
			updateListeners(t);
			updateSources(t);
		}
	}

	void onMessageReceived(const PlayNetworkSoundSystemMessage& msg) override
	{
		AudioSystemPlayOptions options;
		options.ignoreEmitter = msg.ignoreEmitter;
		if (msg.emitter.isValid()) {
			doPlayAudio(msg.event, msg.emitter, options, true);
		} else if (msg.position) {
			doPlayAudio(msg.event, *msg.position, std::nullopt, options, true);
		}
	}

	AudioEventNetworkScope resolveScope(const String& eventId, AudioEventNetworkScope scope) const
	{
		if (scope != AudioEventNetworkScope::Auto) {
			return scope;
		}

		if (const auto event = getResources().tryGet<AudioEvent>(eventId)) {
			for (const auto& action : event->getActions()) {
				if (action->getScope() == AudioEventScope::Global) {
					return AudioEventNetworkScope::Local;
				}
			}
			return AudioEventNetworkScope::All;
		}

		return AudioEventNetworkScope::Local;
	}

	void playAudio(const String& eventId, EntityId entityId, AudioSystemPlayOptions options, AudioEventNetworkScope scope) override
	{
		if (entityId.isValid() && !getWorld().tryGetEntity(entityId).isValid()) {
			Logger::logError("Trying to play audio event \"" + eventId + "\" on entity " + entityId.toDetailedString() + ", but entity was not found.", true);
			return;
		}

		scope = resolveScope(eventId, scope);

		if (scope == AudioEventNetworkScope::Local || scope == AudioEventNetworkScope::All) {
			doPlayAudio(eventId, entityId, options, false);
		}
		if (scope == AudioEventNetworkScope::Remote || scope == AudioEventNetworkScope::All) {
			sendMessage(PlayNetworkSoundSystemMessage(entityId, getPosition(entityId), eventId, options.ignoreEmitter), {}, SystemMessageDestination(SystemMessageDestinationType::RemoteClients));
		}
	}

	void playAudio(const String& eventId, WorldPosition position, std::optional<AudioRegionId> regionId, AudioSystemPlayOptions options, AudioEventNetworkScope scope) override
	{
		scope = resolveScope(eventId, scope);

		if (scope == AudioEventNetworkScope::Local || scope == AudioEventNetworkScope::All) {
			doPlayAudio(eventId, position, regionId, options, false);
		}
		if (scope == AudioEventNetworkScope::Remote || scope == AudioEventNetworkScope::All) {
			sendMessage(PlayNetworkSoundSystemMessage(EntityId(), position, eventId, options.ignoreEmitter), {}, SystemMessageDestination(SystemMessageDestinationType::RemoteClients));
		}
	}

	void doPlayAudio(const String& eventId, EntityId entityId, AudioSystemPlayOptions options, bool fromNetwork)
	{
		AudioEventOptions eventOptions;
		eventOptions.fromNetwork = fromNetwork;

		if (!entityId.isValid()) {
			// No entity passed
			getAPI().audio->postEvent(eventId, eventOptions);
			return;
		}

		if (!options.ignoreEmitter) {
			if (const auto* source = sourceFamily.tryFind(entityId)) {
				getAPI().audio->postEvent(eventId, source->audioSource.emitter, eventOptions);
				return;
			}
		}

		// Not using an emitter, try playing at the position of entity
		// Entities that have no position will not play the audio (they could be very far away)
		if (auto pos = getPosition(entityId)) {
			doPlayAudio(eventId, *pos, findRegion(*pos), options, fromNetwork);
		}
	}

	void doPlayAudio(const String& eventId, WorldPosition position, std::optional<AudioRegionId> regionId, AudioSystemPlayOptions options, bool fromNetwork)
	{
		AudioEventOptions eventOptions;
		eventOptions.fromNetwork = fromNetwork;

		auto emitter = getAPI().audio->createEmitter(AudioPosition::makePositional(position.pos));
		if (regionId) {
			emitter->setRegion(*regionId);
		} else {
			emitter->setRegion(findRegion(position).value_or(0));
		}
		emitter->detach();
		getAPI().audio->postEvent(eventId, emitter, eventOptions);
	}

	void setVariable(EntityId entityId, const String& variableName, float value) override
	{
		if (const auto* source = sourceFamily.tryFind(entityId)) {
			if (source->audioSource.emitter) {
				source->audioSource.emitter->setVariable(variableName, value);
			}
		}
	}

	void setGlobalVariable(const String& variableName, float value) override
	{
		getAPI().audio->getGlobalEmitter()->setVariable(variableName, value);
	}

	void setSwitch(EntityId entityId, const String& switchName, const String& value) override
	{
		if (const auto* source = sourceFamily.tryFind(entityId)) {
			if (source->audioSource.emitter) {
				source->audioSource.emitter->setSwitch(switchName, value);
			}
		}
	}

	void setGlobalSwitch(const String& switchName, const String& value) override
	{
		getAPI().audio->getGlobalEmitter()->setSwitch(switchName, value);
	}

	std::optional<String> getSourceName(AudioEmitterId id) const override
	{
		for (const auto& source: sourceFamily) {
			if (source.audioSource.emitter && source.audioSource.emitter->getId() == id) {
				return getWorld().getEntity(source.entityId).getName();
			}
		}

		for (auto& f: emitterNameLookups) {
			if (auto value = f(id)) {
				return *value;
			}
		}

		return std::nullopt;
	}

	String getRegionName(AudioRegionId id) const override
	{
		return getAPI().audio->getRegionName(id);
	}

	std::optional<AudioRegionId> findRegion(WorldPosition pos)
	{
		if (regionLookup) {
			return regionLookup(pos);
		}
		return std::nullopt;
	}

	void setRegionLookup(std::function<AudioRegionId(WorldPosition pos)> f) override
	{
		regionLookup = f;
	}

	void addEmitterNameLookup(std::function<std::optional<String>(AudioEmitterId)> f) override
	{
		emitterNameLookups += std::move(f);
	}

private:
	std::function<AudioRegionId(WorldPosition pos)> regionLookup;
	Vector<std::function<std::optional<String>(AudioEmitterId)>> emitterNameLookups;
	
	void updateListeners(Time t)
	{
		AudioAPI& audio = *getAPI().audio;
		for (auto& listener: listenerFamily) {
			const auto pos = Vector3f(listener.transform2D.getGlobalPosition());
			const auto lastPos = listener.audioListener.lastPos;
			const auto deltaPos = pos - lastPos;
			const auto vel = deltaPos.length() < 15.0f ? deltaPos / static_cast<float>(std::max(t, 0.0001)) : Vector3f();
			listener.audioListener.velAverage.add(vel);
			listener.audioListener.lastPos = pos;
			audio.setListener(AudioListenerData(lastPos, listener.audioListener.velAverage.getMean(), listener.audioListener.referenceDistance, listener.audioListener.speedOfSound, listener.audioListener.regions));
		}
	}

	AudioPosition getAudioPosition(SourceFamily& e, Vector3f vel)
	{
		const auto attenuation = AudioAttenuation(e.audioSource.rangeMin, e.audioSource.rangeMax, e.audioSource.rollOff, e.audioSource.curve);
		const auto pos = e.transform2D.getGlobalPosition() + e.audioSource.offset;

		if (e.audioSource.polygon.isValid()) {
			return AudioPosition::makePositional(pos, e.audioSource.polygon, attenuation, vel.xy());
		} else {
			return AudioPosition::makePositional(Vector3f(pos), attenuation, vel);
		}
	}

	void initSource(SourceFamily& e)
	{
		AudioAPI& audio = *getAPI().audio;
		e.audioSource.emitter = getAPI().audio->createEmitter(getAudioPosition(e, {}));
		if (e.audioSource.event) {
			audio.postEvent(e.audioSource.event.get(), e.audioSource.emitter);
		}
	}

	void deInitSource(SourceFamily& e)
	{
		e.audioSource.emitter = {};
	}

	void updateSources(Time t)
	{
		t = std::max(t, 0.00001);

		for (auto& source: sourceFamily) {
			Vector3f vel;
			const auto pos = Vector3f(source.transform2D.getGlobalPosition());
			const auto lastPos = source.audioSource.lastPos;
			source.audioSource.lastPos = pos;
			source.audioSource.moved = pos != lastPos;

			if (source.velocity) {
				vel = Vector3f(source.velocity->velocity, 0);
			} else if (source.audioSource.canAutoVel) {
				vel = (pos - lastPos) / static_cast<float>(t);
			}

			if (source.audioSource.emitter) {
				source.audioSource.emitter->setPosition(getAudioPosition(source, vel));
			}

			if (source.audioSource.event) {
				//source.audioSource.event->markBackgroundLoaded();
			}
		}
	}

	std::optional<WorldPosition> getPosition(EntityId entityId)
	{
		auto e = getWorld().tryGetEntity(entityId);
		if (e.isValid()) {
			if (const auto* transform2d = e.tryGetComponent<Transform2DComponent>(entityId)) {
				return transform2d->getWorldPosition();
			}
		}
		return {};
	}

	void initConsoleCommands(DevService& devService)
	{
		devService.getConsoleCommands().addCommand("audioLogEvents", [=, this] (Vector<String> args) -> String {
			if (auto* audio = getAPI().audio) {
				std::optional<String> prefix;
				if (!args.empty()) {
					prefix = args[0];
				}

				auto* devService = tryGetDevService();

				if (audio->getEventLogging() && !prefix) {
					audio->setEventLogging(std::nullopt);
					if (devService) {
						devService->setAudioEventLogging(std::nullopt);
					}
					return "Audio log disabled.";
				} else {
					audio->setEventLogging(LoggerLevel::Dev, prefix);
					if (devService) {
						devService->setAudioEventLogging(LoggerLevel::Dev, prefix);
					}
					return prefix ? "Audio log enabled for " + *prefix + "." : "Audio log enabled.";
				}
			} else {
				return "No audio subsystem.";
			}
		}, { UIDebugConsoleSyntax::Variant(), {{"prefix", "Halley::String "}}});
	}
};

REGISTER_SYSTEM(AudioSystem)
