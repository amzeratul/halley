#pragma once

#include <cstdint>
#include <memory>
#include <string_view>

namespace Halley {
	class ConfigNode;
	class EntitySerializationContext;
	class World;
	class Serializer;
	class Deserializer;
	class String;

	template <typename T>
	using DefaultHash = std::hash<T>;

	struct alignas(8) EntityId {
		using Index = uint32_t;

		int64_t value;

		EntityId() : value(-1) {}
		explicit EntityId(int64_t value) : value(value) {}
		explicit EntityId(std::string_view str);
		EntityId(const ConfigNode& node, const EntitySerializationContext& context);

		ConfigNode toConfigNode(const EntitySerializationContext& context) const;

		bool isValid() const { return value != -1; }
		bool operator==(const EntityId& other) const { return value == other.value; }
		bool operator!=(const EntityId& other) const { return value != other.value; }
		bool operator<(const EntityId& other) const { return value < other.value; }
		bool operator>(const EntityId& other) const { return value > other.value; }
		bool operator<=(const EntityId& other) const { return value <= other.value; }
		bool operator>=(const EntityId& other) const { return value >= other.value; }

		operator bool() const { return isValid(); }

		static EntityId fromString(std::string_view str);
		String toString() const;
		String toDetailedString() const;

		// Index is guaranteed to be unique between all LIVING entities, but can be reused in time
		Index getIndex() const { return static_cast<Index>(value & 0xFFFFFFFFull); }

		void serialize(Serializer& s) const;
		void deserialize(Deserializer& s);
	};

	static_assert(std::is_trivially_copyable_v<EntityId>);
}


namespace std {
	template<>
	struct hash<Halley::EntityId>
	{
		size_t operator()(const Halley::EntityId& v) const noexcept
		{
			return Halley::DefaultHash<int64_t>()(v.value);
		}
	};
}

