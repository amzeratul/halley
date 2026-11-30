#include "halley/entity/entity_factory.h"

#include "halley/support/assert.h"


#include "halley/entity/ecs_reflection.h"
#include "halley/entity/entity_scene.h"
#include "halley/support/logger.h"
#include "halley/entity/entity_data_instanced.h"
#include "halley/entity/world.h"
#include "halley/bytes/byte_serializer.h"
#include "halley/entity/entity_data_applied_delta.h"
#include "halley/entity/services/enable_rules_service.h"
#include "halley/file_formats/yaml_convert.h"
#include "halley/resources/resources.h"
#include "halley/utils/algorithm.h"

using namespace Halley;

EntityFactory::EntityFactory(World& world, Resources& resources)
	: world(world)
	, resources(resources)
{
}

EntityFactory::~EntityFactory()
{
}

World& EntityFactory::getWorld()
{
	return world;
}

EntityScene EntityFactory::createScene(const std::shared_ptr<const Prefab>& prefab, bool allowReload, WorldPartitionId worldPartition, String variant)
{
	const auto trace = StackDebugTrace("prefabAssetId", prefab->getAssetId());

	EntityScene curScene(allowReload, worldPartition, variant);
	try {
		Vector<EntityRef> entities;
		for (const auto& entityData : prefab->getEntityDatas()) {
			preInstantiate(entityData, worldPartition, entities);
		}
		auto ctx = makeStandaloneContext();
		ctx->setEntities(std::move(entities));

		for (const auto& entityData : prefab->getEntityDatas()) {
			auto entity = createEntity(entityData, EntitySerialization::makeMask(EntitySerialization::Type::Prefab), EntityRef(), &curScene, ctx.get());
			curScene.addPrefabReference(prefab, entity);
			curScene.addRootEntity(entity);
		}
	} catch (const std::exception& e) {
		Logger::logError("Error loading scene " + prefab->getAssetId());
		Logger::logException(e);
		curScene.destroyEntities(world);
		return EntityScene(allowReload, worldPartition, variant);
	}
	return curScene;
}

EntityData EntityFactory::serializeEntity(EntityRef entity, const SerializationOptions& options, bool canStoreParent)
{
	return doSerializeEntity(entity, options, canStoreParent, entity.getPrefabAssetId().value_or(""));
}

EntityData EntityFactory::doSerializeEntity(EntityRef entity, const SerializationOptions& options, bool canStoreParent, const String& lastPrefab)
{
	EntityData result;

	// Properties
	result.setName(entity.getName());
	result.setFlag(EntityData::Flag::NotSelectable, !entity.isSelectable());
	result.setFlag(EntityData::Flag::NotSerializable, !entity.isSerializable());
	result.setFlag(EntityData::Flag::Disabled, !entity.isEnabled());
	result.setInstanceUUID(entity.getInstanceUUID());
	result.setPrefabUUID(entity.getPrefabUUID());
	result.setEnableRules(entity.getEnableRules());
	const auto& prefabId = entity.getPrefabAssetId().value_or(String::emptyString());
	if (prefabId != lastPrefab) {
		result.setPrefab(prefabId);
	}

	// Components
	const auto serializeContext = std::make_shared<EntityFactoryContext>(world, resources, EntitySerialization::makeMask(options.type), false);

	const auto ids = entity.getComponentIds();
	const auto ptrs = entity.getComponentPtrs();
	result.getComponents().reserve(ids.size());
	for (size_t i = 0; i < ids.size(); ++i) {
		const auto& componentId = ids[i];
		const auto& component = ptrs[i];
		const auto& reflector = world.getReflection().getComponentReflector(componentId);
		result.getComponents().emplace_back(reflector.getName(), reflector.serialize(serializeContext->getEntitySerializationContext(), *component));
	}

	// Children
	size_t numSerializableChildren = 0;
	for (const auto& child: entity.getChildren()) {
		if (child.isSerializable()) {
			++numSerializableChildren;
		}
	}
	result.getChildren().reserve(numSerializableChildren);
	for (const auto& child: entity.getChildren()) {
		if (child.isSerializable()) {
			if (options.serializeAsStub && options.serializeAsStub(child)) {
				// Store just a stub
				result.getChildren().emplace_back(child.getInstanceUUID());
			} else {
				result.getChildren().push_back(doSerializeEntity(child, options, options.childrenCanStoreParent, prefabId));
			}
		}
	}

	// Parent
	if (canStoreParent) {
		auto parent = entity.tryGetParent();
		if (parent) {
			result.setParentUUID(parent->getInstanceUUID());
		}
	}
	
	return result;
}

EntityDataDelta EntityFactory::serializeEntityAsDelta(EntityRef entity, const SerializationOptions& options, const EntityDataDelta::Options& deltaOptions, bool canStoreParent, IEntityFactorySerializationDebugListener* debugListener)
{
	auto entityData = serializeEntity(entity, options, canStoreParent);
	if (entity.getPrefab()) {
		entityData.setPrefab(entity.getPrefab()->getAssetId());
	}
	return entityDataToPrefabDelta(std::move(entityData), entity.getPrefab(), deltaOptions, debugListener);
}

EntityDataDelta EntityFactory::serializeEntityDataAsDelta(const EntityData& entityData, const std::shared_ptr<const Prefab>& prefab, const EntityDataDelta::Options& deltaOptions, IEntityFactorySerializationDebugListener* debugListener) const
{
	return entityDataToPrefabDelta(entityData, prefab, deltaOptions, debugListener);
}

EntityDataDelta EntityFactory::serializeEntityDataAsDelta(EntityData&& entityData, const std::shared_ptr<const Prefab>& prefab, const EntityDataDelta::Options& deltaOptions, IEntityFactorySerializationDebugListener* debugListener) const
{
	return entityDataToPrefabDelta(std::move(entityData), prefab, deltaOptions, debugListener);
}

template <typename T>
EntityDataDelta EntityFactory::entityDataToPrefabDelta(T&& entityData, const std::shared_ptr<const Prefab>& prefab, const EntityDataDelta::Options& deltaOptions, IEntityFactorySerializationDebugListener* debugListener) const
{
	if (prefab) {
		HalleyAssertDev(entityData.getPrefab() == prefab->getAssetId()); // Caller needs to preset this
		const auto prefabUUID = entityData.getPrefabUUID();
		
		if (const auto* prefabData = prefab->getEntityData().tryGetPrefabUUID(prefabUUID)) {
			const auto instanceUUID = entityData.getInstanceUUID();

			if (prefabData->hasPrefabInstances() || debugListener) {
				// This path requires instancing because of nested prefabs
				const auto instancedData = prefabData->instantiatePrefabsAsCopy(instanceUUID, resources);
				auto delta = debugListener
					? EntityDataDelta(instancedData, std::as_const(entityData), deltaOptions)
					: EntityDataDelta(instancedData, forwardLike<T>(entityData), deltaOptions);
				delta.setInstanceUUID(instanceUUID);
				delta.setPrefabUUID(prefabUUID);

				if (debugListener) {
					debugListener->onSerializing(entityData, *prefabData, instancedData, delta);
				}

				return delta;
			} else {
				/*
				// Validate prepare
				const auto instancedData = prefabData->instantiatePrefabsAsCopy(entityData.getInstanceUUID(), resources);
				auto delta2 = EntityDataDelta(instancedData, entityData, deltaOptions);
				*/

				// No copy path
				auto delta = EntityDataDelta(*prefabData, forwardLike<T>(entityData), instanceUUID, EntityDataDelta::Mode::Instancing, deltaOptions);
				delta.setInstanceUUID(instanceUUID);
				delta.setPrefabUUID(prefabUUID);

				/*
				// Validate
				delta2.setInstanceUUID(entityData.getInstanceUUID());
				delta2.setPrefabUUID(entityData.getPrefabUUID());
				if (delta != delta2) {
					Logger::logError("Algorithm mismatch in entityDataToPrefabDelta with " + prefab->getAssetId());
					Logger::logError("Old:\n\n" + delta2.toYAML() + "\n");
					Logger::logError("New:\n\n" + delta.toYAML() + "\n");
				}
				*/

				return delta;
			}
		}
	}
	//Logger::logInfo("Entity " + entityData.getName() + " has no prefab or prefab data associated with it.");
	return EntityDataDelta(forwardLike<T>(entityData), deltaOptions);
}

uint64_t EntityFactory::hashEntity(EntityRef entity, const SerializationOptions& options, const EntityDataDelta::Options& deltaOptions)
{
	const auto serializeContext = EntityFactoryContext(world, resources, EntitySerialization::makeMask(options.type), false);
	Hash::Hasher hasher;
	doHashEntity(hasher, entity, options, serializeContext, deltaOptions);
	return hasher.digest();
}

void EntityFactory::doHashEntity(Hash::Hasher& hasher, EntityRef entity, const SerializationOptions& options, const EntityFactoryContext& serializeContext, const EntityDataDelta::Options& deltaOptions)
{
	// Properties
	hasher.feed(entity.getName());
	hasher.feed(entity.isSelectable());
	hasher.feed(entity.isSerializable());
	hasher.feed(entity.isEnabled());
	//hasher.feedBytes(entity.getInstanceUUID().getBytes());
	//hasher.feedBytes(entity.getPrefabUUID().getBytes());
	hasher.feed(entity.getPrefabAssetIdOrEmpty());

	// Components
	const auto ids = entity.getComponentIds();
	const auto ptrs = entity.getComponentPtrs();
	const auto& worldReflection = world.getReflection();
	for (size_t i = 0; i < ids.size(); ++i) {
		const auto& componentId = ids[i];
		if (deltaOptions.ignoreComponentIds.test(componentId)) [[unlikely]] {
			continue;
		}

		const auto& component = ptrs[i];
		const auto& reflector = worldReflection.getComponentReflector(componentId);

		hasher.feed(std::string_view(reflector.getName()));
		reflector.hash(hasher, serializeContext.getEntitySerializationContext(), *component);
	}

	// Children
	for (const EntityRef& child: entity.getChildren()) {
		if (child.isSerializable()) {
			if (options.serializeAsStub && options.serializeAsStub(child)) {
				// Store just a stub
				hasher.feedBytes(child.getInstanceUUID().getBytes());
			} else {
				doHashEntity(hasher, child, options, serializeContext, deltaOptions);
			}
		}
	}
	
	// Parent
	if (const auto parent = entity.tryGetParent()) {
		hasher.feedBytes(parent->getInstanceUUID().getBytes());
	}
}

std::shared_ptr<const Prefab> EntityFactory::getPrefab(const String& id) const
{
	if (!id.isEmpty()) {
		if (resources.exists<Prefab>(id)) {
			return resources.get<Prefab>(id);
		} else {
			Logger::logError("Prefab not found: \"" + id + "\".");
		}
	}

	return std::shared_ptr<const Prefab>();
}

std::shared_ptr<const Prefab> EntityFactory::getPrefab(std::optional<EntityRef> entity, const IEntityData& data) const
{
	if (data.getType() == IEntityData::Type::Delta) {
		HalleyAssertDev(entity);
		const auto& prefabId = dynamic_cast<const EntityDataDelta&>(data).getPrefab();
		if (prefabId) {
			return getPrefab(prefabId.value());
		} else {
			return entity->getPrefab();
		}
	} else {
		return getPrefab(dynamic_cast<const IEntityConcreteData&>(data).getPrefab());
	}
}

EntityFactoryContext::EntityFactoryContext(World& world, Resources& resources, int entitySerializationMask, 
	bool update, std::shared_ptr<const Prefab> _prefab, const IEntityData* origEntityData, EntityScene* scene,
	EntityFactoryContext* parent, IDataInterpolatorSetRetriever* interpolators, String fallbackVariant,
	bool preloadAssets)
	: world(&world)
	, scene(scene)
	, parent(parent)
	, update(update)
	, preloadAssets(preloadAssets)
	, fallbackVariant(std::move(fallbackVariant))
{
	prefab = std::move(_prefab);
	entitySerializationContext.resources = &resources;
	entitySerializationContext.entityContext = this;
	entitySerializationContext.entitySerializationTypeMask = entitySerializationMask;
	entitySerializationContext.interpolators = interpolators ? interpolators : (parent ? parent->entitySerializationContext.interpolators : nullptr);
	worldPartition = scene ? scene->getWorldPartition() : 0;
	enableRulesService = world.tryGetService<EnableRulesService>();

	if (origEntityData) {
		setEntityData(*origEntityData);
	}
}

EntityId EntityFactoryContext::getEntityIdFromUUID(const UUIDv4& uuid) const
{
	if (!uuid.isValid()) {
		return EntityId();
	}
	const auto result = getEntity(uuid, true, true);
	if (result.isValid()) {
		return result.getEntityId();
	}
	Logger::logWarning("Couldn't find entity with UUID " + uuid.toString() + " while instantiating entity. Context: " + entitySerializationContext.debugCurrentContext, true);
	return EntityId();
}

UUIDv4 EntityFactoryContext::getUUIDFromEntityId(EntityId id) const
{
	if (auto e = world->tryGetEntity(id); e.isValid()) {
		return e.getInstanceUUID();
	} else {
		return {};
	}
}

World* EntityFactoryContext::getEntityFactoryContextWorld() const
{
	return world;
}

void EntityFactoryContext::addEntity(EntityRef entity)
{
	if (entity.getWorldPartition() != getWorldPartition()) {
		Logger::logError("Loading entity \"" + entity.getName() + "\" with the wrong world partition! Entity at " + toString(int(entity.getWorldPartition())) + ", scene at " + toString(int(getWorldPartition())));
	}
	entities.push_back(entity);
}

void EntityFactoryContext::setEntities(Vector<EntityRef> entities)
{
	this->entities = std::move(entities);
}

EntityRef EntityFactoryContext::getEntity(const UUIDv4& uuid, bool allowPrefabUUID, bool allowWorldLookup) const
{
	if (!uuid.isValid()) {
		return EntityRef();
	}

	if (allowPrefabUUID) {
		const auto combined = UUIDv4::xorUUIDs(uuid, getRootUUID());
		for (const auto& e: entities) {
 			if (e.getInstanceUUID() == uuid || e.getPrefabUUID() == uuid || e.getInstanceUUID() == combined) {
				return e;
			}
		}
	} else {
		for (const auto& e: entities) {
 			if (e.getInstanceUUID() == uuid) {
				return e;
			}
		}
	}

	if (parent) {
		return parent->getEntity(uuid, allowPrefabUUID, allowWorldLookup);
	} else {
		return allowWorldLookup ? world->findEntity(uuid).value_or(EntityRef()) : EntityRef();
	}
}

bool EntityFactoryContext::needsNewContextFor(const IEntityConcreteData& data) const
{
	const bool entityDataIsPrefabInstance = !data.getPrefab().isEmpty();
	const bool abandonPrefab = prefab && !data.getPrefabUUID().isValid();
	return entityDataIsPrefabInstance || abandonPrefab;
}

bool EntityFactoryContext::isUpdateContext() const
{
	return update;
}

const IEntityData& EntityFactoryContext::getRootEntityData() const
{
	return *entityData;
}

EntityScene* EntityFactoryContext::getScene() const
{
	return scene;
}

WorldPartitionId EntityFactoryContext::getWorldPartition() const
{
	return worldPartition;
}

void EntityFactoryContext::setWorldPartition(WorldPartitionId partition)
{
	worldPartition = partition;
}

const String& EntityFactoryContext::getVariant() const
{
	if (scene) {
		return scene->getVariant();
	} else {
		return fallbackVariant;
	}
}

const String& EntityFactoryContext::getFallbackVariant() const
{
	return fallbackVariant;
}

bool EntityFactoryContext::canInstantiateVariant(const String& value) const
{
	return value.isEmpty() || value == getVariant();
}

bool EntityFactoryContext::canInstantiateEnableRules(const String& enableRules) const
{
	return !enableRules.isEmpty() && enableRulesService ? enableRulesService->evaluateEnableRules(enableRules) : true;
}

EntityId EntityFactoryContext::getCurrentEntityId() const
{
	return curEntity;
}

UUIDv4 EntityFactoryContext::getRootUUID() const
{
	UUIDv4 rootUUID;
	if (entityData && entityData->getType() == IEntityData::Type::Data) {
		if (const auto* rootEntity = dynamic_cast<const IEntityConcreteData*>(entityData)) {
			rootUUID = rootEntity->getInstanceUUID();
		}
	}
	return rootUUID;
}

bool EntityFactoryContext::isHeadless() const
{
	return world->isHeadless();
}

bool EntityFactoryContext::canPreloadAssets() const
{
	return preloadAssets;
}

void EntityFactoryContext::addToDelete(EntityRef entityRef)
{
	toDelete.push_back(entityRef);
}

void EntityFactoryContext::removeDelete(UUIDv4 uuid)
{
	std_ex::erase_if(toDelete, [&](EntityRef entityRef) { return entityRef.getInstanceUUID() == uuid; });
}

const Vector<EntityRef>& EntityFactoryContext::getToDeleteEntities() const
{
	return toDelete;
}

void EntityFactoryContext::setCurrentEntity(EntityId entity)
{
	curEntity = entity;
}

void EntityFactoryContext::setEntityData(const IEntityData& iData)
{
	if (prefab) {
		if (iData.getType() == IEntityData::Type::Delta) {
			const auto& newPrefab = dynamic_cast<const EntityDataDelta&>(iData).getPrefab();
			if (newPrefab && newPrefab != prefab->getAssetId()) {
				Logger::logWarning("Changing prefab in EntityFactoryContext::setEntityData, this will probably not work correctly");
			}
			entityData = &iData;
		} else {
			const auto& data = dynamic_cast<const IEntityConcreteData&>(iData);
			const auto& prefabRoot = prefab->getEntityData();
			const auto* prefabNode = data.getPrefabUUID().isValid() ? prefabRoot.tryGetPrefabUUID(data.getPrefabUUID()) : nullptr;
			instancedEntityData = EntityDataInstanced(prefabNode ? *prefabNode : prefabRoot, data, 
				entitySerializationContext.matchType(EntitySerialization::makeMask(EntitySerialization::Type::Network)));
			entityData = &instancedEntityData;
		}
	} else {
		entityData = &iData;
	}
}

void EntityFactoryContext::notifyEntity(const EntityRef& entity) const
{
	if (scene && prefab) {
		scene->addPrefabReference(prefab, entity);
	}
}

EntityRef EntityFactory::createEntity(const String& prefabName, EntityRef parent, EntityScene* scene)
{
	const auto trace = StackDebugTrace("prefabName", prefabName);

	EntityData data(UUIDv4::generate());
	data.setPrefab(prefabName);
	const int mask = makeMask(EntitySerialization::Type::Prefab);
	return createEntity(data, mask, parent, scene);
}

EntityRef EntityFactory::createEntity(const IEntityConcreteData& data, int mask, EntityRef parent, EntityScene* scene, EntityFactoryContext* parentContext, String fallbackVariant)
{
	const auto context = makeContext(data, {}, scene, false, mask, parentContext, nullptr, std::move(fallbackVariant));
	const auto entity = tryGetEntity(data.getInstanceUUID(), *context, false);
	updateEntityNode(context->getRootEntityData(), entity, parent, context);
	return entity;
}

void EntityFactory::updateEntity(EntityRef& entity, const IEntityData& data, int serializationMask, EntityScene* scene, IDataInterpolatorSetRetriever* interpolators, String fallbackVariant)
{
	const auto trace = StackDebugTrace("entityName", entity.getName());
	HalleyAssertDev(entity.isValid());
	const auto context = makeContext(data, entity, scene, true, serializationMask, nullptr, interpolators, std::move(fallbackVariant));
	updateEntityNode(context->getRootEntityData(), entity, {}, context);
	for (auto& c : context->getToDeleteEntities()) {
		destroyEntity(c);
	}
}

std::shared_ptr<EntityFactoryContext> EntityFactory::makeContext(const IEntityData& data, std::optional<EntityRef> existing, EntityScene* scene, bool updateContext, int serializationMask, EntityFactoryContext* parent, IDataInterpolatorSetRetriever* interpolators, String fallbackVariant)
{
	auto context = std::make_shared<EntityFactoryContext>(world, resources, serializationMask, updateContext,
		getPrefab(existing, data), &data, scene, parent, interpolators, fallbackVariant, preloadAssets);

	if (existing) {
		context->notifyEntity(existing.value());
		if (updateContext) {
			context->setWorldPartition(existing->getWorldPartition());
			collectExistingEntities(existing.value(), *context);
		}
	}
	
	preInstantiateEntities(context->getRootEntityData(), *context, 0);

	return context;
}

std::shared_ptr<EntityFactoryContext> EntityFactory::makeStandaloneContext()
{
	const auto mask = makeMask(EntitySerialization::Type::Prefab, EntitySerialization::Type::SaveData);
	return std::make_shared<EntityFactoryContext>(world, resources, mask, true);
}

void EntityFactory::setNetworkFactory(bool network, const std::bitset<maxComponents>& ignoredComponentIds)
{
	networkFactory = network;
	if (ignoredComponentIds.any()) {
		this->ignoredComponentIds = std::make_unique<std::bitset<maxComponents>>(ignoredComponentIds);
	} else {
		this->ignoredComponentIds = {};
	}
}

void EntityFactory::setCanPreloadAssets(bool preload)
{
	preloadAssets = preload;
}

void EntityFactory::updateEntityNode(const IEntityData& iData, EntityRef entity, std::optional<EntityRef> parent, const std::shared_ptr<EntityFactoryContext>& context)
{
	HalleyAssertDev(entity.isValid());
	if (parent) {
		entity.setParent(parent.value());
	}

	context->setCurrentEntity(entity.getEntityId());

	if (iData.getType() == IEntityData::Type::Delta) {
		const auto& delta = dynamic_cast<const EntityDataDelta&>(iData);
		if (delta.getName()) {
			entity.setName(delta.getName().value());
		}

		bool enabled = entity.isEnabled();

		if (delta.getFlags()) {
			const auto flags = delta.getFlags().value();
			entity.setSelectable((flags & static_cast<uint8_t>(EntityData::Flag::NotSelectable)) == 0);
			entity.setSerializable((flags & static_cast<uint8_t>(EntityData::Flag::NotSerializable)) == 0);
			enabled = (flags & static_cast<uint8_t>(EntityData::Flag::Disabled)) == 0;
		}

		if (delta.getVariant()) {
			enabled = enabled && context->canInstantiateVariant(delta.getVariant().value());
		}

		if (delta.getEnableRules()) {
			enabled = enabled && context->canInstantiateEnableRules(delta.getEnableRules().value());
			entity.setEnableRules(*delta.getEnableRules());
		}

		entity.setEnabled(enabled);
		
		if (delta.getPrefab() || delta.getPrefabUUID()) {
			const auto prefabUUID = delta.getPrefabUUID().value_or(entity.getPrefabUUID());
			auto prefab = entity.getPrefab();
			if (!prefab || delta.getPrefab()) {
				prefab = context->getPrefab();
			}
			entity.setPrefab(prefabUUID.isValid() ? std::move(prefab) : std::shared_ptr<const Prefab>(), prefabUUID);
		}

		updateEntityComponentsDelta(entity, delta, *context);
		updateEntityChildrenDelta(entity, delta, context);
	} else {
		const auto& data = dynamic_cast<const IEntityConcreteData&>(iData);
		entity.setName(data.getName());
		entity.setSelectable(!data.getFlag(EntityData::Flag::NotSelectable));
		entity.setSerializable(!data.getFlag(EntityData::Flag::NotSerializable));
		entity.setEnabled(!data.getFlag(EntityData::Flag::Disabled) && context->canInstantiateVariant(data.getVariant()) && context->canInstantiateEnableRules(data.getEnableRules()));
		entity.setEnableRules(data.getEnableRules());
		if (data.getPrefabUUID().isValid()) {
			entity.setPrefab(context->getPrefab(), data.getPrefabUUID());
		}
		updateEntityComponents(entity, data, *context);
		updateEntityChildren(entity, data, context);
	}

	// Don't keep a lingering reference
	context->setCurrentEntity(EntityId());
}

void EntityFactory::updateEntityComponents(EntityRef entity, const IEntityConcreteData& data, const EntityFactoryContext& context)
{
	const auto& reflection = world.getReflection();
	const size_t nComponents = data.getNumComponents();
	entity.reserveComponents(nComponents);

#ifdef DEV_BUILD
	context.getEntitySerializationContext().debugCurrentContext = entity.getName() + " [" + entity.getPrefabAssetId() + "]";
#endif
	context.getEntitySerializationContext().entityHasEnableRules = !data.getEnableRules().isEmpty();

	if (entity.getNumComponents() == 0) {
		// Simple population
		for (size_t i = 0; i < nComponents; ++i) {
			ConfigNode buffer;
			const auto& [componentName, componentData] = data.getComponentApplied(i, buffer);
			if (componentData) {
				const auto result = reflection.createComponent(context, componentName, entity, *componentData);
				if (!result.created) {
					Logger::logError("Failed to create component \"" + String(componentName) + "\" on empty entity " + entity.getName() + ". Data was: \n" + YAMLConvert::generateYAML(*componentData));
				}
			}
		}
	} else {
		// Store the existing ids
		Vector<int> existingComps;
		Vector<std::string_view> keepComps;
		for (const auto& id: entity.getComponentIds()) {
			if (ignoredComponentIds && ignoredComponentIds->test(id)) {
				// Don't reset/remove ignored components (needed to avoid network from wiping them)
				keepComps += reflection.getComponentReflector(id).getName();
			} else {
				existingComps.push_back(id);
			}
		}

		// Populate
		for (size_t i = 0; i < nComponents; ++i) {
			ConfigNode buffer;
			const auto& [componentName, componentData] = data.getComponentApplied(i, buffer);
			if (componentData && !keepComps.contains(componentName)) {
				const auto result = reflection.createComponent(context, componentName, entity, *componentData);
				if (!result.created) {
					if (auto iter = std::find(existingComps.begin(), existingComps.end(), result.componentId); iter != existingComps.end()) {
						existingComps.erase(iter);
					}
					if (result.componentId == -1) {
						Logger::logError("Failed to create component \"" + String(componentName) + "\" on entity " + entity.getName() + ", and couldn't find it on entity either. Data was:\n" + YAMLConvert::generateYAML(*componentData));
					}
				}
			}
		}

		// Remove old
		for (auto& id: existingComps) {
			entity.removeComponentById(id);
		}
	}
}

void EntityFactory::updateEntityComponentsDelta(EntityRef entity, const EntityDataDelta& delta, const EntityFactoryContext& context)
{
	const auto& reflection = world.getReflection();
	const bool isNetwork = context.getEntitySerializationContext().matchType(EntitySerialization::makeMask(EntitySerialization::Type::Network));

	for (const auto& [componentName, componentData]: delta.getComponentsChanged()) {
		auto overriden = isNetwork ? std::nullopt : getComponentsWithPrefabDefaults(entity, context, componentData, componentName);
		reflection.createComponent(context, componentName, entity, overriden ? *overriden : componentData);
	}

	for (const auto& componentName: delta.getComponentsRemoved()) {
		reflection.createComponent(context, componentName, entity, ConfigNode(ConfigNode::DelType()));
	}
}

std::optional<ConfigNode> EntityFactory::getComponentsWithPrefabDefaults(EntityRef entity, const EntityFactoryContext& context, const ConfigNode& componentData, const String& componentName)
{
	std::optional<ConfigNode> result;

	if (componentData.getType() == ConfigNodeType::Map || componentData.getType() == ConfigNodeType::DeltaMap) {
		for (const auto& entry: componentData.asMap()) {
			if (entry.second.getType() == ConfigNodeType::Del) {
				if (const auto & prefab = context.getPrefab(); prefab) {
					if (const auto * prefabData = prefab->getEntityData().tryGetPrefabUUID(entity.getPrefabUUID()); prefabData) {
						const auto& fieldName = entry.first;

						if (auto& data = prefabData->getFieldData(componentName, fieldName); data.getType() != ConfigNodeType::Undefined) {
							if (!result) {
								result = componentData;
							}
							(*result)[fieldName] = data;
						}
					}
				}
			}
		}
	}

	return result;
}

void EntityFactory::updateEntityChildren(EntityRef entity, const IEntityConcreteData& data, const std::shared_ptr<EntityFactoryContext>& context)
{
	if (!entity.getRawChildren().empty()) {
		// Delete old children that are no longer present
		Vector<EntityRef> toDelete;
		for (auto c: entity.getChildren()) {
			if (!data.hasChildWithUUID(c.getInstanceUUID())) {
				toDelete.push_back(c);
			}
		}
		for (auto& c: toDelete) {
			destroyEntity(c);
		}
	}
	
	// Update children
	const auto nChildren = data.getNumChildren();
	for (size_t i = 0; i < nChildren; ++i) {
		EntityDataAppliedDelta buffer;
		if (const auto* child = data.getChild(i, buffer)) {
			if (context->needsNewContextFor(*child)) {
				const auto newContext = makeContext(*child, entity, context->getScene(), context->isUpdateContext(), context->getEntitySerializationContext().entitySerializationTypeMask, context.get(), nullptr, context->getFallbackVariant());
				auto childEntity = tryGetEntity(child->getInstanceUUID(), *newContext, false);
				if (childEntity.isValid()) {
					updateEntityNode(newContext->getRootEntityData(), childEntity, entity, newContext);
				} else {
					Logger::logError("Could not find child with UUID " + child->getInstanceUUID().toString() + " when updating prefab " + newContext->getPrefabAssetId());
				}
			} else {
				auto childEntity = tryGetEntity(child->getInstanceUUID(), *context, false);
				if (childEntity.isValid()) {
					updateEntityNode(*child, childEntity, entity, context);
				} else {
					Logger::logError("Could not find child with UUID " + child->getInstanceUUID().toString() + " when updating prefab " + context->getPrefabAssetId());
				}
			}
		}
	}

	// Ensure children order
	Vector<UUIDv4> childInstanceUUIDs;
	childInstanceUUIDs.reserve(nChildren);
	for (size_t i = 0; i < nChildren; ++i) {
		EntityDataAppliedDelta buffer;
		if (const auto* child = data.getChild(i, buffer)) {
			childInstanceUUIDs.push_back(child->getInstanceUUID());
		}
	}
	entity.sortChildrenByInstanceUUIDs(childInstanceUUIDs);
}

void EntityFactory::updateEntityChildrenDelta(EntityRef entity, const EntityDataDelta& delta, const std::shared_ptr<EntityFactoryContext>& context)
{
	for (auto child: entity.getChildren()) {
		if (std_ex::contains(delta.getChildrenRemoved(), child.getInstanceUUID())) {
			context->addToDelete(child);
		} else {
			const auto iter = std::find_if(delta.getChildrenChanged().begin(), delta.getChildrenChanged().end(), [&] (const auto& e) { return e.first == child.getInstanceUUID() || e.first == child.getPrefabUUID(); });
			if (iter != delta.getChildrenChanged().end()) {
				const auto& childPrefab = child.getPrefab();
				const auto& ctxPrefab = context->getPrefab();
				const bool nestedInstance = childPrefab && (!ctxPrefab || childPrefab->getAssetId() != ctxPrefab->getAssetId());
				if (nestedInstance) {
					const auto newContext = makeContext(iter->second, child, context->getScene(), context->isUpdateContext(), context->getEntitySerializationContext().entitySerializationTypeMask, context.get(), nullptr, context->getFallbackVariant());
					updateEntityNode(newContext->getRootEntityData(), child, entity, newContext);
				} else {
					updateEntityNode(iter->second, child, entity, context);
				}
			}
		}
	}
	for (const auto& childData: delta.getChildrenAdded()) {
		HalleyAssertDev(childData.getInstanceUUID() != entity.getInstanceUUID());

		context->removeDelete(childData.getInstanceUUID());

		if (context->needsNewContextFor(childData)) {
			const auto newContext = makeContext(childData, entity, context->getScene(), context->isUpdateContext(), context->getEntitySerializationContext().entitySerializationTypeMask, context.get(), nullptr, context->getFallbackVariant());
			auto child = tryGetEntity(childData.getInstanceUUID(), *newContext, false);
			if (child.isValid()) {
				updateEntityNode(newContext->getRootEntityData(), child, entity, newContext);
			} else {
				Logger::logError("Unable to find UUID " + childData.getInstanceUUID().toString() + " (" + childData.getParentUUID() + ") while updating entity children delta for entity " + entity.getName() + " (" + entity.getPrefabAssetId() + ")");
			}
		} else {
			updateEntityNode(childData, tryGetEntity(childData.getInstanceUUID(), *context, false), entity, context);
		}
	}
}

void EntityFactory::preInstantiate(const IEntityConcreteData& data, WorldPartitionId worldPartition, Vector<EntityRef>& entities)
{
	auto entity = world.createEntity(data.getInstanceUUID(), data.getName(), std::optional<EntityRef>(), worldPartition);
	entities.push_back(entity);

	const auto nChildren = data.getNumChildren();
	for (size_t i = 0; i < nChildren; ++i) {
		EntityDataAppliedDelta buffer;
		if (const auto* child = data.getChild(i, buffer)) {
			preInstantiate(*child, worldPartition, entities);
		}
	}
}

void EntityFactory::preInstantiateEntities(const IEntityData& iData, EntityFactoryContext& context, int depth)
{
	if (iData.getType() == IEntityData::Type::Delta) {
		const auto& delta = dynamic_cast<const EntityDataDelta&>(iData);
		
		for (const auto& child: delta.getChildrenAdded()) {
			preInstantiateEntities(child, context, depth + 1);
		}
		for (const auto& child: delta.getChildrenChanged()) {
			preInstantiateEntities(child.second, context, depth + 1);
		}
	} else {
		const auto& data = dynamic_cast<const IEntityConcreteData&>(iData);

		const bool isNetworkUpdate = context.getEntitySerializationContext().matchType(makeMask(EntitySerialization::Type::Network));
		const bool allowWorldLookup = context.isUpdateContext() && (depth == 0 || isNetworkUpdate);

		const auto entity = instantiateEntity(data, context, allowWorldLookup);
		if (depth == 0) {
			context.notifyEntity(entity);
		}

		const auto nChildren = data.getNumChildren();
		for (size_t i = 0; i < nChildren; ++i) {
			EntityDataAppliedDelta buffer;
			if (const auto* child = data.getChild(i, buffer)) {
				preInstantiateEntities(*child, context, depth + 1);
			}
		}
	}
}

EntityRef EntityFactory::instantiateEntity(const IEntityConcreteData& data, EntityFactoryContext& context, bool allowWorldLookup)
{
	const auto existing = tryGetEntity(data.getInstanceUUID(), context, allowWorldLookup);
	if (existing.isValid()) {
		return existing;
	}

	auto entity = world.createEntity(data.getInstanceUUID(), data.getName(), std::optional<EntityRef>(), context.getWorldPartition());
	if (networkFactory) {
		entity.setFromNetwork(true);
	}
	if (data.getPrefabUUID().isValid()) {
		entity.setPrefab(context.getPrefab(), data.getPrefabUUID());
	}
	context.addEntity(entity);

	return entity;
}

void EntityFactory::collectExistingEntities(EntityRef entity, EntityFactoryContext& context)
{
	// TODO: this does not collect entities on the same prefab, but above the current entity
	// That case can happen if it's updating an entity whose entity reference is not the root
	// It can be relevant if there are UUIDs pointing upwards, in that situation
	
	context.addEntity(entity);
	entity.setReloaded();
	
	for (const auto c: entity.getChildren()) {
		collectExistingEntities(c, context);
	}
}

EntityRef EntityFactory::tryGetEntity(const UUIDv4& instanceUUID, EntityFactoryContext& context, bool allowWorldLookup)
{
	HalleyAssertDev(instanceUUID.isValid());
	const auto result = context.getEntity(instanceUUID, false, allowWorldLookup);
	if (result.isValid()) {
		return result;
	}

	return EntityRef();
}

EntityRef EntityFactory::getEntity(const UUIDv4& instanceUUID, EntityFactoryContext& context, bool allowWorldLookup)
{
	auto result = tryGetEntity(instanceUUID, context, allowWorldLookup);
	if (!result.isValid()) {
		throw Exception("Unable to find entity with UUID \"" + instanceUUID.toString() + "\"", HalleyExceptions::Entity);
	}
	return result;
}

void EntityFactory::destroyEntity(EntityRef entity)
{
	if (networkFactory) {
		entity.setFromNetwork(false);
	}
	world.destroyEntity(entity);
}

EntityRef EntityFactory::tryGetMatchingEntity(const EntityDataDelta& delta, const std::optional<UUIDv4>& uuid)
{
	if (!uuid) {
		return {};
	}

	EntityRef entity = getWorld().findEntity(*uuid).value_or(EntityRef());

	if (entity.isValid() && entity.getPrefabAssetId() == delta.getPrefab()) {
		return entity;
	} else {
		return {};
	}
}

namespace {
		
	std::tuple<std::optional<EntityDataAppliedDelta>, std::shared_ptr<const Prefab>, UUIDv4> prefabDeltaToEntityDataV2(const EntityDataDelta& delta, UUIDv4 entityUUID, Resources& resources, const EntityFactory::DebugInfo debugInfo)
	{
		if (delta.getPrefab()) {
			auto prefab = resources.get<Prefab>(delta.getPrefab().value());
			const auto& prefabDataRoot = prefab->getEntityData();
			const auto prefabUUID = delta.getPrefabUUID().value_or(prefabDataRoot.getPrefabUUID());
			const auto* prefabData = prefabDataRoot.tryGetPrefabUUID(prefabUUID);
			if (!prefabData) {
				Logger::logWarning("Error loading: \"" + debugInfo.label + "\" - Entity with UUID " + prefabUUID.toString()
					+ " not found in prefab \"" + delta.getPrefab().value() + "\" while loading entity delta with context "
					+ toString(debugInfo.type));
				return {};
			}

			return { EntityDataAppliedDelta(*prefabData, &delta, entityUUID, true), std::move(prefab), prefabUUID };
		} else {
			const static EntityData baseData;
			return { EntityDataAppliedDelta(baseData, &delta, entityUUID, true), {}, {} };
		}
	}

}

std::pair<EntityRef, std::optional<UUIDv4>> EntityFactory::loadEntityDelta(const EntityDataDelta& delta, const std::optional<UUIDv4>& uuidSrc, int mask, const DebugInfo& debugInfo)
{
	std::optional<UUIDv4> parentUUID;
	
	const UUIDv4& uuid = uuidSrc ? *uuidSrc : (delta.getInstanceUUID() ? *delta.getInstanceUUID() : UUIDv4::generate());
	EntityRef entity = uuidSrc ? getWorld().findEntity(uuid).value_or(EntityRef()) : EntityRef();

	if (entity.isValid() && entity.getPrefabAssetId() == delta.getPrefab()) {
		// Apply delta to existing entity
		HalleyAssertDebug(tryGetMatchingEntity(delta, uuidSrc) == entity); // NB: this is ONLY TRUE IN THIS BRANCH
		updateEntity(entity, delta, mask);
	} else {
		// Generate full EntityData from prefab first
		auto [entityData, prefab, prefabUUID] = prefabDeltaToEntityDataV2(delta, uuid, resources, debugInfo);
		//auto [entityData, prefab, prefabUUID] = prefabDeltaToEntityData(delta, uuid, resources, debugInfo);

		if (entityData) {
			if (entity.isValid()) {
				// Update existing entity
				updateEntity(entity, *entityData, mask);
			}  else {
				// Create new entity
				entity = createEntity(*entityData, mask);

				// Pending parenting
				if (entityData->getParentUUID().isValid()) {
					parentUUID = entityData->getParentUUID();
				}
			}

			if (prefab) {
				entity.setPrefab(prefab, prefabUUID);
			}
		} else if (entity.isValid()) {
			getWorld().destroyEntity(entity);
			entity = {};
		}
	}

	return std::make_pair(entity, parentUUID);
}

std::tuple<std::optional<EntityData>, std::shared_ptr<const Prefab>, UUIDv4> EntityFactory::prefabDeltaToEntityData(const EntityDataDelta& delta, UUIDv4 entityUUID, const DebugInfo& debugInfo) const
{
	return prefabDeltaToEntityData(delta, entityUUID, resources, debugInfo);
}

std::tuple<std::optional<EntityData>, std::shared_ptr<const Prefab>, UUIDv4> EntityFactory::prefabDeltaToEntityData(const EntityDataDelta& delta, UUIDv4 entityUUID, Resources& resources, const DebugInfo& debugInfo)
{
	if (delta.getPrefab()) {
		auto prefab = resources.get<Prefab>(delta.getPrefab().value());
		const auto& prefabDataRoot = prefab->getEntityData();
		const auto prefabUUID = delta.getPrefabUUID().value_or(prefabDataRoot.getPrefabUUID());
		const auto* prefabData = prefabDataRoot.tryGetPrefabUUID(prefabUUID);
		if (!prefabData) {
			Logger::logWarning("Error loading: \"" + debugInfo.label + "\" - Entity with UUID " + prefabUUID.toString()
				+ " not found in prefab \"" + delta.getPrefab().value() + "\" while loading entity delta with context "
				+ toString(debugInfo.type));
			return {};
		}

		auto entityData = *prefabData;
		entityData.instantiate(entityUUID);
		entityData.applyDelta(delta);
		entityData.setPrefab("");

		return { std::move(entityData), std::move(prefab), prefabUUID };
	} else {
		return { EntityData(delta), {}, {} };
	}
}
