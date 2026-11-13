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

QList<QXmpp::Omemo::DeviceWatch> EncryptionController::watchDevices(const QList<QString> &jids)
{
    return m_omemoController->watchDevices(jids);
}

EncryptionController::OwnDevice EncryptionController::ownDevice()
{
    return m_omemoController->ownDevice();
}

QXmppTask<bool> EncryptionController::hasUsableDevices(const QList<QString> &jids)
{
    return m_omemoController->hasUsableDevices(jids);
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
