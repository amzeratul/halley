#pragma once

#include <memory>
#include <typeindex>
#include <typeinfo>
#include <type_traits>
#include "entity_id.h"
#include "family_mask.h"
#include "family.h"
#include <halley/time/halleytime.h>
#include <halley/text/halleystring.h>
#include <halley/data_structures/mapped_pool.h>
#include <halley/time/stopwatch.h>
#include <halley/data_structures/vector.h>
#include <halley/data_structures/tree_map.h>
#include "service.h"
#include "create_functions.h"
#include "halley/utils/attributes.h"
#include <halley/data_structures/memory_pool.h>
#include "system_message.h"
#include "world_reflection.h"
#include "system_interface.h"
#include "halley/data_structures/temp_allocator.h"

namespace Halley {
	class SystemMessage;
	class SystemMessageDestination;
	struct SystemMessageContext;
	class UUIDv4;
	class ConfigNode;
	class RenderContext;
	class Entity;
	class System;
	class Painter;
	class HalleyAPI;

	class IWorldNetworkInterface {
	public:
		virtual ~IWorldNetworkInterface() = default;

		virtual void sendEntityMessage(EntityRef entity, int messageId, Bytes messageData) = 0;
		virtual void sendSystemMessage(String targetSystem, int messageId, Bytes messageData, SystemMessageDestination destination, SystemMessageCallback callback) = 0;
		virtual bool isHost() const = 0;
		virtual bool isConnected() const = 0;
		virtual bool isOwner(ConstEntityRef entity) const = 0;
		virtual bool isAuthority(ConstEntityRef entity) const = 0;
		virtual std::optional<uint8_t> getMyPeerId() const = 0;
		virtual bool isPositionInterpolating(EntityId entityId) const { return false; }
	};

	class World
	{
	public:
		World(World&& other) = default;
		World(const HalleyAPI& api, Resources& resources, std::shared_ptr<WorldReflection> reflection);
		~World();

		static std::unique_ptr<World> make(const HalleyAPI& api, Resources& resources, const String& sceneName, bool devMode);
		static std::unique_ptr<World> make(const HalleyAPI& api, Resources& resources, const String& sceneName, const std::optional<String>& systemTag, bool devMode);
		void loadScene(const String& sceneName, const std::optional<String>& systemTag, bool devMode);
		std::unique_ptr<World> makeStagingWorld();

		void step(TimeLine timeline, Time elapsed);
		void render(RenderContext& rc);
		bool hasSystemsOnTimeLine(TimeLine timeline) const;
		
		System& addSystem(std::unique_ptr<System> system, TimeLine timeline);
		void removeSystem(System& system);
		Vector<System*> getSystems();
		System& getSystem(const String& name);
		Vector<std::unique_ptr<System>>& getSystems(TimeLine timeline);
		const Vector<std::unique_ptr<System>>& getSystems(TimeLine timeline) const;

		Service& addService(std::shared_ptr<Service> service);
		void loadSystems(const ConfigNode& config, const std::optional<String>& systemTag = {}, bool devMode = false);
		
		template <typename T>
		T* tryGetService([[maybe_unused]] std::string_view systemName = "")
		{
			static_assert(std::is_base_of<Service, T>::value, "Must extend Service");

			const auto iter = services.find(std::type_index(typeid(T)));

			if (iter == services.end()) {
				if constexpr (std::is_default_constructible_v<T>) {
					return static_cast<T*>(&addService(std::make_shared<T>()));
				} else {
					return nullptr;
				}
			}
			return static_cast<T*>(iter->second.get());
		}
		
		template <typename T>
		T& getService(std::string_view systemName = "")
		{
			if (T* service = tryGetService<T>()) {
				return *service;
			}
			const auto serviceName = typeid(T).name();
			throw Exception(String("Service \"") + serviceName + "\" required by \"" + (systemName.empty() ? "" : (String(systemName) + "System")) + "\" not found, and it cannot be default constructed.", HalleyExceptions::Entity);
		}

		EntityRef createEntity(String name = "", std::optional<EntityRef> parent = {});
		EntityRef createEntity(String name, EntityId parentId);
		EntityRef createEntity(UUIDv4 uuid, String name, EntityId parentId);
		EntityRef createEntity(UUIDv4 uuid, String name = "", std::optional<EntityRef> parent = {}, WorldPartitionId worldPartition = 0);

		void moveEntitiesFrom(World& other, std::optional<WorldPartitionId> worldPartition, bool otherIsAboutToBeDestroyed = false);

		bool tryDestroyEntity(EntityId id);
		void destroyEntity(EntityId id);
		void destroyEntity(EntityRef entity);

		EntityRef getEntity(EntityId id);
		ConstEntityRef getEntity(EntityId id) const;
		EntityRef tryGetEntity(EntityId id);
		ConstEntityRef tryGetEntity(EntityId id) const;
		Entity* tryGetRawEntity(EntityId id);
		const Entity* tryGetRawEntity(EntityId id) const;
		std::optional<EntityRef> findEntity(const UUIDv4& id);

		size_t numEntities() const;
		Vector<EntityRef> getEntities();
		Vector<ConstEntityRef> getEntities() const;
		Vector<EntityRef> getTopLevelEntities();
		Vector<ConstEntityRef> getTopLevelEntities() const;

		gsl::span<Entity*> getRawEntities();

		void spawnPending(); // Warning: use with care, will invalidate entities

		void onEntityDirty();

		void setEntityReloaded();

		template <typename T>
		Family& getFamily() noexcept
		{
			// Disable re-using of families due to optional and excluded components messing them up
			/*
			FamilyMaskType mask = T::Type::readMask();
			auto iter = families.find(mask);
			if (iter != families.end()) {
				return *iter->second;
			}
			*/

			return addFamily(std::make_unique<FamilyImpl<T>>(*maskStorage));
		}

		const WorldReflection& getReflection() const { return *reflection; }
		MaskStorage& getMaskStorage() const noexcept { return *maskStorage; }
		ComponentDeleterTable& getComponentDeleterTable() const { return *componentDeleterTable; }

		size_t sendSystemMessage(SystemMessageContext context, const String& targetSystem, SystemMessageDestination destination);

		void setNetworkInterface(IWorldNetworkInterface* interface);
		bool isNetworkConnected() const;
		bool isEntityNetworkOwner(EntityId entityId) const;
		bool isEntityNetworkOwner(EntityRef entity) const;
		bool isEntityNetworkOwner(ConstEntityRef entity) const;
		bool isEntityNetworkAuthority(EntityId entityId) const;
		bool isEntityNetworkAuthority(EntityRef entity) const;
		bool isEntityNetworkAuthority(ConstEntityRef entity) const;
		bool isEntityNetworkPositionInterpolating(EntityId entityId) const;
		void sendNetworkMessage(EntityId entityId, int messageId, std::unique_ptr<Message> msg);
		void sendNetworkSystemMessage(const String& targetSystem, const SystemMessageContext& context, SystemMessageDestination destination);
		std::unique_ptr<Message> deserializeMessage(int msgId, gsl::span<const std::byte> data);
		std::unique_ptr<Message> deserializeMessage(const String& messageName, const ConfigNode& data);
		std::unique_ptr<SystemMessage> deserializeSystemMessage(int msgId, gsl::span<const std::byte> data);
		std::unique_ptr<SystemMessage> deserializeSystemMessage(const String& messageName, const ConfigNode& data);

		bool isDevMode() const;

		void setEditor(bool isEditor);
		bool isEditor() const;

		void onEntityDestroyed(const UUIDv4& uuid);
		bool isTerminating() const;

		float getTransform2DAnisotropy() const;
		void setTransform2DAnisotropy(float anisotropy);

		template <typename T>
		T* tryGetInterface()
		{
			const auto iter = systemInterfaces.find(std::type_index(typeid(T)));
			return iter == systemInterfaces.end() ? nullptr : static_cast<T*>(iter->second);
		}

		template <typename T>
		T& getInterface()
		{
			if (auto* ptr = tryGetInterface<T>()) {
				return *ptr;
			} else {
				throw Exception(String("World does not have system interface \"") + typeid(T).name() + "\"", HalleyExceptions::Scripting);
			}
		}

		template <typename T>
		const T* tryGetInterface() const
		{
			const auto iter = systemInterfaces.find(std::type_index(typeid(T)));
			return iter == systemInterfaces.end() ? nullptr : static_cast<T*>(iter->second);
		}

		template <typename T>
		const T& getInterface() const
		{
			if (auto* ptr = tryGetInterface<T>()) {
				return *ptr;
			} else {
				throw Exception(String("World does not have system interface \"") + typeid(T).name() + "\"", HalleyExceptions::Scripting);
			}
		}

		template <typename T>
		void setInterface(T* interface)
		{
			static_assert(std::is_abstract_v<T>);
			static_assert(std::is_base_of_v<ISystemInterface, T>);
			systemInterfaces[std::type_index(typeid(T))] = interface;
		}

		template <typename T>
		T* tryGetComponent(EntityId entityId)
		{
			if (auto e = tryGetRawEntity(entityId)) [[likely]] {
				return e->tryGetComponent<T>(true);
			}
			return nullptr;
		}

		template <typename T>
		const T* tryGetComponent(EntityId entityId) const
		{
			if (auto e = tryGetRawEntity(entityId)) [[likely]] {
				return e->tryGetComponent<T>(true);
			}
			return nullptr;
		}

		// Headless worlds are never meant to render, they won't instantiate things like sprites
		bool isHeadless() const;
		void setHeadless(bool headless);

		// Background worlds are simulating in the background (presumably because another world is on top), they won't do things like update audio listener
		bool isBackground() const;
		void setBackground(bool background);

		TempMemoryPool& getUpdateMemoryPool() const;
		TempMemoryPool& getRenderMemoryPool() const;

		void purgeMessages(int systemId, gsl::span<const int> messageTypes);
		void sendEntityMessage(EntityId target, MessageEntry msg);
		Vector<std::pair<MessageEntry, EntityId>>* getEntityMessageInbox(int messageType);

		void setName(const String& name);
		const String& getName() const;
		const UUIDv4& getUUID() const;

		void generateMemoryReport() const;

		uint32_t getFamilyRevision() const;
		uint32_t getFrameNumber() const;

		void setVisiblePartitionIds(Vector<WorldPartitionId> partitionIds);
		const Vector<WorldPartitionId>& getVisiblePartitionIds() const;
		void updateAllVisiblePartitions();

	private:
		std::shared_ptr<MappedPool<Entity*>> entityMap;
		std::shared_ptr<MaskStorage> maskStorage;
		bool entityDirty = false;
		bool entityReloaded = false;
		bool editor = false;
		bool devMode = false;
		bool terminating = false;
		bool headless = false;
		bool background = false;
		bool canDeleteEntities = true;
		uint32_t frameNumber = 0;
		float transform2DAnisotropy = 1.0f;
		IWorldNetworkInterface* networkInterface = nullptr;

		const HalleyAPI& api;
		Resources& resources;
		std::array<Vector<std::unique_ptr<System>>, static_cast<int>(TimeLine::NUMBER_OF_TIMELINES)> systems;
		std::shared_ptr<WorldReflection> reflection;
		
		Vector<Entity*> entities;
		Vector<Entity*> entitiesPendingCreation;
		HashMap<UUIDv4, Entity*> uuidMap;

		Vector<std::unique_ptr<Family>> families;
		HashMap<FamilyMaskType, Vector<Family*>> familyCache;

		std::shared_ptr<ComponentDeleterTable> componentDeleterTable;
		std::shared_ptr<TypedPool<Entity>> entityPool;
		Vector<int> alwaysEnabledComponents;

		std::array<std::list<SystemMessageContext>, static_cast<int>(TimeLine::NUMBER_OF_TIMELINES)> pendingSystemMessages;
		
		HashMap<std::type_index, std::shared_ptr<Service>> services;
    	HashMap<std::type_index, ISystemInterface*> systemInterfaces;

		std::unique_ptr<TempMemoryPool> updateMemoryPool;
		std::unique_ptr<TempMemoryPool> renderMemoryPool;

		HashMap<int, Vector<std::pair<MessageEntry, EntityId>>> entityMessageInbox;

		String name;
		UUIDv4 uuid;

		uint32_t familyRevision = 0;

		Vector<WorldPartitionId> visiblePartitionIds;

		struct StagingWorldTag{};
		World(World& world, StagingWorldTag tag);

		void allocateEntity(Entity* entity);
		void updateEntities();
		void initSystems(gsl::span<const TimeLine> timelines);

		void doDestroyEntity(EntityId id);
		void doDestroyEntity(Entity* entity);
		void deleteEntity(Entity* entity);

		void updateSystems(TimeLine timeline, Time elapsed);
		void renderSystems(RenderContext& rc) const;

		NOINLINE Family& addFamily(std::unique_ptr<Family> family) noexcept;
		void onAddFamily(Family& family) noexcept;

		const Vector<Family*>& getFamiliesFor(const FamilyMaskType& mask);

		void processSystemMessages(TimeLine timeline);

		void updateVisiblePartition(Entity& entity);
	};
}
