// Halley codegen version 155
#pragma once

#ifndef DONT_INCLUDE_HALLEY_HPP
#include <halley.hpp>
#endif

class PlayNetworkSoundSystemMessage final : public Halley::SystemMessage {
public:
	static constexpr int messageIndex{ 1 };
	static const constexpr char* messageName{ "PlayNetworkSound" };
	static constexpr Halley::SystemMessageDestination messageDestination{ Halley::SystemMessageDestination::AllClients };
	using ReturnType = void;

	Halley::EntityId emitter{};
	std::optional<Halley::WorldPosition> position{};
	Halley::String event{};
	bool ignoreEmitter{};

	PlayNetworkSoundSystemMessage() {
	}

	PlayNetworkSoundSystemMessage(Halley::EntityId emitter, std::optional<Halley::WorldPosition> position, Halley::String event, bool ignoreEmitter)
		: emitter(std::move(emitter))
		, position(std::move(position))
		, event(std::move(event))
		, ignoreEmitter(std::move(ignoreEmitter))
	{
	}

	size_t getSize() const override final {
		return sizeof(PlayNetworkSoundSystemMessage);
	}

	int getId() const override final {
		return messageIndex;
	}
	Halley::SystemMessageDestination getMessageDestination() const override final {
		return messageDestination;
	}


	void serialize(Halley::Serializer& s) const override final {
		s << emitter;
		s << position;
		s << event;
		s << ignoreEmitter;
	}

	void deserialize(Halley::Deserializer& s) override final {
		s >> emitter;
		s >> position;
		s >> event;
		s >> ignoreEmitter;
	}

	void deserialize(const Halley::EntitySerializationContext& context, const Halley::ConfigNode& node) override final {
		using namespace Halley::EntitySerialization;
		Halley::EntityConfigNodeSerializer<decltype(emitter)>::deserialize(emitter, Halley::EntityId{}, context, node, "", "emitter", makeMask(Type::Prefab, Type::SaveData, Type::Network, Type::Dynamic));
		Halley::EntityConfigNodeSerializer<decltype(position)>::deserialize(position, std::optional<Halley::WorldPosition>{}, context, node, "", "position", makeMask(Type::Prefab, Type::SaveData, Type::Network, Type::Dynamic));
		Halley::EntityConfigNodeSerializer<decltype(event)>::deserialize(event, Halley::String{}, context, node, "", "event", makeMask(Type::Prefab, Type::SaveData, Type::Network, Type::Dynamic));
		Halley::EntityConfigNodeSerializer<decltype(ignoreEmitter)>::deserialize(ignoreEmitter, bool{}, context, node, "", "ignoreEmitter", makeMask(Type::Prefab, Type::SaveData, Type::Network, Type::Dynamic));
	}
};
