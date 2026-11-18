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
#include "RosterItem.h"

class OmemoController;

constexpr auto TRUST_LEVEL_DISTRUSTED = QXmpp::TrustLevel::AutomaticallyDistrusted | QXmpp::TrustLevel::ManuallyDistrusted;
constexpr auto TRUST_LEVEL_USABLE = ~TRUST_LEVEL_DISTRUSTED;

/**
 * Selects the end-to-end encryption of messages by the encryption rules and provides the devices
 * and keys via the controllers of the encryption protocols, currently OmemoController.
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
     * Returns the namespace of the encryption selected for messages by rule, which must not be
     * RosterItem::EncryptionRule::Account, or an empty string for no encryption.
     *
     * With RosterItem::EncryptionRule::Omemo2AndOmemo0, each device is encrypted for with the
     * latest OMEMO version it supports. Messages of all OMEMO versions are always decrypted.
     */
    static QString encryption(RosterItem::EncryptionRule rule);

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
     * Returns whether jids have devices that messages can be encrypted for by rule, which must not
     * be RosterItem::EncryptionRule::Account.
     */
    QXmppTask<bool> hasUsableDevices(const QList<QString> &jids, RosterItem::EncryptionRule rule);

    void removeContactDevices(const QString &jid);

    QFuture<void> reset();
    QFuture<void> resetLocally();

private:
    OmemoController *const m_omemoController;
};
