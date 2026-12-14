// SPDX-FileCopyrightText: 2017 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2020 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2020 Yury Gubich <blue@macaw.me>
// SPDX-FileCopyrightText: 2020 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2020 Nicolas Fella <nicolas.fella@gmx.de>
// SPDX-FileCopyrightText: 2024 Filipe Azevedo <pasnox@gmail.com>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ClientController.h"

// Qt
#include <QGuiApplication>
#include <QNetworkAccessManager>
// QXmpp
#include <QXmppAccountMigrationManager.h>
#include <QXmppAtmManager.h>
#include <QXmppAuthenticationError.h>
#include <QXmppBlockingManager.h>
#include <QXmppCallManager.h>
#include <QXmppCarbonManagerV2.h>
#include <QXmppContactAddresses.h>
#include <QXmppCredentials.h>
#include <QXmppDiscoveryManager.h>
#include <QXmppEncryptedFileSharingProvider.h>
#include <QXmppEntityTimeManager.h>
#include <QXmppFileSharingManager.h>
#include <QXmppHttpFileSharingProvider.h>
#include <QXmppHttpUploadManager.h>
#include <QXmppJingleMessageInitiationManager.h>
#include <QXmppMamManager.h>
#include <QXmppMixManager.h>
#include <QXmppMovedManager.h>
#include <QXmppMucManagerV2.h>
#include <QXmppNetworkMonitor.h>
#include <QXmppOmemoManager.h>
#include <QXmppPepBookmarkManager.h>
#include <QXmppPubSubBaseItem.h>
#include <QXmppPubSubManager.h>
#include <QXmppRegistrationManager.h>
#include <QXmppRosterManager.h>
#include <QXmppSasl2UserAgent.h>
#include <QXmppStreamError.h>
#include <QXmppUri.h>
#include <QXmppUtils.h>
#include <QXmppVCardManager.h>
#include <QXmppVersionManager.h>
// Kaidan
#include "Account.h"
#include "Globals.h"
#include "KaidanCoreLog.h"
#include "MediaUtils.h"
#include "MessageController.h"
#include "OmemoDb.h"
#include "PresenceCache.h"
#include "RegistrationController.h"
#include "RosterStorage.h"
#include "TrustDb.h"

ClientController::ClientController(AccountSettings *accountSettings, QObject *parent)
    : QObject(parent)
    , m_accountSettings(accountSettings)
    , m_networkAccessManager(new QNetworkAccessManager(this))
    , m_client([this]() {
        auto *client = new QXmppClient(QXmppClient::NoExtensions, this);

        client->addNewExtension<QXmppCarbonManagerV2>();
        client->addNewExtension<QXmppEntityTimeManager>();
        client->addNewExtension<QXmppNetworkMonitor>();
        client->addNewExtension<QXmppPubSubManager>();

        return client;
    }())
    , m_accountMigrationManager(m_client->addNewExtension<QXmppAccountMigrationManager>())
    , m_atmManager(m_client->addNewExtension<QXmppAtmManager>(new TrustDb(m_accountSettings, this)))
    , m_blockingManager(m_client->addNewExtension<QXmppBlockingManager>())
    , m_bookmarkManager(m_client->addNewExtension<QXmppPepBookmarkManager>())
    , m_callManager(m_client->addNewExtension<QXmppCallManager>())
    , m_discoveryManager(m_client->addNewExtension<QXmppDiscoveryManager>())
    , m_fileSharingManager([this]() {
        auto *fileSharingManager = m_client->addNewExtension<QXmppFileSharingManager>();
        fileSharingManager->setMetadataGenerator(MediaUtils::generateMetadata);
        return fileSharingManager;
    }())
    , m_jmiManager(m_client->addNewExtension<QXmppJingleMessageInitiationManager>())
    , m_mamManager(m_client->addNewExtension<QXmppMamManager>())
    , m_messageReceiptManager(m_client->addNewExtension<QXmppMessageReceiptManager>())
    , m_rosterManager([this]() {
        auto *rosterManager = m_client->addNewExtension<QXmppRosterManager>(m_client);
        rosterManager->setStorage(std::make_unique<RosterStorage>(m_accountSettings));
        return rosterManager;
    }())
    , m_mixManager(m_client->addNewExtension<QXmppMixManager>())
    , m_movedManager(m_client->addNewExtension<QXmppMovedManager>())
    , m_mucManager(m_client->addNewExtension<QXmppMucManagerV2>())
    , m_omemoManager(m_client->addNewExtension<QXmpp::OmemoManager>(std::make_shared<OmemoDb>(m_accountSettings)))
    , m_registrationManager(m_client->addNewExtension<QXmppRegistrationManager>())
    , m_uploadManager(m_client->addNewExtension<QXmppHttpUploadManager>(m_networkAccessManager))
    , m_vCardManager(m_client->addNewExtension<QXmppVCardManager>())
    , m_versionManager(m_client->addNewExtension<QXmppVersionManager>())
    , m_httpProvider([this]() {
        auto httpProvider = std::make_shared<QXmppHttpFileSharingProvider>(m_uploadManager, m_networkAccessManager);
        m_fileSharingManager->registerProvider(httpProvider);
        return httpProvider;
    }())
    , m_encryptedProvider([this]() {
        auto encryptedProvider = std::make_shared<QXmppEncryptedFileSharingProvider>(m_fileSharingManager, m_httpProvider);
        m_fileSharingManager->registerProvider(encryptedProvider);
        return encryptedProvider;
    }())
{
#if defined Q_OS_ANDROID
    // For systems such as Android, the type is determined by Kaidan's build.
    const auto identityType = QXmpp::Disco::Type::Phone;
#else
    // For systems such as Plasma Mobile, the type is not determined by Kaidan's build.
    const auto identityType = qEnvironmentVariableIsEmpty("QT_QUICK_CONTROLS_MOBILE") ? QXmpp::Disco::Type::Pc : QXmpp::Disco::Type::Phone;
#endif
    m_discoveryManager->setIdentities({QXmppDiscoIdentity(QXmpp::Disco::Category::Client, identityType, QStringLiteral(APPLICATION_DISPLAY_NAME))});

    m_serverInfoWatch = m_discoveryManager->watchServerInfo();
    m_serverInfoNotifier = m_serverInfoWatch.info().addNotifier([this] {
        handleServerInfo();
    });

    connect(m_client, &QXmppClient::connected, this, &ClientController::onConnected);
    connect(m_client, &QXmppClient::disconnected, this, &ClientController::onDisconnected);

    connect(m_client, &QXmppClient::stateChanged, this, &ClientController::onConnectionStateChanged);
    connect(m_client, &QXmppClient::errorOccurred, this, &ClientController::onConnectionError);

    connect(m_client, &QXmppClient::credentialsChanged, this, [this]() {
        m_accountSettings->setCredentials(m_client->configuration().credentials());
    });

    // Reduce the network traffic when the application window is not active.
    connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
        if (state == Qt::ApplicationActive) {
            m_client->setActive(true);
        } else {
            m_client->setActive(false);
        }
    });
}

void ClientController::initialize(MessageController *messageController, RegistrationController *registrationController, PresenceCache *presenceCache)
{
    m_messageController = messageController;
    m_registrationController = registrationController;
    m_presenceCache = presenceCache;

    connect(m_client, &QXmppClient::presenceReceived, m_presenceCache, &PresenceCache::updatePresence);
    connect(m_client, &QXmppClient::disconnected, m_presenceCache, &PresenceCache::clear);
}

void ClientController::logIn()
{
    if (m_accountSettings->password().isEmpty() && m_accountSettings->credentials() == QXmppCredentials()) {
        Q_EMIT connectionErrorChanged(ClientController::AuthenticationFailed);
        return;
    }

    QXmppConfiguration config;
    config.setCredentials(m_accountSettings->credentials());
    config.setPassword(m_accountSettings->password());
    config.setSasl2UserAgent(m_accountSettings->userAgent());
    config.setAutoAcceptSubscriptions(false);

    // Servers using LDAP need SASL PLAIN authentication.
    if (m_accountSettings->plainAuthAllowed()) {
        config.setDisabledSaslMechanisms({});
    }

    connectToServer(std::move(config));
}

void ClientController::connectToServer(QXmppConfiguration config)
{
    switch (m_client->state()) {
    case QXmppClient::ConnectingState:
        qCDebug(KAIDAN_CORE_LOG) << "Tried to connect even if already connecting! Nothing is done.";
        break;
    case QXmppClient::ConnectedState:
        qCDebug(KAIDAN_CORE_LOG) << "Tried to connect even if already connected! Disconnecting first and connecting afterwards.";
        m_isReconnecting = true;
        m_configToBeUsedOnNextConnect = config;
        logOut();
        break;
    case QXmppClient::DisconnectedState:
        config.setJid(m_accountSettings->jid());
        config.setStreamSecurityMode(m_accountSettings->tlsRequirement());
        config.setIgnoreSslErrors(m_accountSettings->tlsErrorsIgnored());

        if (!m_accountSettings->host().isEmpty()) {
            config.setHost(m_accountSettings->host());
        }

        if (m_accountSettings->port() != AUTO_DETECT_PORT) {
            config.setPort(m_accountSettings->port());

            // Set the JID's domain part as the host if no custom host is set.
            if (m_accountSettings->host().isEmpty()) {
                config.setHost(QXmppUtils::jidToDomain(m_accountSettings->jid()));
            }
        }

        // The connection data of a new account may be wrong (e.g., a mistyped domain), which must
        // not result in endless connection attempts. Automatic reconnection is enabled for such
        // an account after its first successful login.
        config.setAutoReconnectionEnabled(m_accountSettings->initialized());

        m_client->connectToServer(config);
    }
}

void ClientController::logOut(bool isApplicationBeingClosed)
{
    switch (m_client->state()) {
    case QXmppClient::DisconnectedState:
        // The client may be waiting for its next reconnection attempt.
        m_client->disconnectFromServer();
        break;
    case QXmppClient::ConnectingState:
        // Abort an ongoing registration if the application is being closed.
        // Otherwise, wait for the client to connect in order to disconnect appropriately.
        if (isApplicationBeingClosed) {
            if (m_registrationController->registerOnConnectEnabled()) {
                m_client->disconnectFromServer();
            }
        } else {
            qCDebug(KAIDAN_CORE_LOG) << "Tried to disconnect even if still connecting! Waiting for connecting to succeed and disconnect afterwards.";
            m_isDisconnecting = true;
        }

        break;
    case QXmppClient::ConnectedState:
        m_client->disconnectFromServer();
    }
}

void ClientController::handleServerInfo()
{
    const auto info = m_serverInfoWatch.info().value();

    // Keep the last known addresses if the server's information could not be retrieved.
    if (!info) {
        return;
    }

    if (auto contactAddresses = info->dataForm<QXmppContactAddresses>()) {
        QList<QString> chatSupportAddresses;
        QList<QString> groupChatSupportAddresses;

        for (const auto &supportAddress : contactAddresses->supportAddresses()) {
            const auto uriParsingResult = QXmppUri::fromString(supportAddress);

            if (const auto *uri = std::get_if<QXmppUri>(&uriParsingResult)) {
                if (!uri->query().has_value()) {
                    chatSupportAddresses.append(uri->jid());
                } else if (uri->query().type() == typeid(QXmpp::Uri::Join)) {
                    groupChatSupportAddresses.append(uri->jid());
                }
            }
        }

        m_accountSettings->setChatSupportAddresses(chatSupportAddresses);
        m_accountSettings->setGroupChatSupportAddresses(groupChatSupportAddresses);
    }
}

QXmppTask<void> ClientController::onConnected()
{
    qCDebug(KAIDAN_CORE_LOG) << "Connected to server";

    // If there was an error before, notify about its absence.
    Q_EMIT connectionErrorChanged(ClientController::NoError);

    if (m_registrationController->handleConnected()) {
        co_return;
    }

    // If the client was connecting during a disconnection attempt, disconnect it now.
    if (m_isDisconnecting) {
        m_isDisconnecting = false;
        logOut();
        co_return;
    }
    // Store the valid connection data and other temporary data such as the name.
    m_accountSettings->storeTemporaryData();

    // The support addresses are reset when the account is disabled.
    // The watch does not notify if the server's information did not change in the meantime.
    handleServerInfo();

    // Enable auto reconnection so that the client is always trying to reconnect
    // automatically in case of a connection outage.
    m_client->configuration().setAutoReconnectionEnabled(true);

    // Sending pending messages requires knowing whether files can be uploaded.
    // Only one coroutine waits for that, even if the client reconnects in the meantime.
    if (std::exchange(m_waitingToSendPendingData, true)) {
        co_return;
    }

    co_await m_uploadManager->watchServices().resolve().withContext(this);
    m_waitingToSendPendingData = false;

    if (m_client->isConnected()) {
        m_messageController->sendPendingData();
    }
}

void ClientController::onDisconnected()
{
    qCDebug(KAIDAN_CORE_LOG) << "Disconnected from server";

    if (m_isReconnecting) {
        m_isReconnecting = false;
        connectToServer(m_configToBeUsedOnNextConnect);
        m_configToBeUsedOnNextConnect = {};
        return;
    }

    m_registrationController->handleDisconnected();
}

void ClientController::onConnectionStateChanged(QXmppClient::State connectionState)
{
    Q_EMIT connectionStateChanged(Enums::ConnectionState(connectionState));
}

void ClientController::onConnectionError(const QXmppError &error)
{
    qCDebug(KAIDAN_CORE_LOG) << "Connection error:" << error.description;

    // The attempt that a logout was waiting for failed, so prevent further attempts.
    if (m_isDisconnecting) {
        m_isDisconnecting = false;
        m_client->disconnectFromServer();
    }

    if (const auto socketError = error.value<QAbstractSocket::SocketError>()) {
        switch (*socketError) {
        case QAbstractSocket::ConnectionRefusedError:
        case QAbstractSocket::RemoteHostClosedError:
            Q_EMIT connectionErrorChanged(ClientController::ConnectionRefused);
            break;
        case QAbstractSocket::HostNotFoundError:
            Q_EMIT connectionErrorChanged(ClientController::DnsError);
            break;
        case QAbstractSocket::SocketAccessError:
            Q_EMIT connectionErrorChanged(ClientController::NoNetworkPermission);
            break;
        case QAbstractSocket::SocketTimeoutError:
            Q_EMIT connectionErrorChanged(ClientController::KeepAliveError);
            break;
        case QAbstractSocket::SslHandshakeFailedError:
        case QAbstractSocket::SslInternalError:
            Q_EMIT connectionErrorChanged(ClientController::TlsFailed);
            break;
        default:
            Q_EMIT connectionErrorChanged(ClientController::NotConnected);
        }
        return;
    } else if (error.holdsType<QXmpp::TimeoutError>()) {
        Q_EMIT connectionErrorChanged(ClientController::KeepAliveError);
        return;
    } else if (error.holdsType<QXmpp::StreamError>()) {
        Q_EMIT connectionErrorChanged(ClientController::NotConnected);
        return;
    } else if (const auto authenticationError = error.value<QXmpp::AuthenticationError>()) {
        const auto type = authenticationError->type;
        const auto text = authenticationError->text;

        // Some servers require new users to confirm their account creation via instructions within
        // an email message sent by the server to the user after a successful registration.
        // That usually involves opening a URL.
        // Afterwards, the account is activated and the user can log in.
        if ((type == QXmpp::AuthenticationError::AccountDisabled || type == QXmpp::AuthenticationError::NotAuthorized)
            && text.contains(QStringLiteral("activat")) && text.contains(QStringLiteral("mail"))) {
            Q_EMIT connectionErrorChanged(ClientController::EmailConfirmationRequired);
            return;
        } else if (type == QXmpp::AuthenticationError::NotAuthorized) {
            m_accountSettings->setCredentials({});
            Q_EMIT connectionErrorChanged(ClientController::AuthenticationFailed);
            return;
        }
    }

    Q_EMIT connectionErrorChanged(ClientController::UnknownError);
}

#include "moc_ClientController.cpp"
