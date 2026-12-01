#include "halley/audio/audio_facade.h"

#include "audio_emitter_handle_impl.h"
#include "audio_engine.h"
#include "audio_handle_impl.h"
#include "audio_region_handle_impl.h"
#include "halley/support/console.h"
#include "halley/support/logger.h"
#include "halley/resources/resources.h"
#include "halley/audio/audio_event.h"
#include "halley/properties/game_properties.h"

using namespace Halley;

namespace {
	// The command queue is filled every update, and only drained when the audio thread runs.
	// Therefore its size must be > (logicFPS / audioFPS).
	// Because audio can run as low as 10 fps (for a >4096 sample buffer), and logic could conceivably be over 1000 fps,
	// this should be at least 100. Here I choose 256 as a safe number.
	constexpr size_t commandQueueSize = 256;

	// These, on the other hand, flow the other direction, so they can be much more relaxed
	constexpr size_t exceptionQueueSize = 16;
	constexpr size_t finishedSoundsQueueSize = 16;
	constexpr size_t debugInfoQueueSize = 16;
}

AudioFacade::AudioFacade(AudioOutputAPI& o, SystemAPI& system)
	: output(o)
	, system(system)
	, running(false)
	, started(false)
	, commandQueue(commandQueueSize)
	, exceptions(exceptionQueueSize)
	, finishedSoundsQueue(finishedSoundsQueueSize)
	, ownAudioThread(o.needsAudioThread())
	, curEmitterId(1)
	, audioDebugData(debugInfoQueueSize)
{
}

AudioFacade::~AudioFacade()
{
	AudioFacade::stopPlayback();
}

void AudioFacade::setResources(Resources& res)
{
	resources = &res;
}

void AudioFacade::init()
{
	Logger::logInfo("\nInitializing audio...\nAudio devices available:");
	int i = 0;
	for (auto& device: getAudioDevices()) {
		String specStr;
		if (auto spec = device->getPreferredSpec()) {
			specStr = ", " + toString(spec->numChannels) + "ch, " + spec->sampleRate + " Hz";
		}
		Logger::logInfo("\t" + toString(i++) + ": " + device->getName() + specStr);
	}
}

void AudioFacade::deInit()
{
	stopPlayback();
}

Vector<std::unique_ptr<const AudioDevice>> AudioFacade::getAudioDevices()
{
	return output.getAudioDevices();
}

void AudioFacade::startPlayback(int deviceNumber)
{
	doStartPlayback(deviceNumber, true);
}

void AudioFacade::doStartPlayback(int deviceNumber, bool createEngine)
{
	if (createEngine && started) {
		stopPlayback();
	}

	auto devices = getAudioDevices();
	if (int(devices.size()) > deviceNumber) {
		if (createEngine) {
			engine = std::make_unique<AudioEngine>();
		}

		AudioSpec format;
		format.bufferSize = 512;
		format.format = AudioSampleFormat::Float;
		format.numChannels = 2;
		format.sampleRate = 48000;

		try {
			audioSpec = output.openAudioDevice(format, devices.at(deviceNumber).get(), [this]() { onNeedBuffer(); });
			started = true;
			lastDeviceNumber = deviceNumber;

			Logger::logInfo("Audio Playback started.");
			Logger::logInfo(String("\tDevice: ") + devices.at(deviceNumber)->getName() + " [" + deviceNumber + "]");
			Logger::logInfo(String("\tSample rate: ") + audioSpec.sampleRate);
			Logger::logInfo(String("\tChannels: ") + audioSpec.numChannels);
			Logger::logInfo(String("\tFormat: ") + toString(audioSpec.format));
			Logger::logInfo(String("\tBuffer size: ") + audioSpec.bufferSize);

			resumePlayback();
		} catch (...) {
			// Unable to open audio device
		}
	}
}

void AudioFacade::stopPlayback()
{
	if (started) {
		pausePlayback();
		musicTracks.clear();
		engine.reset();
		output.closeAudioDevice();
		commandQueue.clear();
		outbox.clear();
		inbox.clear();
		started = false;
	}
}

void AudioFacade::resumePlayback()
{
	if (started) {
		if (running) {
			pausePlayback();
		}

		engine->start(audioSpec, output, getAudioProperties());
		running = true;

		if (ownAudioThread) {
			audioThread = system.createThread("Audio", ThreadPriority::VeryHigh, [this]() { run(); });
		}

		output.startPlayback();
	}
}

void AudioFacade::pausePlayback()
{
	if (running) {
		running = false;
		engine->pause();

		if (ownAudioThread) {
			audioThread.join();
			audioThread = {};
		}

		output.stopPlayback();
	}
}

void AudioFacade::onSuspend()
{
	pausePlayback();
}

void AudioFacade::onResume()
{
	doStartPlayback(lastDeviceNumber, false);
}

int64_t AudioFacade::getLastTimeElapsed() const
{
	return running ? engine->getLastTimeElapsed() : 0;
}

std::optional<AudioSpec> AudioFacade::getAudioSpec() const
{
	return running ? audioSpec : std::optional<AudioSpec>();
}

void AudioFacade::setBufferSizeController(std::shared_ptr<IAudioBufferSizeController> controller)
{
	enqueue([=, this]() {
		engine->setBufferSizeController(controller);
	});
}

void AudioFacade::setDebugListener(IAudioDebugDataListener* listener)
{
	debugListener = listener;
	const bool enabled = listener != nullptr;
	enqueue([=, this]() {
		engine->setGenerateDebugData(enabled);
	});
}

void AudioFacade::setEventLogging(std::optional<LoggerLevel> level, std::optional<String> prefix)
{
	this->eventLogging = level;
	this->eventLoggingPrefix = prefix;
	enqueue([=, this]() {
		engine->setEventLogging(level, prefix);
	});
}

std::optional<LoggerLevel> AudioFacade::getEventLogging() const
{
	return eventLogging;
}

std::optional<String> AudioFacade::getEventLoggingPrefix() const
{
	return eventLoggingPrefix;
}

void AudioFacade::resetObjectLimits()
{
	enqueue([=, this]() {
		engine->resetObjectLimits();
	});
}

void AudioFacade::resetBuses()
{
	enqueue([=, this]() {
		engine->resetBuses();
	});
}

Future<void> AudioFacade::runOnAudioThread(std::function<void()> f)
{
	Promise<void> promise;
	auto future = promise.getFuture();

	if (commandQueue.canWrite(1)) {
		auto action = [f = std::move(f), promise = std::move(promise)]() mutable {
			f();
			promise.set();
		};
		Vector<std::function<void()>> as;
		as += std::move(action);
		commandQueue.writeOne(std::move(as));
	} else {
		promise.set();
	}

	return future;
}


AudioEmitterHandle AudioFacade::createEmitter(AudioPosition position)
{
	const auto emitterId = curEmitterId++;

	enqueue([=, this]() {
		engine->createEmitter(emitterId, position, false);
	});

	return std::make_shared<AudioEmitterHandleImpl>(*this, emitterId, position, true);
}

AudioEmitterHandle AudioFacade::getGlobalEmitter()
{
	return std::make_shared<AudioEmitterHandleImpl>(*this, 0, AudioPosition::makeFixed(), false);
}

AudioRegionHandle AudioFacade::createRegion(const String& name)
{
	const auto regionId = curRegionId++;

	enqueue([=, this]() {
		engine->createRegion(regionId, name);
	});

	regionNames[regionId] = name;

	return std::make_shared<AudioRegionHandleImpl>(*this, regionId);
}

String AudioFacade::getRegionName(AudioRegionId id)
{
	if (auto iter = regionNames.find(id); iter != regionNames.end()) {
		return iter->second;
	}
	return "<Unknown>";
}

AudioHandle AudioFacade::postEvent(const String& name, AudioEventOptions options)
{
	return doPostEvent(name, 0, options);
}

AudioHandle AudioFacade::postEvent(const String& name, AudioEmitterHandle emitter, AudioEventOptions options)
{
	if (!emitter) {
		Logger::logWarning("Cannot post event \"" + name + "\" to invalid emitter.");
		return std::make_shared<AudioHandleImpl>(*this, curEventId++, 0);
	}
	return doPostEvent(name, emitter->getId(), options);
}

AudioHandle AudioFacade::postEvent(std::shared_ptr<const AudioEvent> event, AudioEventOptions options)
{
	return doPostEvent(std::move(event), 0, options);
}

AudioHandle AudioFacade::postEvent(std::shared_ptr<const AudioEvent> event, AudioEmitterHandle emitter, AudioEventOptions options)
{
	if (!emitter) {
		Logger::logError("Cannot post event \"" + event->getAssetId() + "\" to invalid emitter.");
		return std::make_shared<AudioHandleImpl>(*this, curEventId++, 0);
	}
	return doPostEvent(std::move(event), emitter->getId(), options);
}

AudioHandle AudioFacade::doPostEvent(std::shared_ptr<const AudioEvent> event, AudioEmitterId emitterId, AudioEventOptions options)
{
	const auto id = curEventId++;

	enqueue([this, event = std::move(event), id, emitterId, options] {
		engine->postEvent(id, *event, emitterId, options);
	});
	playingSounds.push_back(id);

	return std::make_shared<AudioHandleImpl>(*this, id, emitterId);
}

AudioHandle AudioFacade::doPostEvent(const String& name, AudioEmitterId emitterId, AudioEventOptions options)
{
	if (auto event = resources->tryGet<AudioEvent>(name)) {
		return doPostEvent(std::move(event), emitterId, options);
	} else {
		Logger::logError("Unknown audio event: \"" + name + "\"");
		const auto id = curEventId++;
		return std::make_shared<AudioHandleImpl>(*this, id, emitterId);
	}
}

AudioHandle AudioFacade::play(std::shared_ptr<const IAudioClip> clip, AudioEmitterHandle emitter, float volume, bool loop, String busId, AudioFade fade)
{
	uint32_t id = curEventId++;
	const auto emitterId = emitter ? emitter->getId() : 0;

	if (!clip) {
		Logger::logError("Attempting to play an empty AudioClip reference");
		return std::make_shared<AudioHandleImpl>(*this, id, emitterId);
	}

	enqueue([=, this, busId = std::move(busId)] () {
		engine->play(id, clip, emitterId, volume, loop, busId, fade);
	});
	playingSounds.push_back(id);

	return std::make_shared<AudioHandleImpl>(*this, id, emitterId);
}

AudioHandle AudioFacade::play(std::shared_ptr<const AudioObject> audioObject, AudioEmitterHandle emitter, float volume, AudioFade fade)
{
	uint32_t id = curEventId++;
	const auto emitterId = emitter ? emitter->getId() : 0;
	
	if (!audioObject) {
		Logger::logError("Attempting to play an empty AudioObject reference");
		return std::make_shared<AudioHandleImpl>(*this, id, emitterId);
	}

	enqueue([=, this] () {
		engine->play(id, audioObject, emitterId, volume, fade);
	});
	playingSounds.push_back(id);

	return std::make_shared<AudioHandleImpl>(*this, id, emitterId);
}

AudioHandle AudioFacade::postEvent(const String& name, AudioPosition position, AudioEventOptions options)
{
	const auto id = curEventId++;
	const auto emitterId = curEmitterId++;

	if (resources->exists<AudioEvent>(name)) {
		const auto event = resources->get<AudioEvent>(name);
		enqueue([=, this]() {
			engine->createEmitter(emitterId, position, true);
			engine->postEvent(id, *event, emitterId, options);
		});
	} else {
		Logger::logError("Unknown audio event: \"" + name + "\"");
	}

	playingSounds.push_back(id);
	return std::make_shared<AudioHandleImpl>(*this, id, emitterId);
}

AudioHandle AudioFacade::play(std::shared_ptr<const IAudioClip> clip, AudioPosition position, float volume, bool loop)
{
	uint32_t id = curEventId++;
	const auto emitterId = curEmitterId++;

	enqueue([=, this] () {
		engine->createEmitter(emitterId, position, true);
		engine->play(id, clip, emitterId, volume, loop, "", {});
	});
	playingSounds.push_back(id);
	return std::make_shared<AudioHandleImpl>(*this, id, emitterId);
}

AudioHandle AudioFacade::playMusic(const String& eventName, int track, float fadeInTime)
{
	stopMusic(track, 0.5f);
	auto handle = postEvent(eventName, AudioPosition::makeFixed());
	musicTracks[track] = handle;

	handle->play(AudioFade(fadeInTime, AudioFadeCurve::Linear));

	return handle;
}

AudioHandle AudioFacade::getMusic(int track)
{
	auto iter = musicTracks.find(track);
	if (iter != musicTracks.end()) {
		return iter->second;
	} else {
		return AudioHandle();
	}
}

void AudioFacade::stopMusic(int track, float fadeOutTime)
{
	auto iter = musicTracks.find(track);
	if (iter != musicTracks.end()) {
		stopMusic(iter->second, fadeOutTime);
		musicTracks.erase(iter);
	}
}

void AudioFacade::stopAllMusic(float fadeOutTime)
{
	for (auto& m: musicTracks) {
		stopMusic(m.second, fadeOutTime);
	}
	musicTracks.clear();
}

void AudioFacade::setMasterVolume(float volume)
{
	enqueue([=, this] () {
		engine->setMasterGain(volumeToGain(volume));
	});
}

void AudioFacade::setBusVolume(const String& busName, float volume, AudioFade fade, const String& volumeId)
{
	enqueue([=, this] () {
		engine->setBusGain(busName, volumeToGain(volume), fade, volumeId);
	});
}

void AudioFacade::setOutputChannels(Vector<AudioChannelData> audioChannelData)
{
	enqueue([=, this, audioChannelData = std::move(audioChannelData)] () mutable
	{
		engine->setOutputChannels(std::move(audioChannelData));
	});
}

void AudioFacade::stopMusic(AudioHandle& handle, float fadeOutTime)
{
	handle->stop(AudioFade(fadeOutTime, AudioFadeCurve::Linear));
}

void AudioFacade::onNeedBuffer()
{
	if (!ownAudioThread) {
		stepAudio();
	}
}

const AudioProperties& AudioFacade::getAudioProperties() const
{
	if (!resources->exists<GameProperties>("game_properties")) {
		static AudioProperties dummy;
		Logger::logWarning("Initializing audio without audio properties");
		return dummy;
	}
	const auto properties = resources->get<GameProperties>("game_properties");
	return properties->getAudioProperties();
}

void AudioFacade::setListener(AudioListenerData listener)
{
	enqueue([=, this] () {
		engine->setListener(listener);
	});
}

void AudioFacade::onAudioException(std::exception& e)
{
	if (exceptions.canWrite(1)) {
		exceptions.writeOne(e.what());
	}
}

void AudioFacade::run()
{
	while (running) {
		stepAudio();
	}
}

void AudioFacade::stepAudio()
{
	try {
		{
			if (!running) {
				return;
			}
			if (finishedSoundsQueue.canWrite(1)) {
				auto finishedSounds = engine->getFinishedSounds();
				if (!finishedSounds.empty()) {
					finishedSoundsQueue.writeOne(std::move(finishedSounds));
				}
			}

			if (auto debugData = engine->getDebugData()) {
				if (audioDebugData.canWrite(1)) {
					audioDebugData.writeOne(std::move(*debugData));
				}
			}
		}

		while (commandQueue.canRead(1)) {
			commandQueue.read(gsl::span<Vector<std::function<void()>>>(&inbox, 1));
			for (auto& action: inbox) {
				if (action) {
					action();
				} else {
					Logger::logError("Empty action found in AudioFacade::commandQueue - ignoring it, audio state might be corrupted");
				}
			}
			inbox.clear();
		}

		if (ownAudioThread) {
			engine->run();
		} else {
			engine->generateBuffer();
		}
	} catch (std::exception& e) {
		onAudioException(e);
	}
}

void AudioFacade::enqueue(std::function<void()> action)
{
	if (running) {
		if (!action) {
			throw Exception("Attempted to enqueue empty action on AudioFacade", HalleyExceptions::AudioEngine);
		}

		//HalleyAssertDev(!producerThreadId || std::this_thread::get_id() == producerThreadId);
		auto lock = UniqueLock(outboxMutex);
		outbox.push_back(std::move(action));
	}
}

void AudioFacade::onStartFrame()
{
	//producerThreadId = std::this_thread::get_id();
}

void AudioFacade::pump()
{
	if (!exceptions.empty()) {
		String e;
		while (!exceptions.empty()) {
			e = exceptions.readOne();
			Logger::logError(e);
		}
		stopPlayback();
		throw Exception(e, HalleyExceptions::AudioEngine);
	}

	if (running) {
		Vector<std::function<void()>> outboxLocal;
		{
			auto lock = UniqueLock(outboxMutex);
			outboxLocal = std::move(outbox);
			outbox.clear();
		}

		if (!outboxLocal.empty()) {
			if (commandQueue.canWrite(1)) {
				commandQueue.writeOne(std::move(outboxLocal));
			} else {
				Logger::logError("Out of space on audio command queue.", true);
			}
		}

		while (finishedSoundsQueue.canRead(1)) {
			auto finishedSounds = finishedSoundsQueue.readOne();
			playingSounds.erase(std::remove_if(playingSounds.begin(), playingSounds.end(), [&] (uint32_t id) -> bool
			{
				return std::find(finishedSounds.begin(), finishedSounds.end(), id) != finishedSounds.end();
			}), playingSounds.end());
		}

		while (audioDebugData.canRead(1)) {
			auto data = audioDebugData.readOne();
			if (debugListener) {
				debugListener->onAudioDebugData(std::move(data));
			}
		}
	}
}
