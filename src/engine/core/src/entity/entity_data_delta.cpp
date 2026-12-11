#include "halley/entity/entity_data_delta.h"

#include "halley/net/interpolators/data_interpolator.h"
#include "halley/entity/entity_data.h"

#include "halley/bytes/byte_serializer.h"
#include "halley/entity/world_reflection.h"
#include "halley/file_formats/yaml_convert.h"

using namespace Halley;


EntityDataDelta::Options::Options() = default;

void EntityDataDelta::Options::setReflection(const WorldReflection& reflection)
{
	worldReflection = &reflection;
	ignoreComponentIds.reset();
    for (const auto& componentName: ignoreComponents) {
        const auto& reflector = reflection.getComponentReflector(componentName);
        ignoreComponentIds.set(reflector.getIndex());
    }
}

namespace {
	Vector<std::string_view> getFieldsMissingFromDelta(const ConfigNode& from, const ConfigNode& to, const ComponentReflector& reflector)
	{
		Vector<std::string_view> result;
		if (from.getType() == ConfigNodeType::Map && to.getType() == ConfigNodeType::DeltaMap) {
			for (const auto& [k, v]: from.asMap()) {
				if (!to.hasKey(k)) {
					if (v != reflector.getDefaultFieldValue(k)) {
						result += k;
					}
				}
			}
		}
		return result;
	}
}

EntityDataDelta::EntityDataDelta() = default;

EntityDataDelta::EntityDataDelta(const EntityData& to, const Options& options)
	: EntityDataDelta(EntityData(), to, options)
{
}

EntityDataDelta::EntityDataDelta(EntityData&& to, const Options& options)
	: EntityDataDelta(EntityData(), std::move(to), options)
{
}

EntityDataDelta::EntityDataDelta(const EntityData& from, const EntityData& to, const Options& options)
	: EntityDataDelta(from, to, to.getInstanceUUID(), Mode::Regular, options)
{
}

EntityDataDelta::EntityDataDelta(const EntityData& from, EntityData&& to, const Options& options)
{
	auto rootUUID = to.getInstanceUUID();
	make(from, std::move(to), rootUUID, Mode::Regular, options);
}

EntityDataDelta::EntityDataDelta(const EntityData& from, const EntityData& to, const UUIDv4& rootUUID, Mode mode, const Options& options)
{
	make(from, to, rootUUID, mode, options);
}

EntityDataDelta::EntityDataDelta(const EntityData& from, EntityData&& to, const UUIDv4& rootUUID, Mode mode, const Options& options)
{
	make(from, std::move(to), rootUUID, mode, options);
}

template <typename To>
void EntityDataDelta::make(const EntityData& from, To&& to, const UUIDv4& rootUUID, Mode mode, const Options& options)
{
	HalleyAssertDev(!options.missingFieldsAreDefault || options.worldReflection); // missing fields requires world reflection

	// In Instancing mode, "from" is an uninstantiated prefab, so use the instance UUIDs that EntityData::doInstantiatePrefabs() would have given it
	const auto fromInstanceUUID = mode == Mode::Instancing ?
		(to.instanceUUID == rootUUID ? rootUUID : rootUUID ^ from.prefabUUID) :
		from.instanceUUID;

	auto matchesEntityUUIDs = [](const UUIDv4& instanceUUID, const UUIDv4& prefabUUID, const UUIDv4& otherInstanceUUID, const UUIDv4& otherPrefabUUID)
	{
		if (instanceUUID.isValid()) {
			return instanceUUID == otherInstanceUUID || instanceUUID == otherPrefabUUID || (prefabUUID.isValid() && prefabUUID == otherInstanceUUID);
		} else if (prefabUUID.isValid()) {
			return prefabUUID == otherPrefabUUID;
		} else {
			return false;
		}
	};

	if (from.prefab != to.prefab) {
		prefab = forwardLike<To>(to.prefab);
	}
	if (from.name != to.name && options.canSerializeName) {
		name = forwardLike<To>(to.name);
	}
	if (from.icon != to.icon && options.canSerializeIcon) {
		icon = forwardLike<To>(to.icon);
	}
	if (from.variant != to.variant) {
		variant = forwardLike<To>(to.variant);
	}
	if (from.enableRules != to.enableRules) {
		enableRules = forwardLike<To>(to.enableRules);
	}
	if (from.flags != to.flags) {
		flagsAdded = to.flags & ~from.flags;
		flagsRemoved = ~to.flags & from.flags;
	}
	if (fromInstanceUUID != to.instanceUUID) {
		instanceUUID = to.instanceUUID;
	}
	if (from.prefabUUID != to.prefabUUID) {
		prefabUUID = to.prefabUUID;
	}
	if (from.parentUUID != to.parentUUID) {
		parentUUID = to.parentUUID;
	}

	// Children
	if (!options.shallow) {
		for (auto& toChild: to.children) {
			if (!options.allowNonSerializable && toChild.getFlag(IEntityConcreteData::Flag::NotSerializable)) {
				// Ignore non-serializables
				continue;
			}
			// Try to find a matching child in source data.
			bool alreadyExists = false;
			for (const auto& fromChild : from.children) {
				const auto fromChildInstanceUUID = mode == Mode::Instancing ? rootUUID ^ fromChild.prefabUUID : fromChild.instanceUUID;
				if (fromChild.prefabUUID == toChild.prefabUUID) {
					// This might be an instantiated prefab. Mirror the UUID generation in
					// EntityData::doInstantiatePrefabs().
					const auto combined = rootUUID ^ fromChild.prefabUUID;
					alreadyExists = fromChild.prefabUUID == combined || fromChildInstanceUUID == combined;
				}

				if (!alreadyExists) {
					const auto combined = fromChild.prefabUUID ^ to.instanceUUID;
					alreadyExists = matchesEntityUUIDs(fromChildInstanceUUID, fromChild.prefabUUID, toChild.instanceUUID, toChild.prefabUUID) || toChild.matchesUUID(combined);
				}

				if (alreadyExists) {
					// Potentially modified
					const auto uuid = toChild.instanceUUID.isValid() ? toChild.instanceUUID : toChild.prefabUUID;
					auto delta = EntityDataDelta(fromChild, forwardLike<To>(toChild), rootUUID, mode, options);
					delta.setParentUUID(std::nullopt);
					if (delta.hasChange()) {
						childrenChanged.emplace_back(uuid, std::move(delta));
					}
					break;
				}
			}
			if (!alreadyExists) {
				// Inserted
				childrenAdded.emplace_back(forwardLike<To>(toChild));
				childrenAdded.back().postProcessAddedChild(options.ignoreComponents, options.omitEmptyComponents);
			}
		}
		for (const auto& fromChild: from.children) {
			const auto fromChildInstanceUUID = mode == Mode::Instancing ? rootUUID ^ fromChild.prefabUUID : fromChild.instanceUUID;
			if (!options.allowNonSerializable && fromChild.getFlag(IEntityConcreteData::Flag::NotSerializable)) {
				// Ignore non-serializables
				continue;
			}
			bool stillExists = false;
			for (const auto& toChild : to.children) {
				if (fromChild.prefabUUID == toChild.prefabUUID) {
					// This might be an instantiated prefab. Mirror the UUID generation in
					// EntityData::doInstantiatePrefabs().
					const auto combined = rootUUID ^ fromChild.prefabUUID;
					stillExists = fromChild.prefabUUID == combined || fromChildInstanceUUID == combined;
				}

				if (!stillExists) {
					const auto combined = fromChild.prefabUUID ^ to.instanceUUID;
					stillExists = matchesEntityUUIDs(toChild.instanceUUID, toChild.prefabUUID, fromChildInstanceUUID, fromChild.prefabUUID) || toChild.matchesUUID(combined);
				}

				if (stillExists) {
					break;
				}
			}
			if (!stillExists) {
				// Removed
				childrenRemoved.emplace_back(fromChildInstanceUUID.isValid() ? fromChildInstanceUUID : fromChild.prefabUUID);
			}
		}
	}
	if (options.preserveChildOrder) {
		// TODO
	}

	// Components
	for (auto& toComponent: to.components) {
		const String& compId = toComponent.first;

		if (!options.ignoreComponents.contains(compId)) {
			const auto fromIter = std::find_if(from.components.begin(), from.components.end(), [&] (const auto& e) { return e.first == toComponent.first; });
			if (fromIter != from.components.end()) {
				// Potentially modified, compute delta
				ConfigNode delta;
				if (options.interpolatorSet) {
					delta = options.interpolatorSet->createComponentDelta(fromInstanceUUID, fromIter->first, fromIter->second, toComponent.second);
				} else if (options.deltaComponents) {
					const auto missingFields = options.missingFieldsAreDefault
						? getFieldsMissingFromDelta(fromIter->second, toComponent.second, options.worldReflection->getComponentReflector(fromIter->first))
						: Vector<std::string_view>();

					delta = ConfigNode::createDelta(fromIter->second, forwardLike<To>(toComponent.second));
					
					if (!missingFields.empty() && (delta.getType() == ConfigNodeType::DeltaMap || delta.getType() == ConfigNodeType::Noop)) {
						delta.ensureType(ConfigNodeType::DeltaMap);
						for (const auto fieldName: missingFields) {
							delta[fieldName] = ConfigNode(ConfigNode::DelType());
						}
					}
				} else {
					// Can't forward this, will be used again in a few lines
					delta = ConfigNode::createDelta(fromIter->second, std::as_const(toComponent.second));
				}

				if (delta.getType() == ConfigNodeType::DeltaMap && !delta.asMap().empty()) {
					if (options.deltaComponents) {
						componentsChanged.emplace_back(toComponent.first, std::move(delta));
					} else {
						componentsChanged.emplace_back(toComponent.first, forwardLike<To>(toComponent.second));
					}
				}
			} else {
				// Inserted
				if (!options.ignoreInsertComponents.contains(compId)) {
					componentsChanged.emplace_back(toComponent.first, ConfigNode::createDelta(ConfigNode::MapType(), forwardLike<To>(toComponent.second)));
				}
			}
		}
	}
	if (!options.ignoreComponentsRemoved) {
		for (const auto& fromComponent: from.components) {
			const String& compId = fromComponent.first;
			if (options.ignoreComponents.find(compId) == options.ignoreComponents.end()) {
				const bool stillExists = std::find_if(to.components.begin(), to.components.end(), [&] (const auto& e) { return e.first == compId; }) != to.components.end();
				if (!stillExists) {
					// Removed
					componentsRemoved.emplace_back(compId);
				}
			}
		}
	}
	if (options.preserveComponentOrder) {
		Vector<String> fromOrder;
		Vector<String> toOrder;
		for (const auto& c: from.components) {
			fromOrder.push_back(c.first);
		}
		for (const auto& c: to.components) {
			toOrder.push_back(c.first);
		}
		if (fromOrder != toOrder) {
			componentOrder = std::move(toOrder);
		}
	}
}

bool EntityDataDelta::hasChange(bool includeUUIDs) const
{
	return name || prefab || icon || variant || enableRules || flagsAdded || flagsRemoved
		|| !componentsChanged.empty() || !componentsRemoved.empty() || !componentOrder.empty()
		|| !childrenChanged.empty() || !childrenAdded.empty() || !childrenRemoved.empty() || !childrenOrder.empty()
		|| (includeUUIDs && (parentUUID || instanceUUID || prefabUUID));
}

void EntityDataDelta::serialize(Serializer& s) const
{
	uint32_t fieldsPresent = getFieldsPresent();
	s << fieldsPresent;

	auto encodeField = [&] (auto& v, FieldId id)
	{
		if (isFieldPresent(fieldsPresent, id)) {
			s << v;
		}
	};

	auto encodeOptField = [&] (auto& v, FieldId id)
	{
		if (isFieldPresent(fieldsPresent, id)) {
			s << v.value();
		}
	};

	encodeOptField(name, FieldId::Name);
	encodeOptField(prefab, FieldId::Prefab);
	encodeOptField(instanceUUID, FieldId::InstanceUUID);
	encodeOptField(prefabUUID, FieldId::PrefabUUID);
	encodeOptField(parentUUID, FieldId::ParentUUID);
	encodeField(childrenChanged, FieldId::ChildrenChanged);
	encodeField(childrenAdded, FieldId::ChildrenAdded);
	encodeField(childrenRemoved, FieldId::ChildrenRemoved);
	encodeField(childrenOrder, FieldId::ChildrenOrder);
	encodeField(componentsChanged, FieldId::ComponentsChanged);
	encodeField(componentsRemoved, FieldId::ComponentsRemoved);
	encodeField(componentOrder, FieldId::ComponentsOrder);
	encodeOptField(icon, FieldId::Icon);
	encodeOptField(variant, FieldId::Variant);
	encodeOptField(enableRules, FieldId::EnableRules);
	encodeField(flagsAdded, FieldId::FlagsAdded);
	encodeField(flagsRemoved, FieldId::FlagsRemoved);
}

void EntityDataDelta::deserialize(Deserializer& s)
{
	uint32_t fieldsPresent;
	s >> fieldsPresent;

	auto decodeField = [&] (auto& v, FieldId id)
	{
		if (isFieldPresent(fieldsPresent, id)) {
			s >> v;
		}
	};

	auto decodeOptField = [&] (auto& v, FieldId id)
	{
		if (isFieldPresent(fieldsPresent, id)) {
			std::remove_reference_t<decltype(*v)> tmp;
			s >> tmp;
			v = std::move(tmp);
		}
	};

	decodeOptField(name, FieldId::Name);
	decodeOptField(prefab, FieldId::Prefab);
	decodeOptField(instanceUUID, FieldId::InstanceUUID);
	decodeOptField(prefabUUID, FieldId::PrefabUUID);
	decodeOptField(parentUUID, FieldId::ParentUUID);
	decodeField(childrenChanged, FieldId::ChildrenChanged);
	decodeField(childrenAdded, FieldId::ChildrenAdded);
	decodeField(childrenRemoved, FieldId::ChildrenRemoved);
	decodeField(childrenOrder, FieldId::ChildrenOrder);
	decodeField(componentsChanged, FieldId::ComponentsChanged);
	decodeField(componentsRemoved, FieldId::ComponentsRemoved);
	decodeField(componentOrder, FieldId::ComponentsOrder);
	decodeOptField(icon, FieldId::Icon);

	// FlagsSet are read for backwards compatibility
	std::optional<uint8_t> flagsSet;
	decodeOptField(flagsSet, FieldId::FlagsSet);
	if (flagsSet) {
		const auto removeMask = static_cast<uint8_t>(IEntityConcreteData::Flag::Disabled) | static_cast<uint8_t>(IEntityConcreteData::Flag::NotSelectable);
		flagsAdded = *flagsSet;
		flagsRemoved = (~*flagsSet) & removeMask;
	}

	decodeOptField(variant, FieldId::Variant);
	decodeOptField(enableRules, FieldId::EnableRules);
	decodeField(flagsAdded, FieldId::FlagsAdded);
	decodeField(flagsRemoved, FieldId::FlagsRemoved);

	if (deserializeChildrenComponentsAsDeltas) {
		for (auto& c : childrenAdded) {
			c.makeComponentChangesIntoDeltas();
		}
	}

	assignChildUUIDs();
}

void EntityDataDelta::setInstanceUUID(std::optional<UUIDv4> uuid)
{
	instanceUUID = uuid;
}

void EntityDataDelta::setPrefabUUID(std::optional<UUIDv4> uuid)
{
	prefabUUID = uuid;
}

void EntityDataDelta::setParentUUID(std::optional<UUIDv4> uuid)
{
	parentUUID = uuid;
}

void EntityDataDelta::randomiseInstanceUUIDs()
{
	instanceUUID = UUIDv4::generate();
	for (auto& c: childrenAdded) {
		c.randomiseInstanceUUIDs();
	}
	for (auto& c: childrenChanged) {
		c.second.randomiseInstanceUUIDs();
	}
}

void EntityDataDelta::assignChildUUIDs()
{
	for (auto& c: childrenChanged) {
		c.second.setInstanceUUID(c.first);
		c.second.assignChildUUIDs();
	}
}

ConfigNode* EntityDataDelta::tryGetComponentChanged(const String& compName)
{
	for (auto& [k, v]: componentsChanged) {
		if (k == compName) {
			return &v;
		}
	}
	return nullptr;
}

const ConfigNode* EntityDataDelta::tryGetComponentChanged(const String& compName) const
{
	for (auto& [k, v]: componentsChanged) {
		if (k == compName) {
			return &v;
		}
	}
	return nullptr;
}

bool EntityDataDelta::isSimpleDelta() const
{
	if (!childrenAdded.empty() || !childrenRemoved.empty() || prefab) {
		return false;
	}

	for (auto& child: childrenChanged) {
		if (!child.second.isSimpleDelta()) {
			return false;
		}
	}

	return true;
}

IEntityData::Type EntityDataDelta::getType() const
{
	return Type::Delta;
}

void EntityDataDelta::instantiate(const UUIDv4& uuid)
{
	for (auto& c: childrenAdded) {
		c.instantiate(uuid);
	}
	for (auto& c: childrenChanged) {
		c.first = UUIDv4::xorUUIDs(uuid, c.first);
		c.second.instantiate(uuid);
	}
	for (auto& c: childrenRemoved) {
		c = UUIDv4::xorUUIDs(uuid, c);
	}
	for (auto& c: childrenOrder) {
		c = UUIDv4::xorUUIDs(uuid, c);
	}
}

EntityDataDelta EntityDataDelta::instantiateAsCopy(const UUIDv4& uuid) const
{
	EntityDataDelta result = *this;
	result.instantiate(uuid);
	return result;
}

bool EntityDataDelta::modifiesTheSameAs(const EntityDataDelta& other) const
{
	if (getFieldsPresent() != other.getFieldsPresent()) {
		return false;
	}

	if (!childrenAdded.empty() || !childrenRemoved.empty() || !childrenChanged.empty() || !childrenOrder.empty()) {
		return false;
	}

	if (!componentsRemoved.empty() || !componentOrder.empty()) {
		return false;
	}

	if (componentsChanged.size() != other.componentsChanged.size()) {
		return false;
	}

	return getComponentEmptyStructure() == other.getComponentEmptyStructure();
}

ConfigNode EntityDataDelta::toConfigNode() const
{
	ConfigNode::MapType result;

	if (name) {
		result["name"] = name.value();
	}
	if (prefab) {
		result["prefab"] = prefab.value();
	}
	if (icon) {
		result["icon"] = icon.value();
	}
	if (variant) {
		result["variant"] = variant.value();
	}
	if (enableRules) {
		result["enableRules"] = enableRules.value();
	}
	if (instanceUUID) {
		result["uuid"] = instanceUUID->toString();
	}
	if (prefabUUID) {
		result["prefabUUID"] = prefabUUID->toString();
	}
	if (parentUUID) {
		result["parent"] = parentUUID->toString();
	}
	if (flagsAdded) {
		result["flagsAdded"] = static_cast<int>(flagsAdded);
	}
	if (flagsRemoved) {
		result["flagsRemoved"] = static_cast<int>(flagsRemoved);
	}

	if (!componentsChanged.empty()) {
		ConfigNode::SequenceType compNodes;
		for (const auto& comp: componentsChanged) {
			ConfigNode::MapType entry;
			entry[comp.first] = ConfigNode(comp.second);
			compNodes.emplace_back(std::move(entry));
		}
		result["componentsChanged"] = std::move(compNodes);
	}

	if (!componentsRemoved.empty()) {
		result["componentsRemoved"] = componentsRemoved;
	}

	if (!componentOrder.empty()) {
		result["componentOrder"] = componentOrder;
	}

	if (!childrenAdded.empty()) {
		ConfigNode::SequenceType childNodes;
		for (const auto& child: childrenAdded) {
			childNodes.emplace_back(child.toConfigNode(true));
		}
		result["childrenAdded"] = std::move(childNodes);
	}

	if (!childrenChanged.empty()) {
		ConfigNode::SequenceType childNodes;
		for (const auto& child: childrenChanged) {
			ConfigNode::MapType entry;
			entry[toString(child.first)] = ConfigNode(child.second.toConfigNode());
			childNodes.emplace_back(std::move(entry));
		}
		result["childrenChanged"] = std::move(childNodes);
	}

	if (!childrenRemoved.empty()) {
		result["childrenRemoved"] = childrenRemoved;
	}

	if (!childrenOrder.empty()) {
		result["childrenOrder"] = childrenOrder;
	}
	
	return ConfigNode(std::move(result));
}

String EntityDataDelta::toYAML() const
{
	YAMLConvert::EmitOptions options;
	options.mapKeyOrder = {{ "name", "prefab", "icon", "flagsAdded", "flagsRemoved", "uuid", "prefabUUID", "parent", "components", "children" }};
	return YAMLConvert::generateYAML(toConfigNode(), options);
}

bool EntityDataDelta::operator==(const EntityDataDelta& other) const
{
	return name == other.name &&
		prefab == other.prefab &&
		icon == other.icon &&
		variant == other.variant &&
		enableRules == other.enableRules &&
		flagsAdded == other.flagsAdded &&
		flagsRemoved == other.flagsRemoved &&
		instanceUUID == other.instanceUUID &&
		prefabUUID == other.prefabUUID &&
		parentUUID == other.parentUUID &&
		componentsChanged == other.componentsChanged &&
		componentsRemoved == other.componentsRemoved &&
		componentOrder == other.componentOrder &&
		childrenAdded == other.childrenAdded &&
		childrenChanged == other.childrenChanged &&
		childrenRemoved == other.childrenRemoved &&
		childrenOrder == other.childrenOrder;
}

bool EntityDataDelta::operator!=(const EntityDataDelta& other) const
{
	return !(*this == other);
}

void EntityDataDelta::sanitize(const WorldReflection& worldReflection, int mask, bool pruneEmptyComponents)
{
	for (auto& child: childrenAdded) {
		child.sanitize(worldReflection, mask);
	}

	for (auto& child: childrenChanged) {
		child.second.sanitize(worldReflection, mask, pruneEmptyComponents);
	}

	Vector<uint16_t> toPrune;
	for (size_t i = 0; i < componentsChanged.size(); ++i) {
		auto& e = componentsChanged[i];
		const auto& componentId = e.first;
		auto& data = e.second;

		const bool canPrune = pruneEmptyComponents && (data.getType() == ConfigNodeType::Map || data.getType() == ConfigNodeType::DeltaMap) && !data.asMap().empty();
		worldReflection.getComponentReflector(componentId).sanitize(data, mask);
		if (canPrune && data.asMap().empty()) {
			toPrune += static_cast<uint16_t>(i);
		}
	}

	while (!toPrune.empty()) {
		componentsChanged.erase(componentsChanged.begin() + toPrune.back());
		toPrune.pop_back();
	}
}

void EntityDataDelta::stripComponentChanges(std::string_view componentName)
{
	std_ex::erase_if_key(componentsChanged, [&] (const auto& k) { return k == componentName; });
	std_ex::erase(componentsRemoved, componentName);

	for (auto& child: childrenChanged) {
		child.second.stripComponentChanges(componentName);
	}
}

void EntityDataDelta::stripAllComponentRemove()
{
	componentsRemoved.clear();

	for (auto& child: childrenChanged) {
		child.second.stripAllComponentRemove();
	}
}

static ConfigNode getEmptyConfigNodeStructure(const ConfigNode& node)
{
	if (node.getType() == ConfigNodeType::Map || node.getType() == ConfigNodeType::DeltaMap) {
		ConfigNode::MapType result;
		for (const auto& [k, v]: node.asMap()) {
			result[k] = getEmptyConfigNodeStructure(v);
		}
		return result;
	}
	if (node.getType() == ConfigNodeType::Sequence || node.getType() == ConfigNodeType::DeltaSequence) {
		ConfigNode::SequenceType result;
		for (const auto& v: node.asSequence()) {
			result.emplace_back(getEmptyConfigNodeStructure(v));
		}
		return result;
	}
	return ConfigNode();
}

Vector<std::pair<String, ConfigNode>> EntityDataDelta::getComponentEmptyStructure() const
{
	Vector<std::pair<String, ConfigNode>> result;

	for (const auto& c: componentsChanged) {
		result.emplace_back(c.first, getEmptyConfigNodeStructure(c.second));
	}
	
	return result;
}

uint32_t EntityDataDelta::getFieldBit(FieldId id)
{
	return static_cast<uint32_t>(1 << static_cast<int>(id));
}

void EntityDataDelta::setFieldPresent(uint32_t& value, FieldId id, bool present)
{
	if (present) {
		value |= getFieldBit(id);
	} else {
		value &= ~getFieldBit(id);
	}
}

bool EntityDataDelta::isFieldPresent(uint32_t value, FieldId id)
{
	return (value & getFieldBit(id)) != 0;
}

uint32_t EntityDataDelta::getFieldsPresent() const
{
	uint32_t value = 0;
	
	auto checkField = [&] (const auto& v, FieldId id)
	{
		if (v) {
			setFieldPresent(value, id, true);
		}
	};

	auto checkFieldVec = [&] (const auto& v, FieldId id)
	{
		if (!v.empty()) {
			setFieldPresent(value, id, true);
		}
	};

	checkField(name, FieldId::Name);
	checkField(prefab, FieldId::Prefab);
	checkField(instanceUUID, FieldId::InstanceUUID);
	checkField(prefabUUID, FieldId::PrefabUUID);
	checkField(parentUUID, FieldId::ParentUUID);
	checkFieldVec(childrenChanged, FieldId::ChildrenChanged);
	checkFieldVec(childrenAdded, FieldId::ChildrenAdded);
	checkFieldVec(childrenRemoved, FieldId::ChildrenRemoved);
	checkFieldVec(childrenOrder, FieldId::ChildrenOrder);
	checkFieldVec(componentsChanged, FieldId::ComponentsChanged);
	checkFieldVec(componentsRemoved, FieldId::ComponentsRemoved);
	checkFieldVec(componentOrder, FieldId::ComponentsOrder);
	checkField(icon, FieldId::Icon);
	checkField(variant, FieldId::Variant);
	checkField(enableRules, FieldId::EnableRules);
	checkField(flagsAdded, FieldId::FlagsAdded);
	checkField(flagsRemoved, FieldId::FlagsRemoved);

	return value;
}

void SceneDataDelta::Entry::serialize(Serializer& s) const
{
	int version = 1;
	s << version;
	s << uuid;
	s << hash;
	s << *entityData;
}

void SceneDataDelta::Entry::deserialize(Deserializer& s)
{
	int version;
	s >> version;
	s >> uuid;
	s >> hash;
	auto data = std::make_shared<EntityDataDelta>();
	s >> *data;
	entityData = std::move(data);
}

ConfigNode SceneDataDelta::Entry::toConfigNode() const
{
	ConfigNode result;
	result["uuid"] = uuid;
	result["hash"] = static_cast<int64_t>(hash);
	result["entityData"] = *entityData;
	return result;
}

void SceneDataDelta::addEntity(Entry entry)
{
	index[entry.uuid] = static_cast<uint32_t>(entities.size());
	entities.emplace_back(std::move(entry));
}

void SceneDataDelta::addEntity(const UUIDv4& uuid, uint64_t hash, EntityDataDelta entityData)
{
	entityData.assignChildUUIDs();
	addEntity(Entry{ .uuid = uuid, .hash = hash, .entityData = std::make_shared<const EntityDataDelta>(std::move(entityData)) });
}

const Vector<SceneDataDelta::Entry>& SceneDataDelta::getEntities() const
{
	return entities;
}

const SceneDataDelta::Entry* SceneDataDelta::tryGetEntity(const UUIDv4& uuid) const
{
	const auto iter = index.find(uuid);
	if (iter != index.end()) {
		return &entities[iter->second];
	} else {
		return nullptr;
	}
}

void SceneDataDelta::serialize(Serializer& s) const
{
	int version = 2;
	s << version;
	s << entities;
}

void SceneDataDelta::deserialize(Deserializer& s)
{
	int version;
	s >> version;

	if (version == 1) {
		Vector<std::pair<UUIDv4, EntityDataDelta>> es;
		s >> es;
		entities.resize(es.size());
		for (size_t i = 0; i < es.size(); ++i) {
			entities[i].uuid = es[i].first;
			entities[i].entityData = std::make_shared<const EntityDataDelta>(std::move(es[i].second));
		}
	} else if (version == 2) {
		s >> entities;
	} else {
		throw Exception("Unknown SceneDataDelta version: " + toString(version), 0);
	}

	buildIndex();
}

ConfigNode SceneDataDelta::toConfigNode() const
{
	ConfigNode::MapType result;
	result["entities"] = entities;
	return result;
}

void SceneDataDelta::buildIndex()
{
	index.clear();
	for (size_t i = 0; i < entities.size(); ++i) {
		index[entities[i].uuid] = static_cast<uint32_t>(i);
	}
}

ConfigNode ConfigNodeSerializer<EntityDataDelta>::serialize(const EntityDataDelta& entityData, const EntitySerializationContext& context)
{
	return entityData.toConfigNode();
}

EntityDataDelta ConfigNodeSerializer<EntityDataDelta>::deserialize(const EntitySerializationContext& context, const ConfigNode& node)
{
	throw Exception("EntityDataDelta deserialization is not implemented", HalleyExceptions::Entity);
}

void ConfigNodeSerializer<EntityDataDelta>::deserialize(const EntitySerializationContext& context, const ConfigNode& node, EntityDataDelta& target)
{
	throw Exception("EntityDataDelta deserialization is not implemented", HalleyExceptions::Entity);
}
