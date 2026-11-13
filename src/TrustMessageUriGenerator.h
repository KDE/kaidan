// SPDX-FileCopyrightText: 2024 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// std
#include <optional>
// Qt
#include <QObject>
#include <QProperty>
#include <QtQml/qqmlregistration.h>
// QXmpp
#include <QXmppOmemoManager.h>

class EncryptionController;

/**
 * Provides the URI for authenticating the keys of a JID via a QR code, see
 * QXmpp::Omemo::DeviceWatch::authenticationUri().
 *
 * For the own JID, it contains the keys of this device and of the authenticated own devices,
 * otherwise, the keys the user has authenticated or distrusted.
 */
class TrustMessageUriGenerator : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(EncryptionController *encryptionController MEMBER m_encryptionController WRITE setEncryptionController)
    Q_PROPERTY(QString jid MEMBER m_jid WRITE setJid)
    Q_PROPERTY(QString uri READ uri NOTIFY uriChanged)

public:
    explicit TrustMessageUriGenerator(QObject *parent = nullptr);

    void setEncryptionController(EncryptionController *newEncryptionController);
    void setJid(const QString &newJid);

    QString uri() const;
    Q_SIGNAL void uriChanged();

private:
    void setUp();

    EncryptionController *m_encryptionController = nullptr;
    QString m_jid;
    std::optional<QXmpp::Omemo::DeviceWatch> m_deviceWatch;
    QPropertyNotifier m_uriNotifier;
};
