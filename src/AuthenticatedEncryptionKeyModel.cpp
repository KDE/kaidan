// SPDX-FileCopyrightText: 2024 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "AuthenticatedEncryptionKeyModel.h"

// Kaidan
#include "EncryptionController.h"

AuthenticatedEncryptionKeyModel::AuthenticatedEncryptionKeyModel(QObject *parent)
    : EncryptionKeyModel(parent)
{
}

AuthenticatedEncryptionKeyModel::~AuthenticatedEncryptionKeyModel()
{
}

void AuthenticatedEncryptionKeyModel::setUp()
{
    if (accountJid().isEmpty() || !encryptionController()) {
        return;
    }

    connect(encryptionController(), &EncryptionController::ownDeviceChanged, this, &AuthenticatedEncryptionKeyModel::updateKeys, Qt::UniqueConnection);
    watchDevices(accountJid());
}

void AuthenticatedEncryptionKeyModel::updateKeys()
{
    const auto ownDevice = encryptionController()->ownDevice();
    QList<Key> keys = {{ownDevice.label + QStringLiteral(" · ") + tr("This device"), ownDevice.keyId}};

    for (const auto &device : devices()) {
        if (device.trustLevel == QXmpp::TrustLevel::Authenticated) {
            keys.append(key(device));
        }
    }

    setKeys(keys);
}

#include "moc_AuthenticatedEncryptionKeyModel.cpp"
