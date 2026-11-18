// SPDX-FileCopyrightText: 2022 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2023 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Qt
#include <QFuture>
#include <QProperty>
// QXmpp
#include <QXmppOmemoManager.h>
// Kaidan
#include "EncryptionController.h"

/**
 * Provides the devices and keys of OMEMO.
 *
 * QXmpp::OmemoManager sets up the own device, keeps the device lists up to date and encrypts
 * and decrypts the messages.
 */
class OmemoController : public QObject
{
    Q_OBJECT

public:
    OmemoController(EncryptionController *encryptionController, QXmpp::OmemoManager *manager, QObject *parent = nullptr);

    QList<QXmpp::Omemo::DeviceWatch> watchDevices(const QList<QString> &jids);

    EncryptionController::OwnDevice ownDevice();

    /**
     * Returns whether jids have devices that messages can be encrypted for, also those supporting
     * only OMEMO 0 if omemo0Used is true.
     */
    QXmppTask<bool> hasUsableDevices(const QList<QString> &jids, bool omemo0Used);

    void removeContactDevices(const QString &jid);

    QFuture<void> reset();
    QFuture<void> resetLocally();

private:
    EncryptionController *const m_encryptionController;
    QXmpp::OmemoManager *const m_manager;
    QPropertyNotifier m_ownKeyNotifier;
};
