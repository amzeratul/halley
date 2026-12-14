#pragma once
#include <memory>
#include <functional>
#include <optional>
#include <halley/text/halleystring.h>
#include "iconnection.h"
#include "halley/data_structures/config_node.h"
#include "halley/time/halleytime.h"
#include "halley/text/string_converter.h"

namespace Halley
{
	enum class IPVersion
	{
		IPv4,
		IPv6
	};

	class INetworkServiceStatsListener {
	public:
		virtual ~INetworkServiceStatsListener() = default;
		virtual void onSendData(size_t size, size_t nPackets) = 0;
		virtual void onReceiveData(size_t size, size_t nPackets) = 0;

		virtual size_t getSentDataPerSecond() const = 0;
		virtual size_t getReceivedDataPerSecond() const = 0;
		virtual size_t getSentPacketsPerSecond() const = 0;
		virtual size_t getReceivedPacketsPerSecond() const = 0;
	};

	enum class NetworkConnectError : uint8_t {
		Unknown, 
		SessionFull,
		SessionNotFound,
		VersionTooLow,
		VersionTooHigh,
	};
	
	template<>
	struct EnumNames<NetworkConnectError> {
		constexpr auto operator()() const{
			return std::to_array({
				"unknown",
				"sessionFull",
				"sessionNotFound",
				"versionTooLow",
				"versionTooHigh",
			});
		}
	};

	class NetworkService : public INetworkServiceStatsListener
	{
	public:
		enum class Quality {
			Best,
			Average,
			Bad,
			VeryBad
		};
		
		class Acceptor {
		public:
			virtual ~Acceptor() = default;

			std::shared_ptr<IConnection> accept();
			void reject();
			void ensureChoiceMade();

		private:
			bool choiceMade = false;

			virtual std::shared_ptr<IConnection> doAccept() = 0;
			virtual void doReject() = 0;
		};

		using AcceptCallback = std::function<void(Acceptor&)>;
		
		virtual ~NetworkService() = default;

		virtual bool isReady();
		bool sessionServiceAvailable(); // Only relevant for platforms with explicit session services (PS, XBOX), can't host if it returns false
		virtual void update(Time t) {}

		virtual String startListening(AcceptCallback callback) = 0; // Returns the address that clients will use to connect to
        virtual void stopListening() = 0;

		virtual std::shared_ptr<IConnection> connect(const String& address) = 0;
		virtual void disconnect() {}

		[[nodiscard]] virtual Vector<ConfigNode> getAvailableLobbyInfos() const { return {}; }
		[[nodiscard]] virtual String getLobbyParameter(const ConfigNode& lobby, const String& key) const { return {}; } // lobby is one of the entries returned in the previous call

		[[nodiscard]] virtual std::optional<NetworkConnectError> getLastConnectError() const { return std::nullopt; }

		virtual void setSimulateQualityLevel(Quality quality) {}

		[[nodiscard]] virtual UniqueLock<Mutex> lock() { return UniqueLock<Mutex>(); }

		virtual void setNetworkVersion(uint32_t version) {}

    protected:
        static void sendHandshake(IConnection& connection);
        static void sendHandshakeAccept(IConnection& connection, short id);
        static bool isValidHandshake(gsl::span<const std::byte> data, short* connId);

        [[nodiscard]] short getFreeConnectionId() const;
        [[nodiscard]] virtual bool hasConnectionWithId(short connId) const { return true; }

		virtual bool platformHasSessionService()  const { return false; }
		virtual bool platformSessionServiceAvailable()  const { return true; }
	};

	template <>
	struct EnumNames<NetworkService::Quality> {
		constexpr auto operator()() const {
			return std::to_array({
				"best",
				"average",
				"bad",
				"veryBad"
			});
		}
	};

	class NetworkServiceWithStats : public NetworkService {
	public:
		virtual ~NetworkServiceWithStats() = default;

		void update(Time t) override;

		void onSendData(size_t size, size_t nPackets) override;
		void onReceiveData(size_t size, size_t nPackets) override;
		size_t getSentDataPerSecond() const override;
		size_t getReceivedDataPerSecond() const override;
		size_t getSentPacketsPerSecond() const override;
		size_t getReceivedPacketsPerSecond() const override;

	protected:
		size_t sentSize = 0;
		size_t receivedSize = 0;
		size_t sentPackets = 0;
		size_t receivedPackets = 0;

		virtual void onUpdateStats();
		virtual Time getStatUpdateInterval() const;

	private:
		Time statsTime = 0.0;
		size_t lastSentSize = 0;
		size_t lastReceivedSize = 0;
		size_t lastSentPackets = 0;
		size_t lastReceivedPackets = 0;
	};
}
