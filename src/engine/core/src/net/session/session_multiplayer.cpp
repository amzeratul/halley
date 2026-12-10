#include "halley/net/session/session_multiplayer.h"

#include "halley/api/halley_api.h"
#include "halley/api/platform_api.h"
#include "halley/entity/components/transform_2d_component.h"
#include "halley/net/entity/entity_network_session.h"
#include "halley/net/session/network_session.h"

using namespace Halley;

SessionMultiplayer::SessionMultiplayer(const HalleyAPI& api, Resources& resources, const ConnectionOptions& options, SessionSettings settings)
	: api(api)
	, options(options)
	, host(options.mode == Mode::Host)
{
	playerName = options.clientPlayerName.value_or(api.platform->getPlayerName());

	uint16_t port = api.platform->getPreferredLocalNetworkPort();

	if (port == 0) {
		port = host ? 6060 : 0;
	}

	service = api.platform->createNetworkService(port);

	if (!service) {
		service = api.network->createService(NetworkProtocol::UDP, port);
	}

	if (!service) {
		throw Exception("Unable to initialize multiplayer session: platform has no network service implementation.", 0);
	}

	service->setNetworkVersion(settings.networkVersion);
	
	session = std::make_shared<NetworkSession>(*service, settings.networkVersion, playerName);
	entitySession = std::make_unique<EntityNetworkSession>(session, resources, std::move(settings.ignoreComponents), this, host);
	setupDictionary(entitySession->getSerializationDictionary(), std::move(settings.serializationDict));
}

SessionMultiplayer::~SessionMultiplayer()
{
	if (joinLobbyInstance == this) {
		joinLobbyInstance = nullptr;
	}

    entitySession.reset();
    session.reset();
    service.reset();
}

bool SessionMultiplayer::isReadyToStart() const
{
	return service->isReady();
}

void SessionMultiplayer::start()
{
	startRequestPending = true;
	if (isReadyToStart()) {
		doStart();
	} else {
		Logger::logInfo("Waiting for service...");
		setState(SessionState::WaitingForService);
	}
}

void SessionMultiplayer::doStart()
{
	Logger::logInfo("SessionMultiplayer::doStart");

	startRequestPending = false;
	session->setServerSideDataHandler(this);
	session->setSharedDataHandler(this);

	if (options.mode == Mode::Host) {
		Logger::logDev("Starting multiplayer session as the host.");
		setState(SessionState::GameLobbyReady);
		session->host(options.maxPlayers);
		lobby = api.platform->makeMultiplayerLobby(session->getHostAddress());
	} else if (options.mode == Mode::Join && options.clientConnectTo) {
		Logger::logDev("Starting multiplayer session as a client, connecting to " + options.clientConnectTo.value());
		setState(SessionState::JoiningSession);
		session->join(options.clientConnectTo.value());
	} else if (options.mode == Mode::WaitForLobby) {
		Logger::logDev("Waiting for lobby callback...");
		setState(SessionState::WaitingForPlatformLobbyCallback);
		if (joinLobbyParameters) {
			// A callback is already pending.
			onJoinCallback();
		} else {
			joinLobbyInstance = this;
			api.platform->setJoinCallback(onPlatformJoinCallback);
			api.platform->setJoinErrorCallback(onPlatformJoinErrorCallback);
		}
	}

	onStarted();
}

bool SessionMultiplayer::isMultiplayer() const
{
	return true;
}

bool SessionMultiplayer::isHost() const
{
	return host;
}

bool SessionMultiplayer::hasLocalSave() const
{
	return host;
}

bool SessionMultiplayer::hasHostAuthority() const
{
	return host;
}

Vector<Rect4f> SessionMultiplayer::getRemoteViewPorts() const
{
	if (host) {
		const auto viewPorts = entitySession->getRemoteViewPorts();
		Vector<Rect4f> result;
		result.reserve(viewPorts.size());
		for (auto& v: viewPorts) {
			result.push_back(Rect4f(v));
		}
		return result;
	}
	return {};
}

size_t SessionMultiplayer::getNumberOfPlayers() const
{
	return session->getClientCount();
}

size_t SessionMultiplayer::getMaxNumberOfPlayers() const
{
	return options.maxPlayers;
}

uint8_t SessionMultiplayer::getMyClientId() const
{
	return session->getMyPeerId().value_or(0);
}

SharedData* SessionMultiplayer::tryGetMySharedData() const
{
	return session->tryGetMySharedData<SharedData>();
}

SessionState SessionMultiplayer::getState() const
{
	return curState;
}

bool SessionMultiplayer::hasGameStarted() const
{
	return entitySession->isGameStarted();
}

void SessionMultiplayer::reportInitialViewPort(Rect4f viewPort)
{
	if (curState == SessionState::WaitingForInitialViewport) {
		auto& sharedData = session->getMySharedData<EntityClientSharedData>();
		sharedData.viewRect = Rect4i(viewPort);
		sharedData.markModified();
		setState(SessionState::WaitingToStart);
	}
}

void SessionMultiplayer::startOrJoinGame()
{
	if (curState == SessionState::GameLobbyReady) {
		if (host) {
			if (!hasGameStarted()) {
				setState(SessionState::PlayingGame);
				entitySession->startGame();
			}
		} else {
			if (hasGameStarted()) {
				setState(SessionState::WaitingForInitialViewport);
				entitySession->joinGame();
			}
		}
	}
}

EntityNetworkSession* SessionMultiplayer::getEntityNetworkSession()
{
	return entitySession.get();
}

const EntityNetworkSession* SessionMultiplayer::getEntityNetworkSession() const
{
	return entitySession.get();
}

NetworkSession* SessionMultiplayer::getNetworkSession()
{
	return session.get();
}

ConnectionStatus SessionMultiplayer::getConnectionStatus() const
{
	return session->getStatus();
}

std::optional<NetworkConnectError> SessionMultiplayer::getConnectError() const
{
	return connectError;
}

const String& SessionMultiplayer::getPlayerName() const
{
	return playerName;
}

void SessionMultiplayer::setNetworkQuality(NetworkService::Quality level)
{
	service->setSimulateQualityLevel(level);
}

MultiplayerLobby* SessionMultiplayer::tryGetLobby() const
{
	return lobby.get();
}

SessionMultiplayer::HostStatus SessionMultiplayer::getHostStatus() const
{
	if (!host) {
		return HostStatus::NotHost;
	}
	
	if (hostOpen) {
		return HostStatus::Open;
	}
	
	const bool lobbyFailed = lobby && lobby->getStatus() == MultiplayerStatus::Error;
	if (lobbyFailed || session->getStatus() == ConnectionStatus::Closed) {
		return HostStatus::Failed;
	}
	
	return HostStatus::Starting;
}

MultiplayerLobbyError SessionMultiplayer::getHostError() const
{
	return lobby ? lobby->getError() : MultiplayerLobbyError::Unknown;
}

bool SessionMultiplayer::canInvite() const
{
	return lobby && session->getReservedSlotCount() < getMaxNumberOfPlayers();
}

void SessionMultiplayer::onStarted()
{
}

void SessionMultiplayer::onStartSession(NetworkSession::PeerId myPeerId)
{
	setState(SessionState::JoinedSession);
}

bool SessionMultiplayer::update(Time t)
{
	if (startRequestPending) {
		if (isReadyToStart()) {
			doStart();
		} else {
			return true;
		}
	}

	entitySession->update(0);
	entitySession->receiveUpdates();
	entitySession->sendUpdates();
	entitySession->update(t);
	
	if (host && lobby) {
		const size_t players = session->getReservedSlotCount();
		if (players != lastReportedPlayers) {
			lastReportedPlayers = players;
			lobby->setPlayerCount(static_cast<int>(players), options.maxPlayers);
		}
	}
	
	if (host && !hostOpen && curState != SessionState::WaitingForService) {
		const auto status = lobby ? lobby->getStatus() : MultiplayerStatus::Running;
		hostOpen = status != MultiplayerStatus::Initializing && status != MultiplayerStatus::Error;
	}
	
	if (!host && curState == SessionState::JoiningSession) {
		joiningTime += t;
		if (session->getStatus() == ConnectionStatus::Closed) {
			connectError = session->getLastConnectError();
			if (!connectError) {
				connectError = service->getLastConnectError();
			}
			Logger::logError("Failed to join multiplayer session: " + (connectError ? toString(*connectError) : String("connection closed")));
			setState(SessionState::JoinFailed);
		} else if (joiningTime > joinTimeout) {
			Logger::logError("Failed to join multiplayer session: timed out waiting for the host");
			setState(SessionState::JoinFailed);
			session->close();
		}
	}

	return session->getStatus() != ConnectionStatus::Closed;
}

void SessionMultiplayer::onRemoteEntityCreated(EntityRef entity, NetworkSession::PeerId peerId)
{
}

void SessionMultiplayer::setupInterpolators(DataInterpolatorSet& interpolatorSet, EntityRef entity, bool remote)
{
}

uint64_t SessionMultiplayer::getEntityViewMask(EntityRef entity, const Transform2DComponent* transform, const Vector<const EntityClientSharedData*>& peerViewClientData, uint64_t peerViewMask)
{
	uint64_t mask = peerViewMask;

	if (!transform) {
		return mask;
	}

	// Ignore view rect if send to host
	if (peerViewMask == 1) {
		return mask;
	}

	const auto position = Vector2i(transform->getGlobalPosition());

	uint8_t peerId = 0;
	for (uint64_t remain = mask; remain != 0; remain >>= 1, peerId++) {
		if (remain & 1) {
			const auto* clientData = peerViewClientData[peerId];

			// Don't send if reect not defined
			bool isInView = clientData->viewRect.has_value();

			// Send if inside an expanded rect
			isInView = isInView && clientData->viewRect->grow(256).contains(position);

			if (!isInView) {
				mask ^= 1ull << peerId;
			}
		}
	}

	return mask;
}

ConfigNode SessionMultiplayer::getLobbyInfo()
{
	return {};
}

bool SessionMultiplayer::setLobbyInfo(NetworkSession::PeerId fromPeerId, const ConfigNode& lobbyInfo)
{
	return false;
}

void SessionMultiplayer::onReceiveLobbyInfo(const ConfigNode& lobbyInfo)
{
}

void SessionMultiplayer::setState(SessionState state)
{
	auto oldState = curState;
	curState = state;
	Logger::logDev("Connection state: " + toString(oldState) + " -> " + toString(state));
}

bool SessionMultiplayer::setServerSideData(String uniqueKey, ConfigNode data)
{
	return false;
}

ConfigNode SessionMultiplayer::getServerSideData(String uniqueKey)
{
	return {};
}

std::unique_ptr<SharedData> SessionMultiplayer::makeSessionSharedData()
{
	return std::make_unique<EntitySessionSharedData>();
}

std::unique_ptr<SharedData> SessionMultiplayer::makePeerSharedData()
{
	return std::make_unique<EntityClientSharedData>();
}

void SessionMultiplayer::setupDictionary(SerializationDictionary& dict, std::shared_ptr<const ConfigFile> serializationDict)
{
	dict = SerializationDictionary(serializationDict->getRoot());
	//dict.setLogMissingStrings(true, 30, 100);
}

SessionMultiplayer* SessionMultiplayer::joinLobbyInstance = nullptr;
std::optional<PlatformJoinCallbackParameters> SessionMultiplayer::joinLobbyParameters;

void SessionMultiplayer::onJoinCallback()
{
	if (joinLobbyParameters && curState == SessionState::WaitingForPlatformLobbyCallback) {
		Logger::logDev("Starting multiplayer session as a client, connecting to " + joinLobbyParameters->param);
		setState(SessionState::JoiningSession);
		session->join(joinLobbyParameters->param);
		lobby = std::move(joinLobbyParameters->lobby);
		Logger::logDev("Got lobby: " + toString(!!lobby));
		api.platform->setJoinCallback({});
		api.platform->setJoinErrorCallback({});
		joinLobbyParameters.reset();
	} else {
		Logger::logError("Received platform join lobby callback at unexpected time.");
	}
}

void SessionMultiplayer::onPlatformJoinCallback(PlatformJoinCallbackParameters params)
{
	joinLobbyParameters = std::move(params);
	if (joinLobbyInstance != nullptr) {
		joinLobbyInstance->onJoinCallback();
	}
}

void SessionMultiplayer::onJoinErrorCallback()
{
	if (curState == SessionState::WaitingForPlatformLobbyCallback) {
		Logger::logDev("Joining multiplayer session as a client failed");
		setState(SessionState::PlatformLobbyCallbackFailed);
		api.platform->setJoinCallback({});
		api.platform->setJoinErrorCallback({});
		joinLobbyParameters.reset();
	} else {
		Logger::logError("Received platform join lobby error callback at unexpected time.");
	}
}

void SessionMultiplayer::onPlatformJoinErrorCallback()
{
	if (joinLobbyInstance != nullptr) {
		joinLobbyInstance->onJoinErrorCallback();
	}
}
