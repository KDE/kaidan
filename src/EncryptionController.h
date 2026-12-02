// SPDX-FileCopyrightText: 2024 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Qt
#include <QFuture>
#include <QHash>
#include <QList>
#include <QMap>
#include <QObject>
#include <QtQml/qqmlregistration.h>
// QXmpp
#include <QXmppOmemoManager.h>
#include <QXmppTrustLevel.h>
// Kaidan
#include "RosterItem.h"

class OmemoController;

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
    /**
     * Result for making trust decisions by an XMPP URI specifying how the URI is used.
     */
    enum class TrustDecisionWithUriResult {
        MakingTrustDecisions, ///< The trust decisions are being made.
        JidUnexpected, ///< The URI's JID is not the expected one.
        InvalidUri, ///< The URI cannot be used for trust decisions.
    };
    Q_ENUM(TrustDecisionWithUriResult)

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

    void removeContactDevices(const QString &jid);

    /**
     * Authenticates or distrusts end-to-end encryption keys with a given XMPP URI
     * (e.g., from a scanned QR code).
     *
     * Only if the URI's JID matches the expectedJid or no expectedJid is
     * passed, the trust decision is made.
     *
     * @param uriString string which can be an XMPP Trust Message URI
     * @param expectedJid JID of the key owner whose keys are expected to be
     *        authenticated or none to allow all JIDs
     */
    Q_INVOKABLE TrustDecisionWithUriResult makeTrustDecisionsWithUri(const QString &uriString, const QString &expectedJid = {});

    /**
     * Authenticates the key of jid with a key ID entered by the user (hex).
     */
    Q_INVOKABLE void authenticateKey(const QString &jid, const QString &keyId);

    /**
     * Returns the senders in chatJid whose latest messages could not be decrypted, mapped to their
     * names (empty if unknown).
     */
    QMap<QString, QString> undecryptableMessageSenders(const QString &chatJid) const;
    Q_SIGNAL void undecryptableMessageSendersChanged(const QString &chatJid);

    /**
     * Remembers whether a message from senderJid in chatJid could be decrypted.
     */
    void handleDecryption(const QString &chatJid, const QString &senderJid, const QString &senderName, bool decrypted);
    void removeUndecryptableMessageSenders(const QString &chatJid);

    /**
     * Replaces the sessions with the devices of the undecryptable senders in chatJid by new ones
     * and tells the user about it.
     */
    void repairEncryption(const QString &chatJid);

    QFuture<void> reset();
    QFuture<void> resetLocally();

private:
    OmemoController *const m_omemoController;
    QHash<QString, QMap<QString, QString>> m_undecryptableMessageSenders;
};
