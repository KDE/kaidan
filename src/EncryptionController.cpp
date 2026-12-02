// SPDX-FileCopyrightText: 2024 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EncryptionController.h"

// QXmpp
#include <QXmppUri.h>
// Kaidan
#include "InputValidator.h"
#include "MainController.h"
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

QMap<QString, QString> EncryptionController::undecryptableMessageSenders(const QString &chatJid) const
{
    return m_undecryptableMessageSenders.value(chatJid);
}

void EncryptionController::handleDecryption(const QString &chatJid, const QString &senderJid, const QString &senderName, bool decrypted)
{
    if (decrypted) {
        const auto senders = m_undecryptableMessageSenders.find(chatJid);

        if (senders == m_undecryptableMessageSenders.end() || !senders->remove(senderJid)) {
            return;
        }

        if (senders->isEmpty()) {
            m_undecryptableMessageSenders.erase(senders);
        }
    } else {
        auto &senders = m_undecryptableMessageSenders[chatJid];

        if (senders.contains(senderJid)) {
            return;
        }

        senders.insert(senderJid, senderName);
    }

    Q_EMIT undecryptableMessageSendersChanged(chatJid);
}

void EncryptionController::removeUndecryptableMessageSenders(const QString &chatJid)
{
    if (m_undecryptableMessageSenders.remove(chatJid)) {
        Q_EMIT undecryptableMessageSendersChanged(chatJid);
    }
}

void EncryptionController::repairEncryption(const QString &chatJid)
{
    const auto senderJids = m_undecryptableMessageSenders.value(chatJid).keys();
    removeUndecryptableMessageSenders(chatJid);

    struct Repair {
        qsizetype pendingSenderCount;
        int replacedSessionCount = 0;
    };
    auto repair = std::make_shared<Repair>(senderJids.size());

    for (const auto &senderJid : senderJids) {
        m_omemoController->replaceSessions(senderJid).then(this, [repair](int replacedSessionCount) {
            repair->replacedSessionCount += replacedSessionCount;

            // If further messages cannot be decrypted before the devices have responded, the chat
            // hint is shown again, but QXmpp does not replace their sessions again until then.
            if (--repair->pendingSenderCount == 0) {
                Q_EMIT MainController::instance()->passiveNotificationRequested(
                    repair->replacedSessionCount ? tr("Repairing the encryption") : tr("The encryption is already being repaired, waiting for a response"));
            }
        });
    }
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
