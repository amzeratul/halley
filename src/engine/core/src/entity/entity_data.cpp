#include "halley/entity/entity_data.h"
#include "halley/entity/entity_data_delta.h"

#include "halley/bytes/byte_serializer.h"
#include "halley/entity/entity_data_applied_delta.h"
#include "halley/entity/world_reflection.h"
#include "halley/file_formats/yaml_convert.h"
#include "halley/support/logger.h"
#include "halley/utils/algorithm.h"
#include "halley/utils/memory_usage_calculator.h"
using namespace Halley;

EntityChangeOperation EntityChangeOperation::clone() const
{
	EntityChangeOperation result;
	result.entityId = entityId;
	result.parent = parent;
	result.childIndex = childIndex;

	if (data) {
		if (data->getType() == IEntityData::Type::Delta) {
			result.data = std::make_unique<EntityDataDelta>(dynamic_cast<EntityDataDelta&>(*data));
		} else {
			result.data = std::make_unique<EntityData>(dynamic_cast<EntityData&>(*data));
		}
	}

	return result;
}

bool EntityChangeOperation::operator==(const EntityChangeOperation& other) const
{
	if (!!data ^ !other.data) {
		return false;
	}
	if (data && other.data) {
		if (data->getType() != other.data->getType()) {
			return false;
		}
		// TODO, compare datas
	}

	return entityId == other.entityId && parent == other.parent && childIndex == other.childIndex;
}

bool EntityChangeOperation::operator!=(const EntityChangeOperation& other) const
{
	return !(*this == other);
}

bool IEntityConcreteData::hasChildWithUUID(const UUIDv4& uuid) const
{
	const auto n = getNumChildren();
	for (size_t i = 0; i < n; ++i) {
		EntityDataAppliedDelta buffer;
		if (auto* child = getChild(i, buffer); child && child->getInstanceUUID() == uuid) {
			return true;
		}
	}
	return false;
}

EntityData::EntityData()
{}

EntityData::EntityData(UUIDv4 instanceUUID)
	: instanceUUID(instanceUUID)
{
}

EntityData::EntityData(const ConfigNode& data, bool isPrefab)
{
	name = data["name"].asString("");
	prefab = data["prefab"].asString("");
	icon = data["icon"].asString("");
	variant = data["variant"].asString("");
	enableRules = data["enableRules"].asString("");
	flags = static_cast<uint8_t>(data["flags"].asInt(0));

	if (isPrefab) {
		parseUUID(prefabUUID, data["uuid"]);
		if (!prefabUUID.isValid()) {
			prefabUUID = UUIDv4::generate();
		}
		instanceUUID = prefabUUID;
	} else {
		parseUUID(instanceUUID, data["uuid"]);
		parseUUID(prefabUUID, data["prefabUUID"]);

		if (!instanceUUID.isValid()) {
			instanceUUID = UUIDv4::generate();
		}
	}
	parseUUID(parentUUID, data["parent"]);

	if (data.hasKey("components")) {
		for (const auto& compMap: data["components"].asSequence()) {
			for (const auto& [k, v]: compMap.asMap()) {
				addComponent(k, ConfigNode(v));
			}
		}
	}

	if (data.hasKey("children")) {
		for (const auto& childNode: data["children"].asSequence()) {
			children.emplace_back(childNode, isPrefab);
		}
	}
}

EntityData::EntityData(const EntityDataDelta& delta)
{
	applyDelta(delta);
}

ConfigNode EntityData::toConfigNode(bool allowPrefabUUID) const
{
	ConfigNode::MapType result;

	if (!name.isEmpty()) {
		result["name"] = name;
	}
	if (!prefab.isEmpty()) {
		result["prefab"] = prefab;
	}
	if (!icon.isEmpty()) {
		result["icon"] = icon;
	}
	if (!variant.isEmpty()) {
		result["variant"] = variant;
	}
	if (!enableRules.isEmpty()) {
		result["enableRules"] = enableRules;
	}
	if (instanceUUID.isValid()) {
		result["uuid"] = instanceUUID.toString();
	}
	if (allowPrefabUUID && prefabUUID.isValid()) {
		result["prefabUUID"] = prefabUUID.toString();
	}
	if (parentUUID.isValid()) {
		result["parent"] = parentUUID.toString();
	}
	if (flags != 0) {
		result["flags"] = static_cast<int>(flags);
	}

	if (!components.empty()) {
		ConfigNode::SequenceType compNodes;
		for (const auto& comp: components) {
			ConfigNode::MapType entry;
			entry[comp.first] = ConfigNode(comp.second);
			compNodes.emplace_back(std::move(entry));
		}
		result["components"] = std::move(compNodes);
	}

	if (!children.empty()) {
		ConfigNode::SequenceType childNodes;
		for (const auto& child: children) {
			childNodes.emplace_back(child.toConfigNode(allowPrefabUUID));
		}
		result["children"] = std::move(childNodes);
	}
	
	return ConfigNode(std::move(result));
}

String EntityData::toYAML() const
{
	YAMLConvert::EmitOptions options;
	options.mapKeyOrder = {{ "name", "prefab", "icon", "variant", "flags", "uuid", "prefabUUID", "parent", "components", "children" }};
	return YAMLConvert::generateYAML(toConfigNode(true), options);
}

namespace {
	void stripToBareStructure(ConfigNode& node)
	{
		if (node.getType() == ConfigNodeType::Map || node.getType() == ConfigNodeType::DeltaMap || node.getType() == ConfigNodeType::MapRef) {
			std_ex::erase_if_key(node.asMap(), [] (const String& key)
			{
				return key == "components" || key == "name" || key == "icon" || key == "variant" || key == "flags" || key == "parent";
			});
			for (auto& [k, v]: node.asMap()) {
				stripToBareStructure(v);
			}
		}
		if (node.getType() == ConfigNodeType::Sequence || node.getType() == ConfigNodeType::DeltaSequence) {
			for (auto& v: node.asSequence()) {
				stripToBareStructure(v);
			}
		}
	}
}

String EntityData::toBareStuctureYAML() const
{
	YAMLConvert::EmitOptions options;
	options.mapKeyOrder = {{ "prefab", "uuid", "prefabUUID", "children" }};
	auto result = toConfigNode(true);
	stripToBareStructure(result);
	return YAMLConvert::generateYAML(result, options);
}

void EntityData::serialize(Serializer& s) const
{
	s << EntityDataDelta(*this);
}

void EntityData::deserialize(Deserializer& s)
{
	EntityDataDelta delta;
	delta.deserializeChildrenComponentsAsDeltas = false;
	s >> delta;
	applyDelta(delta);
}

bool EntityData::getFlag(Flag flag) const
{
	return (flags & static_cast<uint8_t>(flag)) != 0;
}

size_t EntityData::getNumChildren() const
{
	return children.size();
}

const EntityData& EntityData::getChild(size_t idx) const
{
	return children[idx];
}

const IEntityConcreteData* EntityData::getChild(size_t idx, EntityDataAppliedDelta& buffer) const
{
	return &children[idx];
}

bool EntityData::hasComponent(const String& componentName) const
{
	return tryGetComponent(componentName) != nullptr;
}

size_t EntityData::getNumComponents() const
{
	return components.size();
}

const std::pair<String, ConfigNode>& EntityData::getComponent(size_t idx) const
{
	return components[idx];
}

std::tuple<std::string_view, const ConfigNode*, const ConfigNode*> EntityData::getComponentAndDelta(size_t idx) const
{
	return { components[idx].first, &components[idx].second, static_cast<const ConfigNode*>(nullptr) };
}

const ConfigNode* EntityData::tryGetComponent(const String& componentName) const
{
	for (const auto& c: components) {
		if (c.first == componentName) {
			return &c.second;
		}
	}
	return nullptr;
}

bool EntityData::fillEntityDataStack(Vector<const EntityData*>& stack, const UUIDv4& entityId) const
{
	if (getInstanceUUID() == entityId) {
		return true;
	}

	for (auto& c : getChildren()) {
		if (c.fillEntityDataStack(stack, entityId)) {
			stack.push_back(this);
			return true;
		}
	}

	return false;
}

const EntityData* EntityData::tryGetPrefabUUID(const UUIDv4& uuid) const
{
	if (!uuid.isValid()) {
		return nullptr;
	}
	
	if (uuid == prefabUUID) {
		return this;
	}

	for (const auto& c: children) {
		const auto* result = c.tryGetPrefabUUID(uuid);
		if (result) {
			return result;
		}
	}

	return nullptr;
}

const EntityData* EntityData::tryGetInstanceUUID(const UUIDv4& uuid) const
{
	HalleyAssertDev(uuid.isValid());
	
	if (uuid == instanceUUID) {
		return this;
	}

	for (const auto& c: children) {
		const auto* result = c.tryGetInstanceUUID(uuid);
		if (result) {
			return result;
		}
	}

	return nullptr;
}

EntityData* EntityData::tryGetInstanceUUID(const UUIDv4& uuid)
{
	HalleyAssertDev(uuid.isValid());
	
	if (uuid == instanceUUID) {
		return this;
	}

	for (auto& c: children) {
		auto* result = c.tryGetInstanceUUID(uuid);
		if (result) {
			return result;
		}
	}

	return nullptr;
}

const ConfigNode& EntityData::getFieldData(const String& componentName, const String& fieldName) const
{
	static ConfigNode undefined;
	
	for (const auto& c: components) {
		if (c.first == componentName) {
			if (c.second.hasKey(fieldName)) {
				return c.second[fieldName];
			}
		}
	}

	return undefined;
}

void EntityData::setName(String name)
{
	this->name = std::move(name);
}

void EntityData::setPrefab(String prefab)
{
	this->prefab = std::move(prefab);
}

void EntityData::setIcon(String icon)
{
	this->icon = std::move(icon);
}

void EntityData::setVariant(String variant)
{
	this->variant = std::move(variant);
}

void EntityData::setEnableRules(String enableRules)
{
	this->enableRules = std::move(enableRules);
}

bool EntityData::setFlag(Flag f, bool value)
{
	const auto flag = static_cast<uint8_t>(f);
	const auto oldValue = flags;
	flags = (flags & ~flag) | (value ? flag : 0);
	return flags != oldValue;
}

void EntityData::randomiseInstanceUUIDs()
{
	instanceUUID = UUIDv4::generate();
	for (auto& c: children) {
		c.randomiseInstanceUUIDs();
	}
}

void EntityData::setInstanceUUID(UUIDv4 instanceUUID)
{
	this->instanceUUID = std::move(instanceUUID);
}

void EntityData::setPrefabUUID(UUIDv4 prefabUUID)
{
	this->prefabUUID = std::move(prefabUUID);
}

void EntityData::setParentUUID(UUIDv4 parentUUID)
{
	this->parentUUID = std::move(parentUUID);
}

void EntityData::setChildren(Vector<EntityData> children)
{
	this->children = std::move(children);
}

void EntityData::setComponents(Vector<std::pair<String, ConfigNode>> components)
{
	this->components = std::move(components);
}

void EntityData::setComponent(const String& componentName, ConfigNode data)
{
	for (auto& c: components) {
		if (c.first == componentName) {
			c.second = std::move(data);
			return;
		}
	}
	components += { componentName, std::move(data) };
}

void EntityData::addComponent(String key, ConfigNode data)
{
	components.emplace_back(std::move(key), std::move(data));
}

void EntityData::parseUUID(UUIDv4& dst, const ConfigNode& node)
{
	if (node.getType() == ConfigNodeType::Bytes) {
		dst = UUIDv4(node.asBytes());
	} else if (node.getType() == ConfigNodeType::String) {
		dst = UUIDv4(node.asString());
	}
}

void EntityData::applyDelta(const EntityDataDelta& delta)
{
	if (delta.name) {
		name = delta.name.value();
	}
	if (delta.prefab) {
		prefab = delta.prefab.value();
	}
	if (delta.icon) {
		icon = delta.icon.value();
	}
	if (delta.variant) {
		variant = delta.variant.value();
	}
	if (delta.enableRules) {
		enableRules = delta.enableRules.value();
	}
	if (delta.flags) {
		flags = delta.flags.value();
	}
	if (delta.instanceUUID) {
		instanceUUID = delta.instanceUUID.value();
	}
	if (delta.prefabUUID) {
		prefabUUID = delta.prefabUUID.value();
	}
	if (delta.parentUUID) {
		parentUUID = delta.parentUUID.value();
	}
	
	for (const auto& childId: delta.childrenRemoved) {
		std_ex::erase_if(children, [&] (const auto& child) { return child.matchesUUID(childId); });
	}
	for (const auto& child: delta.childrenChanged) {
		auto iter = std_ex::find_if(children, [&] (const auto& cur) { return cur.matchesUUID(child.first); });
		if (iter != children.end()) {
			iter->applyDelta(child.second);
		} else {
			children.push_back(EntityData(child.second));
		}
	}
	for (const auto& child: delta.childrenAdded) {
		auto iter = std_ex::find_if(children, [&] (const auto& cur) { return cur.matchesUUID(child); });
		if (iter == children.end()) {
			children.emplace_back(child);
		} else {
			Logger::logWarning("Child already present: " + child.getPrefabUUID().toString());
		}
	}

	if (!delta.childrenOrder.empty()) {
		// TODO
	}
	
	for (const auto& componentId: delta.componentsRemoved) {
		std_ex::erase_if(components, [&] (const auto& component) { return component.first == componentId; });
	}
	for (const auto& component: delta.componentsChanged) {
		if (auto iter = std_ex::find_if(components, [&] (const auto& cur) { return cur.first == component.first; }); iter != components.end()) {
			iter->second.applyDelta(component.second);
		} else {
			components.emplace_back(component.first, ConfigNode::applyDelta(ConfigNode(ConfigNode::MapType()), component.second));
			//components.emplace_back(component.first, component.second);
		}
	}
	if (!delta.componentOrder.empty()) {
		HashMap<String, ConfigNode> compData;
		decltype(components) otherComps;
		for (auto& c: components) {
			if (std_ex::contains(delta.componentOrder, c.first)) {
				compData[c.first] = std::move(c.second);
			} else {
				otherComps.push_back(std::move(c));
			}
		}
		components.clear();

		for (const auto& compName: delta.componentOrder) {
			components.emplace_back(compName, compData.value_or(compName, {}));
		}
		for (auto& c: otherComps) {
			components.push_back(std::move(c));
		}
	}
}

EntityData EntityData::applyDelta(EntityData src, const EntityDataDelta& delta)
{
	src.applyDelta(delta);
	return src;
}

bool EntityData::matchesUUID(const UUIDv4& uuid) const
{
	HalleyAssertDev(uuid.isValid());
	return prefabUUID == uuid || instanceUUID == uuid; 
}

bool EntityData::matchesUUID(const EntityData& other) const
{
	if (instanceUUID.isValid()) {
		if (instanceUUID == other.getInstanceUUID()) {
			return true;
		}

		// Got an instance UUID and no match on instance UUID... but we'll still accept a hybrid match
		return (instanceUUID == other.getPrefabUUID() || (prefabUUID.isValid() && prefabUUID == other.instanceUUID));
	} else if (prefabUUID.isValid()) {
		return prefabUUID == other.getPrefabUUID();
	} else {
		return false; // ?
	}
}

void EntityData::instantiate(const UUIDv4& uuid)
{
	//instanceUUID = uuid; // This doesn't do anything, it immediately gets overriden by the next method...
	generateChildUUID(uuid);
}

void EntityData::instantiateWith(const EntityData& instance)
{
	// This should only be called on the root of prefab
	HalleyAssertDev(instance.instanceUUID.isValid());
	
	instanceUUID = instance.instanceUUID;

	// Update children UUIDs
	for (auto& c: children) {
		c.generateChildUUID(instanceUUID);
	}

	// Update components and children
	instantiateData(instance);

	flags |= instance.flags;
	variant = instance.getVariant();
	if (!instance.enableRules.isEmpty()) {
		enableRules = instance.getEnableRules();
	}
}

EntityData EntityData::instantiateWithAsCopy(const EntityData& instance) const
{
	EntityData clone = *this;
	clone.instantiateWith(instance);
	return clone;
}

void EntityData::instantiatePrefabs(const UUIDv4& rootUUID, const Resources& resources)
{
	doInstantiatePrefabs(rootUUID, resources, 0);
}

void EntityData::doInstantiatePrefabs(const UUIDv4& rootUUID, const Resources& resources, int depth)
{
	if (prefab.isEmpty()) {
		instanceUUID = depth == 0 ? rootUUID : (rootUUID ^ prefabUUID);

		for (auto& c: children) {
			c.doInstantiatePrefabs(rootUUID, resources, depth + 1);
		}
	} else {
		auto newData = resources.get<Prefab>(prefab)->getEntityData();

		for (auto& [compName, compData]: components) {
			newData.setComponent(compName, std::move(compData));
		}

		newData.instanceUUID = rootUUID ^ instanceUUID;
		newData.prefab = prefab;
		newData.name = name;
		*this = std::move(newData);

		for (auto& c: children) {
			c.doInstantiatePrefabs(instanceUUID, resources, depth + 1);
		}
	}
}

EntityData EntityData::instantiatePrefabsAsCopy(const UUIDv4& uuid, const Resources& resources) const
{
	EntityData clone = *this;
	clone.instantiatePrefabs(uuid, resources);
	return clone;
}

bool EntityData::hasPrefabInstances() const
{
	if (!prefab.isEmpty()) {
		return true;
	}

	for (auto& child: children) {
		if (child.hasPrefabInstances()) {
			return true;
		}
	}

	return false;
}

void EntityData::generateChildUUID(const UUIDv4& root)
{
	instanceUUID = UUIDv4::xorUUIDs(prefabUUID, root);

	for (auto& c: children) {
		c.generateChildUUID(root);
	}
}

void EntityData::instantiateData(const EntityData& instance)
{
	for (const auto& c: instance.components) {
		updateComponent(c.first, c.second);
	}
	for (const auto& c: instance.children) {
		updateChild(c);
	}
}

void EntityData::updateComponent(const String& id, const ConfigNode& data)
{
	for (auto& c: components) {
		if (c.first == id) {
			c.second = ConfigNode(data);
			return;
		}
	}
	components.emplace_back(id, ConfigNode(data));
}

void EntityData::updateChild(const EntityData& instanceChildData)
{
	for (auto& c: children) {
		// Is this correct???
		Logger::logWarning("Untested code at EntityData::updateChild");
		if (c.prefabUUID == instanceChildData.prefabUUID) {
			c.instantiateData(instanceChildData);
			return;
		}
	}
	children.emplace_back(instanceChildData);
}

IEntityData::Type EntityData::getType() const
{
	return Type::Data;
}

void EntityData::setSceneRoot(bool root)
{
	sceneRoot = root;
}

bool EntityData::isSceneRoot() const
{
	return sceneRoot;
}

std::optional<size_t> EntityData::getChildIndex(const UUIDv4& uuid) const
{
	for (size_t i = 0; i < children.size(); ++i) {
		if (children[i].getInstanceUUID() == uuid) {
			return i;
		}
	}
	return {};
}

size_t EntityData::getSizeBytes() const
{
	MemoryUsageCounter counter;
	counter.total += sizeof(*this);

	counter << name;
	counter << prefab;
	counter << icon;
	counter << variant;
	counter << enableRules;
	counter << children;
	counter << components;

	return counter.total;
}

void EntityData::generateUUIDs(HashMap<UUIDv4, UUIDv4>& changes, gsl::span<const UUIDv4> uuidsToChange)
{
	if (uuidsToChange.empty() || std_ex::contains(uuidsToChange, instanceUUID)) {
		const auto newValue = UUIDv4::generate();
		changes[instanceUUID] = newValue;
		instanceUUID = newValue;
	}

	if (parentUUID.isValid()) {
		parentUUID = changes.at(parentUUID);
	}

	for (auto& c: children) {
		c.generateUUIDs(changes, uuidsToChange);
	}
}

namespace {
	void replaceUUIDInConfigNode(ConfigNode& value, const HashMap<UUIDv4, UUIDv4>& changes)
	{
		if (value.getType() == ConfigNodeType::String) {
			const auto uuid = UUIDv4::tryParse(value.asString());
			if (uuid) {
				const auto iter = changes.find(*uuid);
				if (iter != changes.end()) {
					value = iter->second.toString();
				}
			}
		} else if (value.getType() == ConfigNodeType::Sequence) {
			for (auto& v: value.asSequence()) {
				replaceUUIDInConfigNode(v, changes);
			}
		} else if (value.getType() == ConfigNodeType::Map) {
			for (auto& [k, v]: value.asMap()) {
				replaceUUIDInConfigNode(v, changes);
			}
		}
	}
}

void EntityData::updateComponentUUIDs(const HashMap<UUIDv4, UUIDv4>& changes)
{
	for (auto& [k, v]: components) {
		replaceUUIDInConfigNode(v, changes);
	}

	for (auto& c: children) {
		c.updateComponentUUIDs(changes);
	}
}

void EntityData::postProcessAddedChild(const HashSet<String>& ignoredComponents, bool removeEmptyComponents)
{
	std_ex::erase_if(components, [&] (const std::pair<String, ConfigNode>& entry)
	{
		return ignoredComponents.contains(entry.first) || (removeEmptyComponents && entry.second.asMap().empty());
	});

	for (auto& c: children) {
		c.postProcessAddedChild(ignoredComponents, removeEmptyComponents);
	}
}

void EntityData::makeComponentChangesIntoDeltas()
{
	for (auto& [k, v]: components) {
		v.ensureType(ConfigNodeType::DeltaMap);
	}

	for (auto& c: children) {
		c.makeComponentChangesIntoDeltas();
	}
}

void EntityData::sanitize(const WorldReflection& worldReflection, int mask)
{
	for (auto& child: children) {
		child.sanitize(worldReflection, mask);
	}

	for (auto& [componentId, compData]: components) {
		worldReflection.getComponentReflector(componentId).sanitize(compData, mask);
	}
}

void EntityData::ensureComponentConfigNodeFormat(const IComponentConfigNodeFormatCallback& callback)
{
	for (auto& [componentId, compData]: components) {
		for (auto& field: compData.asMap()) {
			callback.process(componentId, field.first, field.second);
		}
	}

	for (auto& child: children) {
		child.ensureComponentConfigNodeFormat(callback);
	}
}

bool EntityData::operator==(const EntityData& other) const
{
	return name == other.name &&
		prefab == other.prefab &&
		icon == other.icon &&
		variant == other.variant &&
		enableRules == other.enableRules &&
		flags == other.flags &&
		instanceUUID == other.instanceUUID &&
		prefabUUID == other.prefabUUID &&
		parentUUID == other.parentUUID &&
		children == other.children &&
		components == other.components;
}

bool EntityData::operator!=(const EntityData& other) const
{
	return !(*this == other);
}
