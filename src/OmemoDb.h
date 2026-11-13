// SPDX-FileCopyrightText: 2022 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2022 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// QXmpp
#include <QXmppOmemoStorage.h>
// Kaidan
#include "DatabaseComponent.h"

class AccountSettings;

class OmemoDb : public DatabaseComponent, public QXmpp::OmemoStorage
{
    Q_OBJECT

public:
    explicit OmemoDb(AccountSettings *accountSettings);

    QXmppTask<Data> allData() override;

    QXmppTask<void> setOwnDevice(const std::optional<OwnDevice> &device) override;

    QXmppTask<void> addSignedPreKey(const SignedPreKey &key) override;
    QXmppTask<void> removeSignedPreKey(uint32_t id) override;

    QXmppTask<void> addPreKeys(const QList<PreKey> &keys) override;
    QXmppTask<void> removePreKey(QXmpp::Omemo::Version version, uint32_t id) override;

    QXmppTask<void> addDevice(const Device &device) override;
    QXmppTask<void> removeDevice(QXmpp::Omemo::Version version, const QString &jid, uint32_t id) override;
    QXmppTask<void> removeDevices(const QString &jid) override;

    QXmppTask<void> addSubscription(const Subscription &subscription) override;
    QXmppTask<void> removeSubscription(const Subscription &subscription) override;

    QXmppTask<void> resetAll() override;

private:
    template<typename Functor>
    auto runTask(Functor function)
    {
        return runAsyncTask(this, dbWorker(), function);
    }

    std::optional<OwnDevice> _ownDevice();
    QList<SignedPreKey> _signedPreKeys();
    QList<PreKey> _preKeys();
    QList<Device> _devices();
    QList<Subscription> _subscriptions();

    QString accountJid() const;

    AccountSettings *const m_accountSettings;
};
