#pragma once

#include "entity_data_delta.h"

namespace Halley {
    class EntityDataAppliedDelta final : public IEntityConcreteData {
    public:
		EntityDataAppliedDelta() = default;
		EntityDataAppliedDelta(const EntityData& base, const EntityDataDelta* delta, const UUIDv4& rootUUID, bool isRoot);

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
		bool hasChildWithUUID(const UUIDv4& uuid) const override;

    private:
		const EntityData* base = nullptr;
		const EntityDataDelta* delta = nullptr;
		UUIDv4 rootUUID;
		UUIDv4 instanceUUID;
		bool isRoot = true;
		Vector<int16_t> componentsAdded;
    };
}
