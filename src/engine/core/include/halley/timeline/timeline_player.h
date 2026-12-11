#pragma once

#include "timeline.h"

namespace Halley {
    class TimelinePlayer {
    public:
        void serialize(Serializer& serializer) const;
        void deserialize(Deserializer& deserializer);
    };

	template<>
	class ConfigNodeSerializer<TimelinePlayer> {
	public:
		ConfigNode serialize(const TimelinePlayer& target, const EntitySerializationContext& context);
		TimelinePlayer deserialize(const EntitySerializationContext& context, const ConfigNode& node);
		void deserialize(const EntitySerializationContext& context, const ConfigNode& node, TimelinePlayer& target);
	};
}
