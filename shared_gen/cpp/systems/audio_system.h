// Halley codegen version 155
#pragma once

#include <halley.hpp>

#include "halley/entity/services/dev_service.h"

#include "components/audio_listener_component.h"
#include "halley/entity/components/transform_2d_component.h"
#include "components/audio_source_component.h"
#include "components/velocity_component.h"
#include "components/invisible_partition_tag_component.h"
#include "system_messages/play_network_sound_system_message.h"

// Generated file; do not modify.
template <typename T>
class AudioSystemBase : private Halley::System {
public:
	class ListenerFamily : public Halley::FamilyBaseOf<ListenerFamily> {
	public:
		AudioListenerComponent& audioListener;
		const Transform2DComponent& transform2D;
	
		using Type = Halley::FamilyType<AudioListenerComponent, Transform2DComponent>;
		using ExclusionType = Halley::FamilyType<>;
	
		void prefetch() const {
			prefetchObjectHeadL1<2>(transform2D);
			prefetchObjectHeadL1<2>(audioListener);
		}
	
	protected:
		ListenerFamily(AudioListenerComponent& audioListener, const Transform2DComponent& transform2D)
			: audioListener(audioListener)
			, transform2D(transform2D)
		{
		}
	};

	class SourceFamily : public Halley::FamilyBaseOf<SourceFamily> {
	public:
		AudioSourceComponent& audioSource;
		const Transform2DComponent& transform2D;
		const Halley::MaybeRef<VelocityComponent> velocity{};
	
		using Type = Halley::FamilyType<AudioSourceComponent, Transform2DComponent, Halley::MaybeRef<VelocityComponent>>;
		using ExclusionType = Halley::FamilyType<InvisiblePartitionTagComponent>;
	
		void prefetch() const {
			prefetchObjectHeadL1<2>(transform2D);
			prefetchObjectHeadL1<2>(audioSource);
			if (const auto* p = velocity.tryGet()) { prefetchObjectHeadL1<1>(*p); }
		}
	
	protected:
		SourceFamily(AudioSourceComponent& audioSource, const Transform2DComponent& transform2D, const Halley::MaybeRef<VelocityComponent> velocity)
			: audioSource(audioSource)
			, transform2D(transform2D)
			, velocity(velocity)
		{
		}
	};

	virtual void onMessageReceived(const PlayNetworkSoundSystemMessage& msg) = 0;

	AudioSystemBase()
		: System({&listenerFamily, &sourceFamily}, {})
	{
		static_assert(std::is_final_v<T>, "System must be final.");
	}
protected:
	const Halley::HalleyAPI& getAPI() const {
		return doGetAPI();
	}
	Halley::World& getWorld() const {
		return doGetWorld();
	}
	Halley::Resources& getResources() const {
		return doGetResources();
	}
	Halley::TempMemoryPool& getTempMemoryPool() const {
		return doGetWorld().getUpdateMemoryPool();
	}
	size_t sendMessage(PlayNetworkSoundSystemMessage msg, std::function<void()> callback = {}, std::optional<Halley::SystemMessageDestination> dst = std::nullopt) {
		Halley::String targetSystem = "";
		return sendSystemMessageGeneric<decltype(msg), decltype(callback)>(std::move(msg), std::move(callback), targetSystem, dst);
	}


	DevService* tryGetDevService() const {
		return devService;
	}
	Halley::FamilyBinding<ListenerFamily> listenerFamily{};
	Halley::FamilyBinding<SourceFamily> sourceFamily{};

private:
	friend Halley::System* halleyCreateAudioSystem();

	DevService* devService{ nullptr };
	void preInitBase() override final {
		devService = doGetWorld().template tryGetService<DevService>(getName());
		invokePreInit<T>(static_cast<T*>(this));
	}
	void initBase() override final {
		invokeInit<T>(static_cast<T*>(this));
		initialiseFamilyBinding<T, ListenerFamily>(listenerFamily, static_cast<T*>(this), false);
		initialiseFamilyBinding<T, SourceFamily>(sourceFamily, static_cast<T*>(this), false);
	}

	void updateBase(Halley::Time time) override final {
		static_cast<T*>(this)->update(time);
	}

	void onSystemMessageReceived(const Halley::SystemMessageContext& context) override final {
		switch (context.msgId) {
		case PlayNetworkSoundSystemMessage::messageIndex: {
		    auto& realMsg = reinterpret_cast<PlayNetworkSoundSystemMessage&>(*context.msg);
		    Halley::VoidWrapper result;
		    static_cast<T*>(this)->onMessageReceived(realMsg);
		    context.setResult(result);
		    break;
		}
		}
	}
	bool canHandleSystemMessage(int msgIndex, const Halley::String& targetSystem) const override final {
		if (!targetSystem.isEmpty() && targetSystem != getName()) return false;
		switch (msgIndex) {
		case PlayNetworkSoundSystemMessage::messageIndex: return true;
		}
		return false;
	}
};

