// SPDX-FileCopyrightText: 2024 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Qt
#include <QFuture>
#include <QList>
#include <QObject>
#include <QtQml/qqmlregistration.h>
// QXmpp
#include <QXmppOmemoManager.h>
#include <QXmppTrustLevel.h>
// Kaidan
#include "Encryption.h"

class OmemoController;

constexpr auto TRUST_LEVEL_DISTRUSTED = QXmpp::TrustLevel::AutomaticallyDistrusted | QXmpp::TrustLevel::ManuallyDistrusted;
constexpr auto TRUST_LEVEL_USABLE = ~TRUST_LEVEL_DISTRUSTED;

/**
 * Provides the devices and keys used for end-to-end encryption via the controllers of the
 * encryption protocols, currently OmemoController.
 */
class EncryptionController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Not creatable from QML")

public:
    struct OwnDevice {
        QString label;
        QString keyId;

        bool operator==(const OwnDevice &other) const = default;
    };

    EncryptionController(QXmpp::OmemoManager *omemoManager, QObject *parent = nullptr);

    /**
     * Keeps the devices of jids up to date and builds sessions with them in advance while the
     * returned watches exist, e.g., while a chat is open.
     *
     * The watches provide the devices with their trust levels, whether messages can be encrypted
     * for them and the URI for authenticating their keys.
     */
    QList<QXmpp::Omemo::DeviceWatch> watchDevices(const QList<QString> &jids);

    OwnDevice ownDevice();
    Q_SIGNAL void ownDeviceChanged();

    /**
     * Returns whether jids have devices that messages can be encrypted for.
     */
    QXmppTask<bool> hasUsableDevices(const QList<QString> &jids);

    void removeContactDevices(const QString &jid);

    QFuture<void> reset();
    QFuture<void> resetLocally();

private:
    OmemoController *const m_omemoController;
};
