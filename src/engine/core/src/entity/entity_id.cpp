#include "halley/entity/entity_id.h"

#include "halley/entity/entity_factory.h"
#include "halley/entity/world.h"
#include "halley/bytes/byte_serializer.h"
#include "halley/text/string_converter.h"
#include "halley/text/halleystring.h"
#include "halley/bytes/config_node_serializer.h"

using namespace Halley;

EntityId::EntityId(std::string_view str)
{
	*this = fromString(str);
}

namespace {
	EntityId fromConfigNode(const ConfigNode& node, const EntitySerializationContext& context)
	{
		if (node.getType() == ConfigNodeType::EntityId) {
			return node.asEntityId();
		}

		if (node.getType() == ConfigNodeType::Del || node.getType() == ConfigNodeType::Undefined || (node.getType() == ConfigNodeType::Int && node.asInt() == -1)) {
			return {};
		}

		String buffer;
		const auto& value = node.asStringView("", &buffer);
		const auto uuid = value.empty() ? UUIDv4() : UUIDv4(value);
		if (!context.entityContext || !uuid.isValid()) {
			return EntityId();
		}
		return context.entityContext->getEntityIdFromUUID(uuid);
	}
}

EntityId::EntityId(const ConfigNode& node, const EntitySerializationContext& context)
{
	*this = fromConfigNode(node, context);
}

ConfigNode EntityId::toConfigNode(const EntitySerializationContext& context) const
{
	if (!context.entityContext) {
		return ConfigNode(*this);
	}

	if (!isValid()) {
		return ConfigNode(String());
	}

	return ConfigNode(context.entityContext->getUUIDFromEntityId(*this).toString());
}

EntityId EntityId::fromString(std::string_view str)
{
	if (String::isInteger(str)) {
		return EntityId(String::toInteger64(str));
	} else if (str.find(':') != std::string_view::npos) {
		std::array<std::string_view, 2> buffer;
		const auto split = String::splitToBuffer(str, ':', buffer);
		const uint32_t idx = String::toUInteger(split[0]);
		const uint32_t rev = String::toUInteger(split[1]);
		const uint64_t value = static_cast<uint64_t>(idx) | (static_cast<uint64_t>(rev) << 32);
		return EntityId(static_cast<int64_t>(value));
	} else {
		return {};
	}
}

String EntityId::toString() const
{
	return Halley::toString(value);
}

String EntityId::toDetailedString() const
{
	if (value == -1) {
		return toString();
	}
	const uint32_t idx = static_cast<uint32_t>(value & 0xFFFFFFFFll);
	const uint32_t rev = static_cast<uint32_t>(value >> 32);
	return Halley::toString(idx) + ":" + Halley::toString(rev);
}

void EntityId::serialize(Serializer& s) const
{
	if (auto* world = s.getOptions().world) {
		if (const auto e = world->tryGetEntity(*this); e.isValid()) {
			s << e.getInstanceUUID();
		} else {
			s << UUIDv4();
		}
	} else {
		throw Exception("Serializing EntityID requires World to be set in SerializationOptions.", HalleyExceptions::Entity);
	}
}

void EntityId::deserialize(Deserializer& s)
{
	auto* world = s.getOptions().world;
	if (world) {
		UUIDv4 uuid;
		s >> uuid;
		
		auto e = world->findEntity(uuid);
		if (e) {
			*this = e->getEntityId();
		} else {
			*this = EntityId();
		}
	} else {
		throw Exception("Deserializing EntityID requires World to be set in SerializationOptions.", HalleyExceptions::Entity);
	}
}

void ConfigNodeSerializer<EntityId>::hash(const EntityId& value, const EntitySerializationContext& context, Hash::Hasher& hasher)
{
	if (context.entityContext) {
		hasher.feedBytes(context.entityContext->getUUIDFromEntityId(value).getBytes());
	} else {
		hasher.feed(value.value);
	}
}
