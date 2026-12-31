// SPDX-FileCopyrightText: 2022 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2022 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2023 Jonah Brüchert <jbb@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "OmemoController.h"

// Kaidan
#include "Algorithms.h"
#include "FutureUtils.h"

OmemoController::OmemoController(EncryptionController *encryptionController, QXmpp::OmemoManager *manager, QObject *parent)
    : QObject(parent)
    , m_encryptionController(encryptionController)
    , m_manager(manager)
    , m_ownKeyIdNotifier(m_manager->ownFingerprint().addNotifier([encryptionController] {
        Q_EMIT encryptionController->ownDeviceChanged();
    }))
{
    connect(m_manager, &QXmpp::OmemoManager::errorOccurred, this, [](const QXmppError &error) {
        qWarning() << "OMEMO error:" << error.description;
    });
}

QList<QXmpp::Omemo::DeviceWatch> OmemoController::watchDevices(const QList<QString> &jids)
{
    return transform(jids, [this](const QString &jid) {
        if (const auto parsedJid = QXmpp::Jid::fromString(jid)) {
            return m_manager->watchDevices(*parsedJid);
        }
        qWarning() << "Could not watch the OMEMO devices of the invalid JID" << jid;
        return QXmpp::Omemo::DeviceWatch();
    });
}

EncryptionController::OwnDevice OmemoController::ownDevice()
{
    return {m_manager->effectiveDeviceLabel(), QString::fromLatin1(m_manager->ownFingerprint().value().toHex())};
}

void OmemoController::removeContactDevices(const QString &jid)
{
    if (const auto parsedJid = QXmpp::Jid::fromString(jid)) {
        m_manager->removeContactDevices(*parsedJid);
    }
}

bool OmemoController::isAuthenticationUri(const QXmppUri &uri)
{
    return QXmpp::OmemoManager::isAuthenticationUri(uri);
}

void OmemoController::authenticateKeys(const QXmppUri &uri)
{
    m_manager->authenticate(uri);
}

void OmemoController::authenticateKey(const QString &jid, const QByteArray &keyId)
{
    if (const auto parsedJid = QXmpp::Jid::fromString(jid)) {
        m_manager->authenticate(*parsedJid, {keyId});
    }
}

QXmppTask<int> OmemoController::replaceSessions(const QString &jid)
{
    const auto parsedJid = QXmpp::Jid::fromString(jid);
    return parsedJid ? m_manager->replaceSessions(*parsedJid) : makeReadyTask(0);
}

QFuture<void> OmemoController::reset()
{
    return m_manager->resetOwnDevice().toFuture(this);
}

QFuture<void> OmemoController::resetLocally()
{
    return m_manager->resetOwnDeviceLocally().toFuture(this);
}

#include "moc_OmemoController.cpp"
