#include "script_audio.h"
using namespace Halley;

ScriptAudioEventData::ScriptAudioEventData(const ConfigNode& node)
{
	active = node.asBool(false);
}

ConfigNode ScriptAudioEventData::toConfigNode(const EntitySerializationContext& context)
{
	return ConfigNode(active);
}

Vector<IScriptNodeType::SettingType> ScriptAudioEvent::getSettingTypes() const
{
	return {
		SettingType{ "event", "Halley::ResourceReference<Halley::AudioEvent>", Vector<String>{""} },
		SettingType{ "destroyEvent", "Halley::ResourceReference<Halley::AudioEvent>", Vector<String>{""} },
		SettingType{ "variables", "Halley::Vector<Halley::String>", Vector<String>{""} },
		SettingType{ "networkScope", "Halley::AudioEventNetworkScope", Vector<String>{"auto"} },
		SettingType{ "ignoreEmitter", "bool", Vector<String>{"false"} },
	};
}

gsl::span<const IScriptNodeType::PinType> ScriptAudioEvent::getPinConfiguration(const BaseGraphNode& node) const
{
	using ET = ScriptNodeElementType;
	using PD = GraphNodePinDirection;
	const static auto data = std::to_array({
		PinType{ ET::FlowPin, PD::Input },
		PinType{ ET::FlowPin, PD::Output },
		PinType{ ET::TargetPin, PD::Input },
		PinType{ ET::ReadDataPin, PD::Input },
		PinType{ ET::ReadDataPin, PD::Input },
		PinType{ ET::ReadDataPin, PD::Input },
		PinType{ ET::ReadDataPin, PD::Input },
		PinType{ ET::ReadDataPin, PD::Input },
		PinType{ ET::ReadDataPin, PD::Input },
		PinType{ ET::ReadDataPin, PD::Input },
	});

	const auto nPins = 5 + node.getSettings()["variables"].asVector<String>({}).size();
	return gsl::span<const PinType>(data).subspan(0, nPins);
}

std::pair<String, Vector<ColourOverride>> ScriptAudioEvent::getNodeDescription(const BaseGraphNode& node, const BaseGraph& graph) const
{
	const auto& event = tryGetConnectedNodeName(node, graph, 3).value_or(node.getSettings()["event"].asString(""));
	const auto& destroyEvent = tryGetConnectedNodeName(node, graph, 4).value_or(node.getSettings()["destroyEvent"].asString(""));
	const auto scope = node.getSettings()["networkScope"].asEnum(AudioEventNetworkScope::Auto);

	auto str = ColourStringBuilder(true);
	str.append("Post audio event ");
	str.append(event, settingColour);
	str.append(" on entity ");
	str.append(getConnectedNodeName(node, graph, 2), parameterColour);
	if (!destroyEvent.isEmpty()) {
		str.append(", then post audio event ");
		str.append(destroyEvent, settingColour);
		str.append(" on destroy");
	}
	if (scope != AudioEventNetworkScope::Auto) {
		str.append(", scope=");
		str.append(toString(scope), settingColour);
	}
	if (node.getSettings()["ignoreEmitter"].asBool(false)) {
		str.append(" (");
		str.append("ignore emitter", settingColour);
		str.append(")");
	}
	return str.moveResults();
}

String ScriptAudioEvent::getPinDescription(const BaseGraphNode& node, PinType elementType, GraphPinId elementIdx) const
{
	if (elementIdx == 3) {
		return "Event";
	} else if (elementIdx == 4) {
		return "Destroy Event";
	} else if (elementIdx >= 5) {
		auto variableNames = node.getSettings()["variables"].asVector<String>({});
		return variableNames.at(elementIdx - 5);
	}
	return ScriptNodeTypeBase<ScriptAudioEventData>::getPinDescription(node, elementType, elementIdx);
}

bool ScriptAudioEvent::hasDestructor(const ScriptGraphNode& node, const ScriptGraph& graph) const
{
	const auto& destroyEvent = tryGetConnectedNodeName(node, graph, 4).value_or(node.getSettings()["destroyEvent"].asString(""));
	return !destroyEvent.isEmpty();
}

void ScriptAudioEvent::doInitData(ScriptAudioEventData& data, const ScriptGraphNode& node, const EntitySerializationContext& context, const ConfigNode& nodeData) const
{
	data = ScriptAudioEventData(nodeData);
}

IScriptNodeType::Result ScriptAudioEvent::doUpdate(ScriptEnvironment& environment, Time time, const ScriptGraphNode& node, ScriptAudioEventData& data) const
{
	const auto entityId = readEntityId(environment, node, 2);

	auto variableNames = node.getSettings()["variables"].asVector<String>({});
	for (size_t i = 0; i < variableNames.size(); ++i) {
		const auto value = readDataPin(environment, node, i + 5).asFloat(0);
		environment.getInterface<IAudioSystemInterface>().setVariable(entityId, variableNames[i], value);
	}

	if (data.active) {
		return Result(ScriptNodeExecutionState::Executing, time);
	} else {
		const auto& event = readDataPin(environment, node, 3).asString(node.getSettings()["event"].asString(""));

		if (!event.isEmpty()) {
			const auto& scope = node.getSettings()["networkScope"].asEnum(AudioEventNetworkScope::Auto);
			AudioSystemPlayOptions options;
			options.ignoreEmitter = node.getSettings()["ignoreEmitter"].asBool(false);
			environment.postAudioEvent(event, entityId, options, scope);
		}

		if (variableNames.empty()) {
			return Result(ScriptNodeExecutionState::Done);
		} else {
			data.active = true;
			return Result(ScriptNodeExecutionState::ForkAndConvertToWatcher);
		}
	}
}

void ScriptAudioEvent::doDestructor(ScriptEnvironment& environment, const ScriptGraphNode& node, ScriptAudioEventData& data) const
{
	data.active = false;
	auto destroyEvent = readDataPin(environment, node, 4).asString(node.getSettings()["destroyEvent"].asString(""));
	if (!destroyEvent.isEmpty()) {
		const auto& scope = node.getSettings()["networkScope"].asEnum(AudioEventNetworkScope::Auto);
		AudioSystemPlayOptions options;
		options.ignoreEmitter = node.getSettings()["ignoreEmitter"].asBool(false);
		environment.postAudioEvent(destroyEvent, readEntityId(environment, node, 2), options, scope);
	}
}

