// Halley codegen version 155
#include <halley.hpp>
using namespace Halley;

#include "halley/entity/components/transform_2d_component.h"
#include "components/velocity_component.h"
#include "components/sprite_component.h"
#include "components/colour_component.h"
#include "components/text_label_component.h"
#include "components/sprite_animation_component.h"
#include "components/camera_component.h"
#include "components/particles_component.h"
#include "components/sprite_animation_replicator_component.h"
#include "components/sprite_animation_events_component.h"
#include "components/audio_listener_component.h"
#include "components/audio_source_component.h"
#include "components/scriptable_component.h"
#include "components/embedded_script_component.h"
#include "components/script_target_component.h"
#include "components/script_tag_target_component.h"
#include "components/network_component.h"
#include "components/timeline_component.h"
#include "components/invisible_partition_tag_component.h"
#include "messages/play_animation_message.h"
#include "messages/play_animation_once_message.h"
#include "messages/stop_particles_message.h"
#include "messages/directional_burst_message.h"
#include "messages/start_script_message.h"
#include "messages/terminate_script_message.h"
#include "messages/terminate_scripts_with_tag_message.h"
#include "messages/send_script_msg_message.h"
#include "messages/return_host_script_thread_message.h"
#include "messages/set_entity_variable_message.h"
#include "system_messages/play_network_animation_system_message.h"
#include "system_messages/play_network_sound_system_message.h"
#include "system_messages/terminate_scripts_with_tag_system_message.h"
#include "system_messages/send_script_msg_network_system_message.h"
#include "system_messages/start_host_script_thread_system_message.h"
#include "system_messages/cancel_host_script_thread_system_message.h"
#include "system_messages/network_peer_disconnect_system_message.h"
#include "system_messages/network_entity_lock_system_message.h"
#include "system_messages/refresh_enable_rules_system_message.h"

// System factory functions
System* halleyCreateAudioSystem();
System* halleyCreateCameraRenderSystem();
System* halleyCreateEnableRulesSystem();
System* halleyCreateNetworkLockSystem();
System* halleyCreateNetworkReceiveSystem();
System* halleyCreateNetworkSendSystem();
System* halleyCreateParticleSystem();
System* halleyCreateScriptSystem();
System* halleyCreateScriptableQuerySystem();
System* halleyCreateSpriteAnimationSystem();


class GameCodegenFunctions : public CodegenFunctions {
public:
	Vector<SystemReflector> makeSystemReflectors() override {
		Vector<SystemReflector> result;
		result.reserve(10);
		result.push_back(SystemReflector("AudioSystem", &halleyCreateAudioSystem));
		result.push_back(SystemReflector("CameraRenderSystem", &halleyCreateCameraRenderSystem));
		result.push_back(SystemReflector("EnableRulesSystem", &halleyCreateEnableRulesSystem));
		result.push_back(SystemReflector("NetworkLockSystem", &halleyCreateNetworkLockSystem));
		result.push_back(SystemReflector("NetworkReceiveSystem", &halleyCreateNetworkReceiveSystem));
		result.push_back(SystemReflector("NetworkSendSystem", &halleyCreateNetworkSendSystem));
		result.push_back(SystemReflector("ParticleSystem", &halleyCreateParticleSystem));
		result.push_back(SystemReflector("ScriptSystem", &halleyCreateScriptSystem));
		result.push_back(SystemReflector("ScriptableQuerySystem", &halleyCreateScriptableQuerySystem));
		result.push_back(SystemReflector("SpriteAnimationSystem", &halleyCreateSpriteAnimationSystem));
		return result;
	}
	Vector<std::unique_ptr<ComponentReflector>> makeComponentReflectors() override {
		Vector<std::unique_ptr<ComponentReflector>> result;
		result.reserve(19);
		result.push_back(std::make_unique<ComponentReflectorImpl<Transform2DComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<VelocityComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<SpriteComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<ColourComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<TextLabelComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<SpriteAnimationComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<CameraComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<ParticlesComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<SpriteAnimationReplicatorComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<SpriteAnimationEventsComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<AudioListenerComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<AudioSourceComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<ScriptableComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<EmbeddedScriptComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<ScriptTargetComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<ScriptTagTargetComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<NetworkComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<TimelineComponent>>());
		result.push_back(std::make_unique<ComponentReflectorImpl<InvisiblePartitionTagComponent>>());
		return result;
	}
	Vector<std::unique_ptr<MessageReflector>> makeMessageReflectors() override {
		Vector<std::unique_ptr<MessageReflector>> result;
		result.reserve(10);
		result.push_back(std::make_unique<MessageReflectorImpl<PlayAnimationMessage>>());
		result.push_back(std::make_unique<MessageReflectorImpl<PlayAnimationOnceMessage>>());
		result.push_back(std::make_unique<MessageReflectorImpl<StopParticlesMessage>>());
		result.push_back(std::make_unique<MessageReflectorImpl<DirectionalBurstMessage>>());
		result.push_back(std::make_unique<MessageReflectorImpl<StartScriptMessage>>());
		result.push_back(std::make_unique<MessageReflectorImpl<TerminateScriptMessage>>());
		result.push_back(std::make_unique<MessageReflectorImpl<TerminateScriptsWithTagMessage>>());
		result.push_back(std::make_unique<MessageReflectorImpl<SendScriptMsgMessage>>());
		result.push_back(std::make_unique<MessageReflectorImpl<ReturnHostScriptThreadMessage>>());
		result.push_back(std::make_unique<MessageReflectorImpl<SetEntityVariableMessage>>());
		return result;
	}
	Vector<std::unique_ptr<SystemMessageReflector>> makeSystemMessageReflectors() override {
		Vector<std::unique_ptr<SystemMessageReflector>> result;
		result.reserve(9);
		result.push_back(std::make_unique<SystemMessageReflectorImpl<PlayNetworkAnimationSystemMessage>>());
		result.push_back(std::make_unique<SystemMessageReflectorImpl<PlayNetworkSoundSystemMessage>>());
		result.push_back(std::make_unique<SystemMessageReflectorImpl<TerminateScriptsWithTagSystemMessage>>());
		result.push_back(std::make_unique<SystemMessageReflectorImpl<SendScriptMsgNetworkSystemMessage>>());
		result.push_back(std::make_unique<SystemMessageReflectorImpl<StartHostScriptThreadSystemMessage>>());
		result.push_back(std::make_unique<SystemMessageReflectorImpl<CancelHostScriptThreadSystemMessage>>());
		result.push_back(std::make_unique<SystemMessageReflectorImpl<NetworkPeerDisconnectSystemMessage>>());
		result.push_back(std::make_unique<SystemMessageReflectorImpl<NetworkEntityLockSystemMessage>>());
		result.push_back(std::make_unique<SystemMessageReflectorImpl<RefreshEnableRulesSystemMessage>>());
		return result;
	}
};

namespace Halley {
	std::unique_ptr<CodegenFunctions> createCodegenFunctions() {
		return std::make_unique<GameCodegenFunctions>();
	}
}
