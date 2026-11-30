#pragma once
#include "entity_data.h"

namespace Halley {
	class EntityDataInstanced final : public IEntityConcreteData {
	public:
		EntityDataInstanced() = default;
		EntityDataInstanced(const EntityData& prefabData, const IEntityConcreteData& instanceData, bool allowAddComponensNotInPrefab);
		EntityDataInstanced(const EntityData& prefabData, const UUIDv4& rootInstanceUUID);

		Type getType() const override;

		const String& getName() const override;
		const String& getPrefab() const override;
		const String& getVariant() const override;
		const String& getEnableRules() const override;
		uint8_t getFlags() const override;
		bool getFlag(Flag flag) const override;
		const UUIDv4& getInstanceUUID() const override;
		const UUIDv4& getPrefabUUID() const override;
		const UUIDv4& getParentUUID() const override;
		size_t getNumChildren() const override;
		const IEntityConcreteData* getChild(size_t idx, EntityDataAppliedDelta& buffer) const override;
		size_t getNumComponents() const override;
		std::tuple<std::string_view, const ConfigNode*, const ConfigNode*> getComponentAndDelta(size_t idx) const override;

	private:
		EntityDataInstanced(const EntityData& prefabData, const IEntityConcreteData& instanceData, bool allowAddComponensNotInPrefab, const UUIDv4& rootInstanceUUID);

		const EntityData* prefabData = nullptr;
		UUIDv4 instanceUUID;
		uint8_t flags = 0;
		String variant;
		String enableRules;

		Vector<EntityDataInstanced> children;
		Vector<const EntityData*> childrenAdded;
		HashMap<String, std::pair<String, ConfigNode>> componentOverrides;
		Vector<std::pair<String, ConfigNode>> componentsAdded;
	};
}
