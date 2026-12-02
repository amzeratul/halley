// Halley codegen version 155
#pragma once

#ifndef DONT_INCLUDE_HALLEY_HPP
#include <halley.hpp>
#endif

class RefreshEnableRulesSystemMessage final : public Halley::SystemMessage {
public:
	static constexpr int messageIndex{ 8 };
	static const constexpr char* messageName{ "RefreshEnableRules" };
	static constexpr Halley::SystemMessageDestination messageDestination{ Halley::SystemMessageDestination::Local };
	using ReturnType = void;

	bool clearCache{};

	RefreshEnableRulesSystemMessage() {
	}

	RefreshEnableRulesSystemMessage(bool clearCache)
		: clearCache(std::move(clearCache))
	{
	}

	size_t getSize() const override final {
		return sizeof(RefreshEnableRulesSystemMessage);
	}

	int getId() const override final {
		return messageIndex;
	}
	Halley::SystemMessageDestination getMessageDestination() const override final {
		return messageDestination;
	}


	void serialize(Halley::Serializer& s) const override final {
		s << clearCache;
	}

	void deserialize(Halley::Deserializer& s) override final {
		s >> clearCache;
	}

	void deserialize(const Halley::EntitySerializationContext& context, const Halley::ConfigNode& node) override final {
		using namespace Halley::EntitySerialization;
		Halley::EntityConfigNodeSerializer<decltype(clearCache)>::deserialize(clearCache, bool{}, context, node, "", "clearCache", makeMask(Type::Prefab, Type::SaveData, Type::Network, Type::Dynamic));
	}
};
