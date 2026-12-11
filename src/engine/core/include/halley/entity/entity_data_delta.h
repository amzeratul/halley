#pragma once
#include <bitset>

#include "halley/data_structures/config_node.h"
#include "halley/maths/uuid.h"
#include "entity_data.h"
#include "family_mask.h"
#include "halley/bytes/config_node_serializer_base.h"

namespace Halley {
	class IDataInterpolatorSetRetriever;

	class EntityDataDelta final : public IEntityData {
		friend class EntityData;
		
	public:
        class Options {
        public:
            Options();
        	
	        bool preserveChildOrder = false;
	        bool preserveComponentOrder = false;
			bool shallow = false;
            bool deltaComponents = true;
			bool allowNonSerializable = true;
			bool omitEmptyComponents = false;
        	bool ignoreComponentsRemoved = false;
			bool missingFieldsAreDefault = false;
			bool canSerializeName = true;
			bool canSerializeIcon = true;
        	HashSet<String> ignoreComponents;
        	HashSet<String> ignoreInsertComponents;
        	std::bitset<maxComponents> ignoreComponentIds;
			IDataInterpolatorSetRetriever* interpolatorSet = nullptr;
			const WorldReflection* worldReflection = nullptr;

			void setReflection(const WorldReflection& reflection);
        };

		enum class Mode {
			Regular,
			Instancing
		};
		
        EntityDataDelta();
		explicit EntityDataDelta(const EntityData& to, const Options& options = Options());
		explicit EntityDataDelta(EntityData&& to, const Options& options = Options());
		EntityDataDelta(const EntityData& from, const EntityData& to, const Options& options = Options());
		EntityDataDelta(const EntityData& from, EntityData&& to, const Options& options = Options());
		EntityDataDelta(const EntityData& from, const EntityData& to, const UUIDv4& rootUUID, Mode mode, const Options& options = Options());
		EntityDataDelta(const EntityData& from, EntityData&& to, const UUIDv4& rootUUID, Mode mode, const Options& options = Options());

		EntityDataDelta(const EntityDataDelta& other) = default;
		EntityDataDelta(EntityDataDelta&& other) noexcept = default;
		EntityDataDelta& operator=(const EntityDataDelta& other) = default;
		EntityDataDelta& operator=(EntityDataDelta&& other) noexcept = default;

		bool hasChange(bool includeUUIDs = false) const;

		void serialize(Serializer& s) const;
    	void deserialize(Deserializer& s);

		const std::optional<String>& getName() const { return name; }
		const std::optional<String>& getPrefab() const { return prefab; }
		const std::optional<String>& getIcon() const { return icon; }
		const std::optional<String>& getVariant() const { return variant; }
		const std::optional<String>& getEnableRules() const { return enableRules; }
		const uint8_t& getFlagsAdded() const { return flagsAdded; }
		const uint8_t& getFlagsRemoved() const { return flagsRemoved; }
		uint8_t applyFlags(uint8_t baseFlags) const { return (baseFlags | flagsAdded) & ~flagsRemoved; }
		const std::optional<UUIDv4>& getPrefabUUID() const { return prefabUUID; }
		const std::optional<UUIDv4>& getInstanceUUID() const { return instanceUUID; }
		const std::optional<UUIDv4>& getParentUUID() const { return parentUUID; }
		void setInstanceUUID(std::optional<UUIDv4> uuid);
		void setPrefabUUID(std::optional<UUIDv4> uuid);
		void setParentUUID(std::optional<UUIDv4> uuid);
		void randomiseInstanceUUIDs();
		void assignChildUUIDs();

		Vector<std::pair<String, ConfigNode>>& getComponentsChanged() { return componentsChanged; }
		const Vector<std::pair<String, ConfigNode>>& getComponentsChanged() const { return componentsChanged; }
		Vector<String>& getComponentsRemoved() { return componentsRemoved; }
		const Vector<String>& getComponentsRemoved() const { return componentsRemoved; }
		ConfigNode* tryGetComponentChanged(const String& compName);
		const ConfigNode* tryGetComponentChanged(const String& compName) const;

		const Vector<EntityData>& getChildrenAdded() const { return childrenAdded; }
		Vector<std::pair<UUIDv4, EntityDataDelta>>& getChildrenChanged() { return childrenChanged; }
		const Vector<std::pair<UUIDv4, EntityDataDelta>>& getChildrenChanged() const { return childrenChanged; }
		const Vector<UUIDv4>& getChildrenRemoved() const { return childrenRemoved; }

		bool isSimpleDelta() const;
    	
        Type getType() const override;

		void instantiate(const UUIDv4& uuid);
		EntityDataDelta instantiateAsCopy(const UUIDv4& uuid) const;

		bool modifiesTheSameAs(const EntityDataDelta& other) const;

		ConfigNode toConfigNode() const;
		String toYAML() const;

		bool operator==(const EntityDataDelta& other) const;
		bool operator!=(const EntityDataDelta& other) const;

		void sanitize(const WorldReflection& worldReflection, int mask, bool pruneEmptyComponents = false);
		void stripComponentChanges(std::string_view componentName);
		void stripAllComponentRemove();

	private:
    	std::optional<String> name;
    	std::optional<String> prefab;
		std::optional<String> icon;
		std::optional<String> variant;
		std::optional<String> enableRules;
		uint8_t flagsAdded = 0;
		uint8_t flagsRemoved = 0;
    	std::optional<UUIDv4> instanceUUID;
    	std::optional<UUIDv4> prefabUUID;
		std::optional<UUIDv4> parentUUID;

		bool deserializeChildrenComponentsAsDeltas = true;

		Vector<std::pair<String, ConfigNode>> componentsChanged;// Also includes components added
		Vector<String> componentsRemoved;
		Vector<String> componentOrder;

		Vector<EntityData> childrenAdded;
		Vector<std::pair<UUIDv4, EntityDataDelta>> childrenChanged;
		Vector<UUIDv4> childrenRemoved;
		Vector<UUIDv4> childrenOrder;

        enum class FieldId {
        	RESERVED, // DO NOT USE THIS, it's reserved in case the format needs to change
	        Name,
        	Prefab,
        	InstanceUUID,
        	PrefabUUID,
        	ParentUUID,
        	ComponentsChanged,
        	ComponentsRemoved,
        	ComponentsOrder,
        	ChildrenChanged,
        	ChildrenAdded,
        	ChildrenRemoved,
        	ChildrenOrder,
        	Icon,
			FlagsSet, // Obsolete
			Variant,
			EnableRules,
			FlagsAdded,
			FlagsRemoved,
        };

    	static uint32_t getFieldBit(FieldId id);
    	static void setFieldPresent(uint32_t& value, FieldId id, bool present);
    	static bool isFieldPresent(uint32_t value, FieldId id);

		uint32_t getFieldsPresent() const;

		Vector<std::pair<String, ConfigNode>> getComponentEmptyStructure() const;

		template <typename To>
		void make(const EntityData& from, To&& to, const UUIDv4& rootUUID, Mode mode, const Options& options);
	};

	class SceneDataDelta {
	public:
		struct Entry {
			UUIDv4 uuid;
			uint64_t hash = 0;
			std::shared_ptr<const EntityDataDelta> entityData; // EntityData is never modified once it is stored, so snapshots can share entries

			void serialize(Serializer& s) const;
    		void deserialize(Deserializer& s);

			ConfigNode toConfigNode() const;
		};

		void addEntity(Entry entry);
		void addEntity(const UUIDv4& uuid, uint64_t hash, EntityDataDelta entityData);
		const Vector<Entry>& getEntities() const;
		const Entry* tryGetEntity(const UUIDv4& uuid) const;

		void serialize(Serializer& s) const;
    	void deserialize(Deserializer& s);

		ConfigNode toConfigNode() const;

	private:
		Vector<Entry> entities;
		HashMap<UUIDv4, uint32_t> index;

		void buildIndex();
	};

	class Resources;
	template<>
	class ConfigNodeSerializer<EntityDataDelta> {
	public:
		ConfigNode serialize(const EntityDataDelta& entityData, const EntitySerializationContext& context);
		EntityDataDelta deserialize(const EntitySerializationContext& context, const ConfigNode& node);
		void deserialize(const EntitySerializationContext& context, const ConfigNode& node, EntityDataDelta& target);
	};
}
