#include "halley/timeline/timeline_player.h"

using namespace Halley;

void TimelinePlayer::serialize(Serializer& serializer) const
{
	// TODO
}

void TimelinePlayer::deserialize(Deserializer& deserializer)
{
	// TODO
}

ConfigNode ConfigNodeSerializer<TimelinePlayer>::serialize(const TimelinePlayer& target, const EntitySerializationContext& context)
{
	// TODO
	return {};
}

TimelinePlayer ConfigNodeSerializer<TimelinePlayer>::deserialize(const EntitySerializationContext& context, const ConfigNode& node)
{
	// TODO
	return {};
}

void ConfigNodeSerializer<TimelinePlayer>::deserialize(const EntitySerializationContext& context, const ConfigNode& node, TimelinePlayer& target)
{
	// TODO
}
