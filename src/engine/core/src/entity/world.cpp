#include <iostream>
#include <chrono>
#include <halley/support/exception.h>
#include <halley/utils/utils.h>
#include "halley/entity/world.h"

#include "components/invisible_partition_tag_component.h"
#include "halley/support/assert.h"

#include "halley/entity/system.h"
#include "halley/entity/family.h"
#include "halley/bytes/byte_serializer.h"
#include "halley/text/string_converter.h"
#include "halley/support/debug.h"
#include "halley/file_formats/config_file.h"
#include "halley/maths/uuid.h"
#include "halley/api/halley_api.h"
#include "halley/entity/world_reflection.h"
#include "halley/entity/components/transform_2d_component.h"
#include "halley/graphics/render_context.h"
#include "halley/support/logger.h"
#include "halley/support/profiler.h"
#include "halley/utils/algorithm.h"

using namespace Halley;

World::World(const HalleyAPI& api, Resources& resources, std::shared_ptr<WorldReflection> reflection)
	: entityMap(std::make_shared<MappedPool<Entity*>>(api.core->isDevMode() ? 128 : 64))
	, maskStorage(FamilyMask::MaskStorageInterface::createStorage())
	, devMode(api.core->isDevMode())
	, api(api)
	, resources(resources)
	, reflection(std::move(reflection))
	, componentDeleterTable(std::make_shared<ComponentDeleterTable>())
	, entityPool(std::make_shared<TypedPool<Entity>>())
	, alwaysEnabledComponents(this->reflection->getAlwaysEnabledComponents()) // Watch out for initialisation order!
	, updateMemoryPool(std::make_unique<TempMemoryPool>(1 * 1024 * 1024))
	, renderMemoryPool(std::make_unique<TempMemoryPool>(1 * 1024 * 1024))
	, uuid(UUIDv4::generate())
{
}

World::World(World& world, StagingWorldTag tag)
	: entityMap(world.entityMap)
	, maskStorage(FamilyMask::MaskStorageInterface::createStorage())
	, devMode(world.devMode)
	, headless(world.headless)
	, background(world.background)
	, transform2DAnisotropy(world.transform2DAnisotropy)
	, api(world.api)
	, resources(world.resources)
	, reflection(world.reflection)
	, componentDeleterTable(world.componentDeleterTable)
	, entityPool(world.entityPool)
	, alwaysEnabledComponents(world.alwaysEnabledComponents)
	, updateMemoryPool(std::make_unique<TempMemoryPool>(16 * 1024))
	, renderMemoryPool(std::make_unique<TempMemoryPool>(16 * 1024))
	, uuid(UUIDv4::generate())
{
}

World::~World()
{
	terminating = true;

	for (auto& tl: systems) {
		for (auto& s: tl) {
			if (s->initialised) {
				s->deInit();
			}
		}
	}
	
	for (auto& f: families) {
		//f.second->clearEntities();
		f->clearEntities();
	}
	for (auto& tl: systems) {
		tl.clear();
	}

	for (auto e: entitiesPendingCreation) {
		e->clearParentAndChildren();
	}
	for (auto e: entities) {
		e->clearParentAndChildren();
	}
	for (auto e: entitiesPendingCreation) {
		deleteEntity(e);
	}
	for (auto e: entities) {
		deleteEntity(e);
	}

	families.clear();
	services.clear();

	updateMemoryPool.reset();
	renderMemoryPool.reset();
}

std::unique_ptr<World> World::make(const HalleyAPI& api, Resources& resources, const String& sceneName, bool devMode)
{
	return make(api, resources, sceneName, std::nullopt, devMode);
}

std::unique_ptr<World> World::make(const HalleyAPI& api, Resources& resources, const String& sceneName, const std::optional<String>& systemTag, bool devMode)
{
	auto world = std::make_unique<World>(api, resources, std::make_shared<WorldReflection>(*CreateEntityFunctions::getCodegenFunctions()));
	world->loadScene(sceneName, systemTag, devMode);
	return world;
}

void World::loadScene(const String& sceneName, const std::optional<String>& systemTag, bool devMode)
{
	const auto& sceneConfig = resources.get<ConfigFile>(sceneName)->getRoot();
	setName(sceneName);
	loadSystems(sceneConfig, systemTag, devMode);
}

void World::loadSystems(const ConfigNode& root, const std::optional<String>& systemTag, bool devMode)
{
	for (const auto& [timelineName, tlSystems]: root["timelines"].asMap()) {
		const TimeLine timeline = fromString<TimeLine>(timelineName);

		for (auto& systemEntry: tlSystems) {
			String systemName;
			Vector<String> systemTags;
			bool devOnly = false;

			if (systemEntry.getType() == ConfigNodeType::String) {
				systemName = systemEntry.asString();
			} else if (systemEntry.getType() == ConfigNodeType::Map) {
				systemName = systemEntry["name"].asString();
				systemTags = systemEntry["tags"].asVector<String>({});
				devOnly = systemEntry["devOnly"].asBool(false);
			}

			if (!devOnly || devMode) {
				if (systemTags.empty() || !systemTag || std_ex::contains(systemTags, *systemTag)) {
					if (auto system = reflection->createSystem(systemName + "System")) {
						addSystem(std::move(system), timeline).setName(systemName);
					}
				}
			}
		}
	}
}

std::unique_ptr<World> World::makeStagingWorld()
{
	return std::unique_ptr<World>(new World(*this, StagingWorldTag()));
}

System& World::addSystem(std::unique_ptr<System> system, TimeLine timelineType)
{
	system->api = &api;
	system->resources = &resources;
	auto& ref = *system.get();
	auto& timeline = getSystems(timelineType);
	timeline.emplace_back(std::move(system));
	ref.onAddedToWorld(*this, int(timeline.size()));
	return ref;
}

void World::removeSystem(System& system)
{
	for (auto& sys : systems) {
		for (size_t i = 0; i < sys.size(); i++) {
			if (sys[i].get() == &system) {
				sys.erase(sys.begin() + i);
				return;
			}
		}
	}
}

Vector<std::unique_ptr<System>>& World::getSystems(TimeLine timeline)
{
	return systems[static_cast<int>(timeline)];
}

const Vector<std::unique_ptr<System>>& World::getSystems(TimeLine timeline) const
{
	return systems[static_cast<int>(timeline)];
}

Vector<System*> World::getSystems()
{
	size_t n = 0;
	for (auto& tl : systems) {
		n += tl.size();
	}
	Vector<System*> result(n);

	int i = 0;
	for (auto& tl : systems) {
		for (auto& s : tl) {
			result[i++] = s.get();
		}
	}
	return result;
}

System& World::getSystem(const String& name)
{
	for (auto& tl : systems) {
		for (auto& s : tl) {
			if (s->name == name) {
				return *s.get();
			}
		}
	}
	throw Exception("System not found: " + name, HalleyExceptions::Entity);
}

Service& World::addService(std::shared_ptr<Service> service)
{
	auto& ref = *service;
	if (services.find(typeid(ref)) != services.end()) {
		throw Exception("Service already registered: " + service->getName(), HalleyExceptions::Entity);
	}
	services[typeid(ref)] = std::move(service);
	ref.onAddedToWorld(*this);
	return ref;
}

EntityRef World::createEntity(String name, std::optional<EntityRef> parent)
{
	return createEntity(UUIDv4(), name, parent);
}

EntityRef World::createEntity(String name, EntityId parentId)
{
	return createEntity(UUIDv4(), name, tryGetEntity(parentId));
}

EntityRef World::createEntity(UUIDv4 uuid, String name, EntityId parentId)
{
	return createEntity(uuid, name, tryGetEntity(parentId));
}

EntityRef World::createEntity(UUIDv4 uuid, String name, std::optional<EntityRef> parent, WorldPartitionId worldPartition)
{
	if (!uuid.isValid()) {
		uuid = UUIDv4::generate();
	}

	// Don't do this check in release mode as it's somewhat expensive
	if (devMode && uuidMap.contains(uuid)) {
		const auto oldEntity = uuidMap.at(uuid);
		if (oldEntity->getInstanceUUID() != uuid) {
			throw Exception("Error creating entity \"" + name + "\" - World::uuidMap is seemingly corrupted", HalleyExceptions::Entity);
		} else {
			if (oldEntity->parent || !oldEntity->children.empty() || !oldEntity->componentIds.empty()) {
				String parentInfo;
				if (parent) {
					parentInfo = " as child of " + parent->getName() + " [" + parent->getPrefabAssetId() + "]";
				} else {
					parentInfo = " (root)";
				}
				if (oldEntity->worldPartition == worldPartition) {
					throw Exception("Error creating entity \"" + name + "\"" + parentInfo + " - UUID " + toString(uuid) + " already exists as " + (oldEntity->name ? *oldEntity->name : String()), HalleyExceptions::Entity);
				} else {
					Logger::logError("Error creating entity \"" + name + "\"" + parentInfo + " - UUID " + toString(uuid) +
						" already exists as " + (oldEntity->name ? *oldEntity->name : String()) +
						" in world partition " + toString(oldEntity->worldPartition));
				}
			} else if (oldEntity->fromNetwork) {
				// NOTE: Currently this can happen on network clients sometimes. An empty entity
				// seems to be alive still. For now, log an error instead of throwing an exception.
				Logger::logError("Error creating entity \"" + name + "\" - UUID " + toString(uuid) + " from network, already exists as " + (oldEntity->name ? *oldEntity->name : String()));
			}
		}
	}
	
	Entity* entity = new(entityPool->alloc()) Entity();
	if (entity == nullptr) {
		throw Exception("Error creating entity - out of memory?", HalleyExceptions::Entity);
	}
	entity->instanceUUID = uuid;
	entity->worldPartition = worldPartition;

	entitiesPendingCreation.push_back(entity);
	allocateEntity(entity);

	auto e = EntityRef(*entity, *this);
	e.setName(std::move(name));

	if (parent && parent->isValid()) {
		e.setParent(parent.value());
	}

	uuidMap[uuid] = entity;
	
	return e;
}

void World::moveEntitiesFrom(World& other, std::optional<WorldPartitionId> worldPartition, bool otherIsAboutToBeDestroyed)
{
	// First, make sure other doesn't have any pending entities that actually need deletion
	other.spawnPending();

	if (otherIsAboutToBeDestroyed) {
		other.uuidMap.clear();
	}

	// Find entities to move
	Vector<Entity*> entitiesToMove;
	const auto entitySpan = other.entities.const_span();
	const auto nEntities = entitySpan.size();
	for (size_t i = 0; i < nEntities; i++) {
		auto& e = *entitySpan[i];
		if (i + 20 < nEntities) {
			prefetchObjectL2(*entitySpan[i + 20]);
		}
		if (!e.fromNetwork && (!worldPartition || e.worldPartition == worldPartition)) {
			entitiesToMove.push_back(&e);
			e.alive = false;
			e.dirty = true;
			other.uuidMap.erase(e.getInstanceUUID());
		}
	}

	// Update other world
	// We tell it not to delete entities - we want them to "leak" since we're stealing them
	// It'll still remove it from families and whatnot
	other.entityDirty = true;
	other.canDeleteEntities = false;
	other.spawnPending();
	other.canDeleteEntities = true;

	// Add entities to my pending list
	const auto canRebindIds = reflection->getRebindableComponents();
	entitiesPendingCreation.reserve(entitiesPendingCreation.size() + entitiesToMove.size());
	uuidMap.reserve(uuidMap.size() + entitiesToMove.size());
	for (auto* e: entitiesToMove) {
		e->dirty = true;
		e->alive = true;
		e->mask = FamilyMask::Handle();

		const auto ids = e->componentIds.const_span();
		const auto n = ids.size();
		for (size_t i = 0; i < n; ++i) {
			if (canRebindIds.contains(ids[i])) {
				reflection->getComponentReflector(ids[i]).rebindComponent(*e->componentPtrs[i], EntityRef(*e, *this), true);
			}
		}

		entitiesPendingCreation.push_back(e);
		uuidMap[e->getInstanceUUID()] = e;
	}

	// Update me
	spawnPending();
}

bool World::tryDestroyEntity(EntityId id)
{
	auto e = tryGetEntity(id);
	if (e.isValid() && e.isAlive()) {
		destroyEntity(e);
		return true;
	}
	return false;
}

void World::destroyEntity(EntityId id)
{
	doDestroyEntity(id);
}

void World::destroyEntity(EntityRef entity)
{
	if (!entity.isValid()) {
		Logger::logWarning("Attempting to destroy invalid EntityRef.");
		return;
	}
	if (!entity.entity->isAlive()) {
		Logger::logWarning("Attempting to destroy entity \"" + entity.getName() + "\" which is already dead.");
		return;
	}
	if (entity.world != this) {
		throw Exception("Attempting to destroy an entity which does not belong to this world.", HalleyExceptions::Entity);
	}
	
	doDestroyEntity(entity.entity);
}

void World::doDestroyEntity(EntityId id)
{
	const auto e = tryGetRawEntity(id);
	if (e) [[likely]] {
		if (!e->isAlive()) [[unlikely]] {
			Logger::logWarning("Attempting to destroy entity \"" + (e->name ? *e->name : String::emptyString()) + "\" which is already dead.");
			return;
		}

		doDestroyEntity(e);
	} else if (id.isValid()) {
		Logger::logWarning("Attempting to destroy entityId which doesn't match any entities. Has it already been destroyed?");
	}
}

void World::doDestroyEntity(Entity* e)
{
	e->destroy(*this);
	entityDirty = true;
}

EntityRef World::getEntity(EntityId id)
{
	Entity* entity = tryGetRawEntity(id);
	if (entity == nullptr) [[unlikely]] {
		throw Exception("Entity does not exist: " + toString(id), HalleyExceptions::Entity);
	}
	return EntityRef(*entity, *this);
}

ConstEntityRef World::getEntity(EntityId id) const
{
	const Entity* entity = tryGetRawEntity(id);
	if (entity == nullptr) [[unlikely]] {
		throw Exception("Entity does not exist: " + toString(id), HalleyExceptions::Entity);
	}
	return ConstEntityRef(*entity, *this);
}

EntityRef World::tryGetEntity(EntityId id)
{
	if (!id) {
		return EntityRef();
	}
	Entity* entity = tryGetRawEntity(id);
	return entity ? EntityRef(*entity, *this) : EntityRef();
}

ConstEntityRef World::tryGetEntity(EntityId id) const
{
	if (!id) {
		return EntityRef();
	}
	const Entity* entity = tryGetRawEntity(id);
	return entity ? ConstEntityRef(*entity, *this) : ConstEntityRef();
}

Entity* World::tryGetRawEntity(EntityId id)
{
	if (!id) {
		return nullptr;
	}
	auto* v = entityMap->get(id.value);
	if (v == nullptr) [[unlikely]] {
		return nullptr;
	}
	return *v;
}

const Entity* World::tryGetRawEntity(EntityId id) const
{
	if (!id) [[unlikely]] {
		return nullptr;
	}
	const auto* v = entityMap->get(id.value);
	if (v == nullptr) [[unlikely]] {
		return nullptr;
	}
	return *v;
}

std::optional<EntityRef> World::findEntity(const UUIDv4& id)
{
	const auto result = uuidMap.find(id);
	if (result != uuidMap.end()) {
		HalleyAssertDev(result->second->getInstanceUUID() == id);
		return EntityRef(*result->second, *this);
	}
	return {};
}

size_t World::numEntities() const
{
	return entities.size();
}

Vector<EntityRef> World::getEntities()
{
	Vector<EntityRef> result;
	result.reserve(entities.size());
	for (auto& e: entities) {
		result.emplace_back(*e, *this);
	}
	return result;
}

Vector<ConstEntityRef> World::getEntities() const
{
	Vector<ConstEntityRef> result;
	result.reserve(entities.size());
	for (auto& e : entities) {
		result.emplace_back(*e, *this);
	}
	return result;
}

Vector<EntityRef> World::getTopLevelEntities()
{
	Vector<EntityRef> result;
	result.reserve(entities.size());
	for (auto& e : entities) {
		if (e->getParent() == nullptr) {
			result.emplace_back(*e, *this);
		}
	}
	return result;
}

Vector<ConstEntityRef> World::getTopLevelEntities() const
{
	Vector<ConstEntityRef> result;
	result.reserve(entities.size());
	for (auto& e : entities) {
		if (e->getParent() == nullptr) {
			result.emplace_back(*e, *this);
		}
	}
	return result;
}

gsl::span<Entity*> World::getRawEntities()
{
	return entities.span();
}

void World::onEntityDirty()
{
	entityDirty = true;
}

void World::setEntityReloaded()
{
	entityReloaded = true;
	entityDirty = true;
}

size_t World::sendSystemMessage(SystemMessageContext origContext, const String& targetSystem, SystemMessageDestination destination)
{
	using enum SystemMessageDestinationType;

	const bool amITheHost = !networkInterface || networkInterface->isHost();
	const uint8_t myPeerId = networkInterface ? networkInterface->getMyPeerId().value_or(0) : static_cast<uint8_t>(0);

	// Pre-process specific peer
	if (destination.type == SpecificPeer) {
		if (destination.dstPeerId == 0) {
			destination.type = Host;
		} else if (destination.dstPeerId == myPeerId) {
			destination.type = Local;
		}
	}

	// Choose where to send
	bool sendLocal = false;
	bool sendRemote = false;
	switch (destination.type) {
	case Local:
		sendLocal = true;
		break;
	case AllClients:
		sendLocal = true;
		sendRemote = true;
		break;
	case Host:
		sendLocal = amITheHost;
		sendRemote = !amITheHost;
		break;
	case RemoteClients:
	case SpecificPeer:
		sendRemote = true;
		break;
	}

	// Choose target timeline
	std::optional<int> targetTimeline;
	size_t systemCount = 0;
	for (int i = 0; i < static_cast<int>(TimeLine::NUMBER_OF_TIMELINES); ++i) {
		auto& timeline = systems[i];
		for (const auto& system : timeline) {
			if (system->canHandleSystemMessage(origContext.msgId, targetSystem)) {
				if (!targetTimeline) {
					targetTimeline = i;
				} else if (i != targetTimeline) {
					throw Exception("System Message being received by systems across multiple timelines.", HalleyExceptions::Entity);
				}
				++systemCount;
			}
		}
	}

	if (!targetTimeline) {
		if (!targetSystem.isEmpty()) {
			const std::optional<String> name = reflection ? std::optional(reflection->getSystemMessageReflector(origContext.msgId).getName()) : std::nullopt;
			Logger::logWarning("Message " + (name ? "\"" + *name + "\"" : "id " + toString(origContext.msgId)) + " sent to system \"" + targetSystem + "\" was not received by any systems.");
		}
		return 0;
	}

	auto& context = pendingSystemMessages[*targetTimeline].emplace_back(std::move(origContext));
	if (sendLocal) {
		for (auto& system : systems[*targetTimeline]) {
			if (system->canHandleSystemMessage(context.msgId, targetSystem)) {
				system->receiveSystemMessage(context);
			}
		}
	}

	size_t totalCount = 0;
	if (sendLocal) {
		totalCount += systemCount;
	}

	if (sendRemote) {
		sendNetworkSystemMessage(targetSystem, context, destination);
		const int nDstPeers = destination.type == Host || destination.type == SpecificPeer ? 1 : 2;  // Assume at least two clients for non-host sends
		totalCount += nDstPeers * systemCount;
	}

	return totalCount;
}

bool World::isDevMode() const
{
	return devMode;
}

void World::setEditor(bool isEditor)
{
	editor = isEditor;
}

bool World::isEditor() const
{
	return editor;
}

void World::onEntityDestroyed(const UUIDv4& uuid)
{
	uuidMap.erase(uuid);
}

bool World::isTerminating() const
{
	return terminating;
}

float World::getTransform2DAnisotropy() const
{
	return transform2DAnisotropy;
}

void World::setTransform2DAnisotropy(float anisotropy)
{
	transform2DAnisotropy = anisotropy;
}

bool World::isHeadless() const
{
	return headless;
}

void World::setHeadless(bool headless)
{
	this->headless = headless;
}

bool World::isBackground() const
{
	return background;
}

void World::setBackground(bool background)
{
	this->background = background;
}

TempMemoryPool& World::getUpdateMemoryPool() const
{
	return *updateMemoryPool;
}

TempMemoryPool& World::getRenderMemoryPool() const
{
	return *renderMemoryPool;
}

void World::deleteEntity(Entity* entity)
{
	HalleyAssertDev(entity);
	const auto id = entity->getEntityId().value;

	entity->destroyComponents(*componentDeleterTable);
	entity->~Entity();

	entityPool->free(entity);
	entityMap->freeId(id);
}

bool World::hasSystemsOnTimeLine(TimeLine timeline) const
{
	return !getSystems(timeline).empty();
}

void World::step(TimeLine timeline, Time elapsed)
{
	//ProfilerEvent event(timeline == TimeLine::FixedUpdate ? ProfilerEventType::WorldFixedUpdate : ProfilerEventType::WorldVariableUpdate);

	if (timeline == TimeLine::VariableUpdate) {
		++frameNumber;
	}

	spawnPending();

	initSystems(std::to_array({ TimeLine::FixedUpdate, TimeLine::VariableUpdate, TimeLine::VariableUpdateUI, TimeLine::Render }));
	updateSystems(timeline, elapsed);
	processSystemMessages(timeline);
}

void World::render(RenderContext& rc)
{
	//ProfilerEvent event(ProfilerEventType::WorldSystemRender);

	initSystems(std::to_array({ TimeLine::FixedUpdate, TimeLine::VariableUpdate, TimeLine::VariableUpdateUI, TimeLine::Render }));
	renderSystems(rc);
	rc.flush();
}

void World::allocateEntity(Entity* entity) {
	auto res = entityMap->alloc();
	*res.first = entity;
	entity->entityId.value = res.second;
}

void World::spawnPending()
{
	if (!entitiesPendingCreation.empty()) {
		for (auto& e : entitiesPendingCreation) {
			e->onReady();
		}
		std::move(entitiesPendingCreation.begin(), entitiesPendingCreation.end(), std::insert_iterator<decltype(entities)>(entities, entities.end()));
		entitiesPendingCreation.clear();
		entityDirty = true;
	}

	updateEntities();
}

void World::updateEntities()
{
	if (!entityDirty) {
		return;
	}

	const auto event = ProfilerEvent(ProfilerEventType::WorldUpdateEntities);

	++familyRevision;

	entityDirty = false;

	auto entitiesLocal = entities.span();
	size_t nEntities = entitiesLocal.size();

	Vector<uint32_t> entitiesRemoved;
	Vector<Entity*> entitiesWithStaleComponents;

	struct FullEntry {
		FamilyMaskType maskType;
		EntityId::Index index;
		Entity* entity;

		FullEntry() = default;
		FullEntry(FamilyMaskType maskType, EntityId::Index index, Entity* entity)
			: maskType(std::move(maskType)), index(index), entity(entity)
		{}
	};
	
	struct ShortEntry {
		FamilyMaskType maskType;
		EntityId::Index index;

		ShortEntry() = default;
		ShortEntry(FamilyMaskType maskType, EntityId::Index index)
			: maskType(std::move(maskType)), index(index)
		{}
	};

	struct FamilyTodo {
		Vector<FullEntry> toAdd;
		Vector<ShortEntry> toRemove;
		Vector<ShortEntry> toReload;
		Vector<FullEntry> toRefreshComponentPointers;
	};
	HashMap<FamilyMaskType, FamilyTodo> pending;
	pending.reserve(32);

	// Update all entities
	// This loop should be as fast as reasonably possible
	for (size_t i = 0; i < nEntities; i++) {
		auto& entity = *entitiesLocal[i];
		if (i + 20 < nEntities) { // Watch out for sign! Don't subtract!
			prefetchObjectL2(*entitiesLocal[i + 20]);
		}

		// Check if it needs any sort of updating
		if (entity.needsRefresh()) {
			// First of all, let's check if it's dead
			if (!entity.isAlive()) {
				// Remove from systems
				pending[entity.getMask()].toRemove.emplace_back(FamilyMaskType(), entity.getEntityId().getIndex());
				entitiesRemoved.push_back(static_cast<uint32_t>(i));
			} else {
				// Check visibile partition first, as this might add/remove components
				updateVisiblePartition(entity);

				// It's alive, so check old and new system inclusions
				FamilyMaskType oldMask = entity.getMask();
				entity.refresh(maskStorage.get(), *componentDeleterTable, alwaysEnabledComponents);
				FamilyMaskType newMask = entity.getMask();

				if (entity.hasStaleComponents()) {
					entitiesWithStaleComponents.push_back(&entity);
					if (entity.hasReplacedComponents()) {
						// Deleting then re-adding the same component doesn't trigger family add/remove, so force refresh to get new pointers
						pending[oldMask].toRefreshComponentPointers.emplace_back(newMask, entity.getEntityId().getIndex(), &entity);
					}
				}

				// Did it change?
				if (oldMask != newMask) {
					const auto idx = entity.getEntityId().getIndex();
					pending[oldMask].toRemove.emplace_back(newMask, idx);
					pending[newMask].toAdd.emplace_back(oldMask, idx, &entity);
				}
			}
		}
	}

	if (entityReloaded) {
		for (size_t i = 0; i < nEntities; i++) {
			auto& entity = *entitiesLocal[i];
			if (entity.reloaded && entity.isAlive()) {
				pending[entity.getMask()].toReload.emplace_back(entity.getMask(), entity.getEntityId().getIndex());
				entity.reloaded = false;
			}
		}
	}

	entityReloaded = false;

	// Go through every family adding/removing entities as needed
	if (maskStorage) {
		for (auto& todo: pending) {
			for (auto* fam: getFamiliesFor(todo.first)) {
				const auto& optFamMask = fam->optionalMask;
				auto& ms = *maskStorage;
				
				for (auto& e: todo.second.toRemove) {
					// Only remove if the entity is not about to be re-added
					const auto& newMask = e.maskType;
					if (!fam->matches(newMask, ms)) {
						fam->removeEntity(e.index);
					}
				}

				for (auto& e: todo.second.toAdd) {
					// Only add if the entity was not already in this
					const auto& oldMask = e.maskType;
					const auto& newMask = todo.first;
					if (!fam->matches(oldMask, ms)) {
						fam->addEntity(*e.entity);
					} else if (optFamMask.unionChangedBetween(oldMask, newMask, ms)) {
						// Needs refreshing of optional references
						fam->refreshEntityOptionals(*e.entity);
					}
				}

				for (auto& e : todo.second.toRefreshComponentPointers) {
					if (fam->matches(e.maskType, ms)) {
						// Still belongs here, but might have new components, retrieve them all again
						fam->refreshEntity(*e.entity);
					}
				}

				for (auto& e : todo.second.toReload) {
					fam->reloadEntity(e.index);
				}
			}
		}
	}

	// Update families
	for (auto& iter : families) {
		if (iter->needsUpdate()) {
			iter->updateEntities();
		}
	}

	// Process deletion of stale components after family removal callbacks
	for (auto* entity: entitiesWithStaleComponents) {
		if (!entity->needsRefresh()) {
			entity->deleteStaleComponents(*componentDeleterTable);
		}
	}

	// Actually remove dead entities
	if (!entitiesRemoved.empty()) {
		size_t livingEntityCount = entities.size();
		for (int i = int(entitiesRemoved.size()); --i >= 0; ) {
			const auto idx = entitiesRemoved[i];
			auto& entity = *entities[idx];

			// Remove
			if (canDeleteEntities) {
				deleteEntity(&entity);
			}

			// Put it at the back of the array, so it's removed when the array gets resized
			std::swap(entities[idx], entities[--livingEntityCount]);
		}
		entities.resize(livingEntityCount);
	}
}

void World::initSystems(gsl::span<const TimeLine> timelines)
{
	for (auto& tl: timelines) {
		auto& curSystems = systems[int(tl)];

		for (auto& system: curSystems) {
			if (system->tryPreInit()) {
				updateMemoryPool->reset();
			}
		}
		for (auto& system: systems[int(tl)]) {
			// If the system is initialised, also check for any entities that need spawning
			if (system->tryInit()) {
				spawnPending();
				updateMemoryPool->reset();
			}
		}
	}
}

void World::updateSystems(TimeLine timeline, Time elapsed)
{
	for (auto& system : getSystems(timeline)) {
		updateMemoryPool->reset();
		system->doUpdate(elapsed);
		spawnPending();
		updateMemoryPool->reset();
	}
}

void World::renderSystems(RenderContext& rc) const
{
	for (auto& system : getSystems(TimeLine::Render)) {
		renderMemoryPool->reset();
		system->doRender(rc);
		renderMemoryPool->reset();
	}
}

Family& World::addFamily(std::unique_ptr<Family> family) noexcept
{
	onAddFamily(*family);
	return *families.emplace_back(std::move(family));
}

void World::onAddFamily(Family& family) noexcept
{
	// Add any existing entities to this new family
	if (maskStorage) {
		size_t nEntities = entities.size();
		for (size_t i = 0; i < nEntities; i++) {
			auto& entity = *entities[i];
			if (family.matches(entity.getMask(), *maskStorage)) {
				family.addEntity(entity);
			}
		}
	}
	familyCache.clear();
}

const Vector<Family*>& World::getFamiliesFor(const FamilyMaskType& mask)
{
	auto i = familyCache.find(mask);
	if (i != familyCache.end()) {
		return i->second;
	} else {
		Vector<Family*> result;
		if (maskStorage) {
			for (auto& iter : families) {
				auto& family = *iter;
				if (family.matches(mask, *maskStorage)) {
					result.push_back(&family);
				}
			}
		}
		familyCache[mask] = std::move(result);
		return familyCache[mask];
	}
}

void World::processSystemMessages(TimeLine timeline)
{
	auto& pool = timeline == TimeLine::Render ? renderMemoryPool : updateMemoryPool;

	bool keepRunning = true;
	auto& timelineSystems = systems[static_cast<int>(timeline)];
	while (keepRunning) {
		pool->reset();
		spawnPending();
		
		keepRunning = false;
		for (auto& system: timelineSystems) {
			system->prepareSystemMessages();
		}
		for (auto& system: timelineSystems) {
			pool->reset();
			system->processSystemMessages();
			pool->reset();
		}
		for (auto& system : timelineSystems) {
			if (system->getSystemMessagesInInbox() > 0) {
				keepRunning = true;
			}
		}
		pool->reset();
	}
	pendingSystemMessages[static_cast<int>(timeline)].clear();
}

bool World::isEntityNetworkOwner(EntityId entityId) const
{
	if (networkInterface) {
		return networkInterface->isOwner(getEntity(entityId));
	}
	return true;
}

bool World::isEntityNetworkOwner(EntityRef entity) const
{
	if (networkInterface) {
		return networkInterface->isOwner(ConstEntityRef(entity));
	}
	return true;
}

bool World::isEntityNetworkOwner(ConstEntityRef entity) const
{
	if (networkInterface) {
		return networkInterface->isOwner(entity);
	}
	return true;
}

bool World::isEntityNetworkAuthority(EntityId entityId) const
{
	if (networkInterface) {
		return networkInterface->isAuthority(getEntity(entityId));
	}
	return true;
}

bool World::isEntityNetworkPositionInterpolating(EntityId entityId) const
{
	if (networkInterface) {
		return networkInterface->isPositionInterpolating(entityId);
	}
	return false;
}

bool World::isEntityNetworkAuthority(EntityRef entity) const
{
	if (networkInterface) {
		return networkInterface->isAuthority(ConstEntityRef(entity));
	}
	return true;
}

bool World::isEntityNetworkAuthority(ConstEntityRef entity) const
{
	if (networkInterface) {
		return networkInterface->isAuthority(entity);
	}
	return true;
}

void World::sendNetworkMessage(EntityId entityId, int messageId, std::unique_ptr<Message> msg)
{
	if (networkInterface) {
		auto options = SerializerOptions(SerializerOptions::maxVersion);
		options.world = this;
		networkInterface->sendEntityMessage(getEntity(entityId), messageId, Serializer::toBytes(*msg, options));
	}
}

void World::sendNetworkSystemMessage(const String& targetSystem, const SystemMessageContext& context, SystemMessageDestination destination)
{
	if (networkInterface) {
		auto options = SerializerOptions(SerializerOptions::maxVersion);
		options.world = this;
		networkInterface->sendSystemMessage(targetSystem, context.msgId, Serializer::toBytes(*context.msg, options), destination, context.callback);
	}
}

std::unique_ptr<Message> World::deserializeMessage(int msgId, gsl::span<const std::byte> data)
{
	auto msg = reflection->createMessage(msgId);

	auto options = SerializerOptions(SerializerOptions::maxVersion);
	options.world = this;
	Deserializer::fromBytes(*msg, data, options);

	return msg;
}

std::unique_ptr<Message> World::deserializeMessage(const String& messageName, const ConfigNode& data)
{
	auto msg = reflection->createMessage(messageName);

	EntitySerializationContext context;
	context.resources = &resources;
	msg->deserialize(context, data);

	return msg;
}

std::unique_ptr<SystemMessage> World::deserializeSystemMessage(int msgId, gsl::span<const std::byte> data)
{
	auto msg = reflection->createSystemMessage(msgId);

	auto options = SerializerOptions(SerializerOptions::maxVersion);
	options.world = this;
	Deserializer::fromBytes(*msg, data, options);

	return msg;
}

std::unique_ptr<SystemMessage> World::deserializeSystemMessage(const String& messageName, const ConfigNode& data)
{
	auto msg = reflection->createSystemMessage(messageName);

	EntitySerializationContext context;
	context.resources = &resources;
	msg->deserialize(context, data);

	return msg;
}

void World::setNetworkInterface(IWorldNetworkInterface* interface)
{
	networkInterface = interface;
}

bool World::isNetworkConnected() const
{
	return networkInterface && networkInterface->isConnected();
}

void World::purgeMessages(int systemId, gsl::span<const int> messageTypes)
{
	for (const auto type: messageTypes) {
		if (const auto iter = entityMessageInbox.find(type); iter != entityMessageInbox.end()) {
			std_ex::erase_if(iter->second, [&] (const std::pair<MessageEntry, EntityId>& e) { return e.first.age == systemId; });
		}
	}
}

void World::sendEntityMessage(EntityId target, MessageEntry msg)
{
	auto id = msg.type;
	entityMessageInbox[id].emplace_back(std::move(msg), target);
}

Vector<std::pair<MessageEntry, EntityId>>* World::getEntityMessageInbox(int messageType)
{
	if (const auto iter = entityMessageInbox.find(messageType); iter != entityMessageInbox.end()) {
		return &iter->second;
	}
	return nullptr;
}

void World::setName(const String& name)
{
	this->name = name;
}

const String& World::getName() const
{
	return name;
}

const UUIDv4& World::getUUID() const
{
	return uuid;
}

void World::generateMemoryReport() const
{
	ResourceMemoryUsage serviceTotal;
	Vector<std::pair<String, ResourceMemoryUsage>> named;

	ResourceMemoryUsage entityTotal;
	for (const auto& entity: entities) {
		entityTotal.ramUsage += entity->getMemoryUsage(*componentDeleterTable);
	}
	named.emplace_back("Entities", entityTotal);

	ResourceMemoryUsage familyTotal;
	for (const auto& family: families) {
		familyTotal.ramUsage += family->getMemoryUsage();
	}
	named.emplace_back("Families", familyTotal);

	named.emplace_back("UUID Map", uuidMap.size());

	for (const auto& service: services) {
		const auto usage = service.second->getMemoryUsage();
		if (usage.getTotal() > 0) {
			named.emplace_back(service.second->getName(), usage);
			serviceTotal += usage;
		}
	}

	const auto total = serviceTotal + entityTotal;

	Logger::logInfo("World memory usage: " + total.toString());
	for (const auto& [k, v]: named) {
		Logger::logInfo("\t" + k + ": " + v.toString());
	}
}

uint32_t World::getFamilyRevision() const
{
	return familyRevision;
}

uint32_t World::getFrameNumber() const
{
	return frameNumber;
}

void World::setVisiblePartitionIds(Vector<WorldPartitionId> partitionIds)
{
	if (visiblePartitionIds != partitionIds) {
		this->visiblePartitionIds = std::move(partitionIds);
		updateAllVisiblePartitions();
	}
}

const Vector<WorldPartitionId>& World::getVisiblePartitionIds() const
{
	return visiblePartitionIds;
}

namespace {

	template <typename T>
	void updateVisiblePartitionGeneric(World& world, Entity& entity, const T& partitions)
	{
		const bool hasTag = entity.hasComponentQuick<InvisiblePartitionTagComponent>();

		if (!entity.hasComponentQuick<Transform2DComponent>()) {
			if (hasTag) {
				auto e = EntityRef(entity, world);
				e.removeComponent<InvisiblePartitionTagComponent>();
			}
			return;
		}

		const bool visibleSet = std_ex::contains(partitions, entity.getWorldPartition());
		if (visibleSet) {
			if (hasTag) {
				auto e = EntityRef(entity, world);
				e.removeComponent<InvisiblePartitionTagComponent>();
			}
		} else {
			if (!hasTag) {
				auto e = EntityRef(entity, world);
				e.addComponent(InvisiblePartitionTagComponent());
			}
		}	
	}

	void updateVisiblePartitionNoPartition(World& world, Entity& entity)
	{
		if (entity.hasComponentQuick<InvisiblePartitionTagComponent>()) {
			auto e = EntityRef(entity, world);
			e.removeComponent<InvisiblePartitionTagComponent>();
		}
	}

}

void World::updateAllVisiblePartitions()
{
	const auto entitiesLocal = entities.span();
	size_t nEntities = entitiesLocal.size();

	if (visiblePartitionIds.empty()) {
		for (size_t i = 0; i < nEntities; i++) {
			auto& entity = *entitiesLocal[i];
			if (i + 20 < nEntities) {
				prefetchL2(entitiesLocal[i + 20]);
			}
			updateVisiblePartitionNoPartition(*this, entity);
		}
	} else {
		if (visiblePartitionIds.size() <= 8) {
			std::array<WorldPartitionId, 8> partitions;
			partitions.fill(std::numeric_limits<WorldPartitionId>::max());
			for (size_t i = 0; i < visiblePartitionIds.size(); ++i) {
				partitions[i] = visiblePartitionIds[i];
			}
			for (size_t i = 0; i < nEntities; i++) {
				auto& entity = *entitiesLocal[i];
				if (i + 20 < nEntities) {
					prefetchL2(entitiesLocal[i + 20]);
				}
				updateVisiblePartitionGeneric(*this, entity, partitions);
			}
		} else {
			const auto partitions = visiblePartitionIds.span();

			for (size_t i = 0; i < nEntities; i++) {
				auto& entity = *entitiesLocal[i];
				if (i + 20 < nEntities) {
					prefetchL2(entitiesLocal[i + 20]);
				}
				updateVisiblePartitionGeneric(*this, entity, partitions);
			}
		}
	}
}

void World::updateVisiblePartition(Entity& entity)
{
	if (visiblePartitionIds.empty()) {
		updateVisiblePartitionNoPartition(*this, entity);
	} else {
		updateVisiblePartitionGeneric(*this, entity, visiblePartitionIds.span());
	}
}
