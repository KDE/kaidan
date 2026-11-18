// SPDX-FileCopyrightText: 2024 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EncryptionController.h"

// Kaidan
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

QXmppTask<bool> EncryptionController::hasUsableDevices(const QList<QString> &jids, RosterItem::EncryptionRule rule)
{
    switch (rule) {
    case RosterItem::EncryptionRule::Omemo2:
        co_return co_await m_omemoController->hasUsableDevices(jids, false).withContext(this);
    case RosterItem::EncryptionRule::Omemo2AndOmemo0:
        co_return co_await m_omemoController->hasUsableDevices(jids, true).withContext(this);
    case RosterItem::EncryptionRule::Account:
        Q_ASSERT_X(false, Q_FUNC_INFO, "The account rule must be applied");
        [[fallthrough]];
    case RosterItem::EncryptionRule::NoEncryption:
        break;
    }
    co_return false;
}

void EncryptionController::removeContactDevices(const QString &jid)
{
    m_omemoController->removeContactDevices(jid);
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
