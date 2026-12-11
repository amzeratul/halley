#pragma once

#include <memory>
#include "halley/file_formats/config_file.h"
#include "halley/support/exception.h"
#include "halley/time/halleytime.h"

namespace Halley {
	class IEntityFactoryContext;
	class UUIDv4;
	class EntityFactoryContext;
    class Resources;
	class ConfigNode;

	namespace EntitySerialization {
        enum class Type : uint8_t {
        	Undefined,
        	Prefab,   // Saved on actual .prefab/.scene files
	        SaveData, // Saved on game save files
			Dynamic,  // Modified by code/script via serializeField/deserializeField
        	Network,  // Transmitted over the network
			DevCon    // Context is DevCon
        };

		[[nodiscard]] constexpr int makeMask(Type t)
		{
			if (t == Type::Undefined) {
				return 0;
			}
			return 1 << (static_cast<int>(t) - 1);
		}
		
		template <typename T, typename ... Ts>
		[[nodiscard]] constexpr int makeMask(T v, Ts ... vs)
		{
			return makeMask(v) | makeMask(vs...);
		}
	}

	template <>
	struct EnumNames<EntitySerialization::Type> {
		constexpr auto operator()() const {
			return std::to_array({
				"Undefined",
				"Prefab",
				"SaveData",
				"Dynamic",
				"Network",
				"DevCon"
			});
		}
	};

	class EntitySerializationContext;
	
	class IDataInterpolator {
	public:
		virtual ~IDataInterpolator() = default;

		virtual void setEnabled(bool enabled) {}
		virtual bool isEnabled() const { return true; }

		virtual bool update(Time t, World& world, EntityId entityId) { return false; }
		
		virtual void deserialize(void* value, const void* defaultValue, const EntitySerializationContext& context, const ConfigNode& node) = 0;
		virtual std::optional<ConfigNode> prepareFieldForSerialization(const ConfigNode& fromValue, const ConfigNode& toValue) { return {}; } // Return nullopt if "toValue" is good to go
	};

	class IDataInterpolatorSetRetriever {
	public:
		virtual ~IDataInterpolatorSetRetriever() = default;
		virtual IDataInterpolator* tryGetInterpolator(const EntitySerializationContext& context, std::string_view componentName, std::string_view fieldName) const = 0;
		virtual ConfigNode createComponentDelta(const UUIDv4& instanceUUID, const String& componentName, const ConfigNode& from, const ConfigNode& to) const = 0;
	};
	
	class EntitySerializationContext {
	public:
		int entitySerializationTypeMask = EntitySerialization::makeMask(EntitySerialization::Type::Prefab, EntitySerialization::Type::SaveData);
		mutable bool entityHasEnableRules = false;
		bool serializeDefaults = false;
		// If true, avoid costly serialization of ConfigNodeType::Map, but use MapRef instead. See ConfigNodeSerializer<ConfigNode>::serialize().
		// This should only be used for short-lived references, so that nobody can alter its source in the meantime.
		bool shallow = false;
		Resources* resources = nullptr;
		const IEntityFactoryContext* entityContext = nullptr;
		const IDataInterpolatorSetRetriever* interpolators = nullptr;
		mutable String debugCurrentContext;

		EntitySerializationContext() {}

		[[nodiscard]] bool matchType(int typeMask) const
		{
			return (entitySerializationTypeMask & typeMask) != 0;
		}
	};

	using ConfigNodeSerializationContext [[deprecated]] = EntitySerializationContext;

	template <typename T>
    class ConfigNodeSerializerEnumUtils {
	public:
	    static T parseEnum(const ConfigNode& node);
		static ConfigNode fromEnum(T value, const EntitySerializationContext& context);
    };

    template <typename T>
    class ConfigNodeSerializer {
    public:
        ConfigNode serialize(const T& src, const EntitySerializationContext& context)
        {
        	if constexpr (std::is_enum_v<T>) {
        		return ConfigNodeSerializerEnumUtils<T>::fromEnum(src, context);
        	} else {
	        	throw Exception("ConfigNodeSerializer unimplemented type: " + String(typeid(T).name()), HalleyExceptions::Utils);
            }
        }
    	
        T deserialize(const EntitySerializationContext&, const ConfigNode& node)
        {
        	if constexpr (std::is_enum_v<T>) {
        		return ConfigNodeSerializerEnumUtils<T>::parseEnum(node);
        	} else {
	        	throw Exception("ConfigNodeSerializer unimplemented type: " + String(typeid(T).name()), HalleyExceptions::Utils);
            }
        }

		void hash(const T& src, Hash::Hasher& hasher)
        {
        	throw Exception("ConfigNodeSerializer unimplemented type: " + String(typeid(T).name()), HalleyExceptions::Utils);
        }
    };
}
