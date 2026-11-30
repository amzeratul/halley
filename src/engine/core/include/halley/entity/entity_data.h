#pragma once
#include "halley/data_structures/config_node.h"
#include "halley/maths/uuid.h"
#include <set>

namespace Halley {
	class EntityDataAppliedDelta;
	class WorldReflection;
	class EntityData;
    class EntityDataDelta;
    class EntityDataInstanced;

	class IEntityData {
	public:
        enum class Type {
	        Data,
            Delta,
            Instanced
        };

		virtual ~IEntityData() = default;

		virtual Type getType() const = 0;
	};

	struct EntityChangeOperation {
		std::unique_ptr<IEntityData> data;
		String entityId;
		String parent;
		int childIndex = -1;

		EntityChangeOperation clone() const;
        bool operator==(const EntityChangeOperation& other) const;
        bool operator!=(const EntityChangeOperation& other) const;
	};

    class IEntityConcreteData : public IEntityData {
    public:
        enum class Flag : uint8_t {
	        NotSelectable = 1,
            Disabled = 2,
            TreeViewCollapsed = 4,
            NotSerializable = 8
        };

    	virtual const String& getName() const = 0;
    	virtual const String& getPrefab() const = 0;
    	virtual const String& getVariant() const = 0;
    	virtual const String& getEnableRules() const = 0;
        virtual uint8_t getFlags() const = 0;
    	virtual bool getFlag(Flag flag) const = 0;
        virtual const UUIDv4& getInstanceUUID() const = 0;
        virtual const UUIDv4& getPrefabUUID() const = 0;
        virtual const UUIDv4& getParentUUID() const = 0;

        virtual size_t getNumChildren() const = 0;
        virtual const IEntityConcreteData* getChild(size_t idx, EntityDataAppliedDelta& buffer) const = 0;
        virtual size_t getNumComponents() const = 0;
        virtual std::pair<std::string_view, const ConfigNode*> getComponentApplied(size_t idx, ConfigNode& buffer) const
        {
	        auto [name, data, delta] = getComponentAndDelta(idx);
            if (delta) {
                buffer = data ? ConfigNode(*data) : ConfigNode(ConfigNode::MapType());
                buffer.applyDelta(*delta);
	            return { name, &buffer };
            }
            return { name, data };
        }
        virtual std::tuple<std::string_view, const ConfigNode*, const ConfigNode*> getComponentAndDelta(size_t idx) const = 0;

		virtual bool hasChildWithUUID(const UUIDv4& uuid) const;
	};

    class IComponentConfigNodeFormatCallback {
    public:
        virtual ~IComponentConfigNodeFormatCallback() = default;
        virtual void process(std::string_view componentName, std::string_view fieldName, ConfigNode& data) const = 0;
    };
	
    class EntityData final : public IEntityConcreteData {
    	friend class EntityDataDelta;
    	
    public:
    	EntityData();
    	
        explicit EntityData(UUIDv4 instanceUUID);
    	EntityData(const ConfigNode& data, bool isPrefab);
        EntityData(const EntityData& other) = default;
    	EntityData(EntityData&& other) noexcept = default;
    	EntityData& operator=(const EntityData& other) = delete;
    	EntityData& operator=(EntityData&& other) noexcept = default;
	    explicit EntityData(const EntityDataDelta& delta);

    	ConfigNode toConfigNode(bool allowPrefabUUID) const;
        String toYAML() const;
        String toBareStuctureYAML() const;

    	void serialize(Serializer& s) const;
    	void deserialize(Deserializer& s);

    	const String& getName() const override { return name; }
    	const String& getPrefab() const override { return prefab; }
    	const String& getIcon() const { return icon; }
    	const String& getVariant() const override { return variant; }
    	const String& getEnableRules() const override { return enableRules; }
        uint8_t getFlags() const override { return flags; }
        bool getFlag(Flag flag) const override;
    	const UUIDv4& getInstanceUUID() const override { return instanceUUID; }
    	const UUIDv4& getPrefabUUID() const override { return prefabUUID; }
    	const UUIDv4& getParentUUID() const override { return parentUUID; }

    	const Vector<EntityData>& getChildren() const { return children; }
    	Vector<EntityData>& getChildren() { return children; }
        size_t getNumChildren() const override;
        const EntityData& getChild(size_t idx) const;
	    const IEntityConcreteData* getChild(size_t idx, EntityDataAppliedDelta& buffer) const override;

        const Vector<std::pair<String, ConfigNode>>& getComponents() const { return components; }
    	Vector<std::pair<String, ConfigNode>>& getComponents() { return components; }
        bool hasComponent(const String& componentName) const;
        size_t getNumComponents() const override;
        const std::pair<String, ConfigNode>& getComponent(size_t idx) const;
    	std::tuple<std::string_view, const ConfigNode*, const ConfigNode*> getComponentAndDelta(size_t idx) const override;
        const ConfigNode* tryGetComponent(const String& componentName) const;

        bool fillEntityDataStack(Vector<const EntityData*>& stack, const UUIDv4& entityId) const;

  	    const EntityData* tryGetPrefabUUID(const UUIDv4& uuid) const;
        const EntityData* tryGetInstanceUUID(const UUIDv4& uuid) const;
    	EntityData* tryGetInstanceUUID(const UUIDv4& uuid);
        const ConfigNode& getFieldData(const String& componentName, const String& fieldName) const;
        
    	void setName(String name);
    	void setPrefab(String prefab);
    	void setIcon(String icon);
        void setVariant(String variant);
        void setEnableRules(String enableRules);
        bool setFlag(Flag flag, bool value);
        void randomiseInstanceUUIDs();
    	void setInstanceUUID(UUIDv4 instanceUUID);
    	void setPrefabUUID(UUIDv4 prefabUUID);
        void setParentUUID(UUIDv4 parentUUID);
	   	void setChildren(Vector<EntityData> children);
    	void setComponents(Vector<std::pair<String, ConfigNode>> components);
        void setComponent(const String& componentName, ConfigNode data);

    	void applyDelta(const EntityDataDelta& delta);
        static EntityData applyDelta(EntityData src, const EntityDataDelta& delta);

    	bool matchesUUID(const UUIDv4& uuid) const;
    	bool matchesUUID(const EntityData& other) const;

        void updateComponent(const String& id, const ConfigNode& data);
        void updateChild(const EntityData& instanceChildData);

    	void instantiate(const UUIDv4& uuid);
		void instantiateWith(const EntityData& instance);
	    EntityData instantiateWithAsCopy(const EntityData& instance) const;
	    void instantiatePrefabs(const UUIDv4& rootUUID, const Resources& resources);
	    EntityData instantiatePrefabsAsCopy(const UUIDv4& uuid, const Resources& resources) const;
		bool hasPrefabInstances() const;

        Type getType() const override;

    	void setSceneRoot(bool root);
    	bool isSceneRoot() const;

        std::optional<size_t> getChildIndex(const UUIDv4& uuid) const;

        size_t getSizeBytes() const;

        void generateUUIDs(HashMap<UUIDv4, UUIDv4>& changes, gsl::span<const UUIDv4> uuidsToChange);  // Will change all if the span is empty
        void updateComponentUUIDs(const HashMap<UUIDv4, UUIDv4>& changes);

	    void postProcessAddedChild(const HashSet<String>& ignoreComponents, bool removeEmptyComponents);
        void makeComponentChangesIntoDeltas();

    	void sanitize(const WorldReflection& worldReflection, int mask);
        void ensureComponentConfigNodeFormat(const IComponentConfigNodeFormatCallback& callback);

        bool operator==(const EntityData& other) const;
        bool operator!=(const EntityData& other) const;

    private:

    	Vector<EntityData> children;
    	Vector<std::pair<String, ConfigNode>> components;
        uint8_t flags = 0;
    	bool sceneRoot = false;

    	UUIDv4 instanceUUID;
    	UUIDv4 prefabUUID;
    	UUIDv4 parentUUID;

    	String name;
    	String prefab;
    	String icon;
        String variant;
        String enableRules;

    	void addComponent(String key, ConfigNode data);
    	void parseUUID(UUIDv4& dst, const ConfigNode& node);
    	void generateChildUUID(const UUIDv4& root);
    	void instantiateData(const EntityData& instance);
	    void doInstantiatePrefabs(const UUIDv4& rootUUID, const Resources& resources, int depth);
	};
}
