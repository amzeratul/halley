#pragma once

#include <cstdint>

#include "halley/data_structures/config_node.h"
#include "halley/entity/entity.h"
#include "halley/entity/system_message.h"
#include "halley/maths/uuid.h"

namespace Halley {
    using EntityNetworkId = uint16_t;

    enum class EntityNetworkHeaderType : uint8_t {
        Create,
        Update,
        Destroy,
    	ReadyToStart,
    	EntityMsg,
    	SystemMsg,
    	SystemMsgResponse,
    	KeepAlive,
        JoinWorld,
        GetLobbyInfo,
        UpdateLobbyInfo,
        SetLobbyInfo,
        TerminateSession
    };

    class IEntityNetworkMessage {
    public:
        virtual ~IEntityNetworkMessage() = default;
        virtual EntityNetworkHeaderType getType() const = 0;
        virtual void serialize(Serializer& s) const = 0;
    	virtual void deserialize(Deserializer& s) = 0;
        virtual bool needsWorld() const = 0;
    };

	class EntityNetworkMessageCreate final : public IEntityNetworkMessage {
	public:
        EntityNetworkId entityId;
        Bytes bytes;
		WorldPartitionId worldPartition;
		bool assignNetworkIdOnly;

        EntityNetworkMessageCreate() = default;
		EntityNetworkMessageCreate(EntityNetworkId id, Bytes bytes, WorldPartitionId worldPartition, bool assignNetworkIdOnly) : entityId(id), bytes(std::move(bytes)), worldPartition(worldPartition), assignNetworkIdOnly(assignNetworkIdOnly) {}

        EntityNetworkHeaderType getType() const override { return EntityNetworkHeaderType::Create; }
        bool needsWorld() const override { return true; }

        void serialize(Serializer& s) const override;
        void deserialize(Deserializer& s) override;
	};

	class EntityNetworkMessageUpdate final : public IEntityNetworkMessage {
	public:
        EntityNetworkId entityId;
        Bytes bytes;
        bool fastSerialize = false;
		bool forAuthorityOnly = false;
		int32_t timestamp;

        EntityNetworkMessageUpdate() = default;
		EntityNetworkMessageUpdate(EntityNetworkId id, Bytes bytes, bool fastSerialize, bool forAuthorityOnly, int32_t timestamp);

		EntityNetworkHeaderType getType() const override { return EntityNetworkHeaderType::Update; }
        bool needsWorld() const override { return true; }

		void serialize(Serializer& s) const override;
        void deserialize(Deserializer& s) override;
	};

	class EntityNetworkMessageDestroy final : public IEntityNetworkMessage {
	public:
        EntityNetworkId entityId;

        EntityNetworkMessageDestroy() = default;
		EntityNetworkMessageDestroy(EntityNetworkId id) : entityId(id) {}

		EntityNetworkHeaderType getType() const override { return EntityNetworkHeaderType::Destroy; }
        bool needsWorld() const override { return true; }

		void serialize(Serializer& s) const override;
        void deserialize(Deserializer& s) override;
	};

	class EntityNetworkMessageReadyToStart final : public IEntityNetworkMessage {
	public:
        EntityNetworkHeaderType getType() const override { return EntityNetworkHeaderType::ReadyToStart; }
        bool needsWorld() const override { return false; }

		void serialize(Serializer& s) const override;
        void deserialize(Deserializer& s) override;
	};

	class EntityNetworkMessageTerminateSession final : public IEntityNetworkMessage {
	public:
        EntityNetworkHeaderType getType() const override { return EntityNetworkHeaderType::TerminateSession; }
        bool needsWorld() const override { return false; }

		void serialize(Serializer& s) const override;
        void deserialize(Deserializer& s) override;
	};

	class EntityNetworkMessageEntityMsg final : public IEntityNetworkMessage {
	public:
        UUIDv4 entityUUID;
        int messageType = 0;
        Bytes messageData;

		EntityNetworkMessageEntityMsg() = default;
		EntityNetworkMessageEntityMsg(UUIDv4 entityUUID, int messageType, Bytes messageData) : entityUUID(entityUUID), messageType(messageType), messageData(std::move(messageData)) {}
		
		EntityNetworkHeaderType getType() const override { return EntityNetworkHeaderType::EntityMsg; }
        bool needsWorld() const override { return true; }

		void serialize(Serializer& s) const override;
        void deserialize(Deserializer& s) override;
	};

	class EntityNetworkMessageSystemMsg final : public IEntityNetworkMessage {
	public:
        int messageType = 0;
        uint32_t msgId = 0;
        bool wantsResponse = false;
        String targetSystem;
        SystemMessageDestination destination;
        Bytes messageData;

		EntityNetworkMessageSystemMsg() = default;
		EntityNetworkMessageSystemMsg(int messageType, uint32_t msgId, bool wantsResponse, String targetSystem, SystemMessageDestination destination, Bytes messageData)
			: messageType(messageType)
			, msgId(msgId)
			, wantsResponse(wantsResponse)
			, targetSystem(std::move(targetSystem))
			, destination(destination)
			, messageData(std::move(messageData))
		{}
		
		EntityNetworkHeaderType getType() const override { return EntityNetworkHeaderType::SystemMsg; }
        bool needsWorld() const override { return true; }

		void serialize(Serializer& s) const override;
        void deserialize(Deserializer& s) override;
	};

	class EntityNetworkMessageSystemMsgResponse final : public IEntityNetworkMessage {
	public:
        int messageType = 0;
        uint32_t msgId = 0;
        Bytes responseData;

		EntityNetworkMessageSystemMsgResponse() = default;
		EntityNetworkMessageSystemMsgResponse(int messageType, uint32_t msgId, Bytes responseData) : messageType(messageType), msgId(msgId), responseData(std::move(responseData)) {}
		
		EntityNetworkHeaderType getType() const override { return EntityNetworkHeaderType::SystemMsgResponse; }
        bool needsWorld() const override { return true; }

		void serialize(Serializer& s) const override;
        void deserialize(Deserializer& s) override;
	};

	class EntityNetworkMessageKeepAlive final : public IEntityNetworkMessage {
	public:
        EntityNetworkMessageKeepAlive() = default;

		EntityNetworkHeaderType getType() const override { return EntityNetworkHeaderType::KeepAlive; }
        bool needsWorld() const override { return false; }

		void serialize(Serializer& s) const override;
        void deserialize(Deserializer& s) override;
    };

    class EntityNetworkMessageJoinWorld final : public IEntityNetworkMessage {
    public:
        EntityNetworkMessageJoinWorld() = default;

        EntityNetworkHeaderType getType() const override { return EntityNetworkHeaderType::JoinWorld; }
        bool needsWorld() const override { return false; }

    	void serialize(Serializer& s) const override;
        void deserialize(Deserializer& s) override;
    };

    class EntityNetworkMessageGetLobbyInfo final : public IEntityNetworkMessage {
    public:
        EntityNetworkMessageGetLobbyInfo() = default;

        EntityNetworkHeaderType getType() const override { return EntityNetworkHeaderType::GetLobbyInfo; }
        bool needsWorld() const override { return false; }

    	void serialize(Serializer& s) const override;
        void deserialize(Deserializer& s) override;
    };

    class EntityNetworkMessageUpdateLobbyInfo final : public IEntityNetworkMessage {
    public:
        ConfigNode lobbyInfo;

        EntityNetworkMessageUpdateLobbyInfo() = default;
        EntityNetworkMessageUpdateLobbyInfo(ConfigNode info);

        EntityNetworkHeaderType getType() const override { return EntityNetworkHeaderType::UpdateLobbyInfo; }
        bool needsWorld() const override { return false; }

        void serialize(Serializer& s) const override;
        void deserialize(Deserializer& s) override;
    };

    class EntityNetworkMessageSetLobbyInfo final : public IEntityNetworkMessage {
    public:
        ConfigNode lobbyInfo;

        EntityNetworkMessageSetLobbyInfo() = default;
        EntityNetworkMessageSetLobbyInfo(ConfigNode lobbyInfo);

        EntityNetworkHeaderType getType() const override { return EntityNetworkHeaderType::SetLobbyInfo; }
        bool needsWorld() const override { return false; }

    	void serialize(Serializer& s) const override;
        void deserialize(Deserializer& s) override;
    };
    
    class EntityNetworkMessage {
    public:
        EntityNetworkMessage() = default;
        explicit EntityNetworkMessage(std::unique_ptr<IEntityNetworkMessage> msg);

    	template <typename T>
        EntityNetworkMessage(T msg)
    	{
            static_assert(std::is_base_of_v<IEntityNetworkMessage, T>);
            setMessage(std::make_unique<T>(std::move(msg)));
    	}

        void setMessage(std::unique_ptr<IEntityNetworkMessage> msg);
        EntityNetworkHeaderType getType() const { return message->getType(); }

    	template <typename T>
        T& getMessage() const
        {
            return dynamic_cast<T&>(*message);
        }

        bool needsWorld() const;

        void serialize(Serializer& s) const;
        void deserialize(Deserializer& s);

    private:
        std::unique_ptr<IEntityNetworkMessage> message;
    };
}
