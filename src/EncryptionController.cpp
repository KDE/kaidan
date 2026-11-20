// SPDX-FileCopyrightText: 2024 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EncryptionController.h"

// QXmpp
#include <QXmppUri.h>
// Kaidan
#include "InputValidator.h"
#include "OmemoController.h"

EncryptionController::EncryptionController(QXmpp::OmemoManager *omemoManager, QObject *parent)
    : QObject(parent)
    , m_omemoController(new OmemoController(this, omemoManager, this))
{
}

QString EncryptionController::encryption(RosterItem::EncryptionRule rule)
{
    switch (rule) {
    case RosterItem::EncryptionRule::Omemo2:
        return QXmpp::E2ee::Omemo2.toString();
    case RosterItem::EncryptionRule::Omemo2AndOmemo0:
        return QXmpp::Omemo::Automatic.toString();
    case RosterItem::EncryptionRule::Account:
        Q_ASSERT_X(false, Q_FUNC_INFO, "The account rule must be applied");
        [[fallthrough]];
    case RosterItem::EncryptionRule::NoEncryption:
        break;
    }
    return {};
}

QList<QXmpp::Omemo::DeviceWatch> EncryptionController::watchDevices(const QList<QString> &jids)
{
    return m_omemoController->watchDevices(jids);
}

EncryptionController::OwnDevice EncryptionController::ownDevice()
{
    return m_omemoController->ownDevice();
}

void EncryptionController::removeContactDevices(const QString &jid)
{
    m_omemoController->removeContactDevices(jid);
}

EncryptionController::TrustDecisionWithUriResult EncryptionController::makeTrustDecisionsWithUri(const QString &uriString, const QString &expectedJid)
{
    const auto uriParsingResult = QXmppUri::fromString(uriString);
    if (!std::holds_alternative<QXmppUri>(uriParsingResult)) {
        return TrustDecisionWithUriResult::InvalidUri;
    }

    const auto &uri = std::get<QXmppUri>(uriParsingResult);
    const auto jid = uri.jid();

    if (!m_omemoController->isAuthenticationUri(uri) || !InputValidator::isValid(jid, InputValidator::Pattern::Jid)) {
        return TrustDecisionWithUriResult::InvalidUri;
    }

    if (!expectedJid.isEmpty() && jid != expectedJid) {
        return TrustDecisionWithUriResult::JidUnexpected;
    }

    m_omemoController->authenticateKeys(uri);
    return TrustDecisionWithUriResult::MakingTrustDecisions;
}

void EncryptionController::authenticateKey(const QString &jid, const QString &keyId)
{
    m_omemoController->authenticateKey(jid, QByteArray::fromHex(keyId.toLatin1()));
}

QFuture<void> EncryptionController::reset()
{
    return m_omemoController->reset();
}

QFuture<void> EncryptionController::resetLocally()
{
    return m_omemoController->resetLocally();
}

#include "moc_EncryptionController.cpp"
