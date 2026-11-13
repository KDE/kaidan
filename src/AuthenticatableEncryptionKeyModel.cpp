// SPDX-FileCopyrightText: 2024 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "AuthenticatableEncryptionKeyModel.h"

// Kaidan
#include "Algorithms.h"
#include "EncryptionController.h"

AuthenticatableEncryptionKeyModel::AuthenticatableEncryptionKeyModel(QObject *parent)
    : EncryptionKeyModel(parent)
{
}

AuthenticatableEncryptionKeyModel::~AuthenticatableEncryptionKeyModel()
{
}

const QString &AuthenticatableEncryptionKeyModel::chatJid() const
{
    return m_chatJid;
}

void AuthenticatableEncryptionKeyModel::setChatJid(const QString &newChatJid)
{
    if (m_chatJid != newChatJid) {
        m_chatJid = newChatJid;
        Q_EMIT chatJidChanged();

        setUp();
    }
}

void AuthenticatableEncryptionKeyModel::setUp()
{
    // Avoid setup when EncryptionKeyModel::setAccountJid() or EncryptionKeyModel::setEncryptionController() are called before setChatJid() is called
    // once.
    if (!accountJid().isEmpty() && !m_chatJid.isEmpty() && encryptionController()) {
        watchDevices(m_chatJid);
    }
}

void AuthenticatableEncryptionKeyModel::updateKeys()
{
    // Devices using only OMEMO 0 are included: Their keys cannot be authenticated via trust
    // messages, which exist only for OMEMO 2, but via QR codes (e.g., of Conversations) and by
    // entering their key IDs.
    setKeys(transformFilter<QList<Key>>(devices(), [this](const QXmpp::Omemo::Device &device) -> std::optional<Key> {
        if (device.isAuthenticatable()) {
            return key(device);
        }

        return {};
    }));
}

#include "moc_AuthenticatableEncryptionKeyModel.cpp"
