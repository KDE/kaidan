// SPDX-FileCopyrightText: 2022 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2022 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2023 Jonah Brüchert <jbb@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "OmemoDb.h"

// Kaidan
#include "Account.h"
#include "Globals.h"
#include "SqlUtils.h"

using namespace SqlUtils;
using QXmpp::Omemo::Version;

constexpr std::initializer_list<QStringView> OMEMO_TABLES = {
    u"" DB_TABLE_OMEMO_OWN_DEVICES,
    u"" DB_TABLE_OMEMO_LATEST_PRE_KEY_IDS,
    u"" DB_TABLE_OMEMO_SIGNED_PRE_KEY_PAIRS,
    u"" DB_TABLE_OMEMO_PRE_KEY_PAIRS,
    u"" DB_TABLE_OMEMO_DEVICES,
    u"" DB_TABLE_OMEMO_SUBSCRIPTIONS,
};

// The OMEMO version is stored as its number.
static int versionNumber(Version version)
{
    return version == Version::Omemo0 ? 0 : 2;
}

static Version parseVersion(const QVariant &value)
{
    return value.toInt() == 0 ? Version::Omemo0 : Version::Omemo2;
}

OmemoDb::OmemoDb(AccountSettings *accountSettings)
    : m_accountSettings(accountSettings)
{
}

QXmppTask<OmemoDb::Data> OmemoDb::allData()
{
    return runTask([this] {
        return Data{
            .ownDevice = _ownDevice(),
            .signedPreKeys = _signedPreKeys(),
            .preKeys = _preKeys(),
            .devices = _devices(),
            .subscriptions = _subscriptions(),
        };
    });
}

QXmppTask<void> OmemoDb::setOwnDevice(const std::optional<OwnDevice> &device)
{
    return runTask([this, device] {
        auto query = createQuery();

        if (!device) {
            execQuery(query, QStringLiteral("DELETE FROM " DB_TABLE_OMEMO_OWN_DEVICES " WHERE account = :account"), {{u":account", accountJid()}});
            execQuery(query, QStringLiteral("DELETE FROM " DB_TABLE_OMEMO_LATEST_PRE_KEY_IDS " WHERE account = :account"), {{u":account", accountJid()}});
            return;
        }

        execQuery(query,
                  QStringLiteral(R"(
                    INSERT OR REPLACE INTO )" DB_TABLE_OMEMO_OWN_DEVICES R"( (account, id, privateKey, publicKey, latestSignedPreKeyId)
                    VALUES (:account, :id, :privateKey, :publicKey, :latestSignedPreKeyId)
                  )"),
                  {
                      {u":account", accountJid()},
                      {u":id", device->id},
                      {u":privateKey", device->privateIdentityKey},
                      {u":publicKey", device->publicIdentityKey},
                      {u":latestSignedPreKeyId", device->latestSignedPreKeyId},
                  });

        for (const auto &latestPreKeyId : device->latestPreKeyIds) {
            execQuery(query,
                      QStringLiteral(R"(
                        INSERT OR REPLACE INTO )" DB_TABLE_OMEMO_LATEST_PRE_KEY_IDS R"( (account, version, id)
                        VALUES (:account, :version, :id)
                      )"),
                      {
                          {u":account", accountJid()},
                          {u":version", versionNumber(latestPreKeyId.version)},
                          {u":id", latestPreKeyId.id},
                      });
        }
    });
}

QXmppTask<void> OmemoDb::addSignedPreKey(const SignedPreKey &key)
{
    return runTask([this, key] {
        auto query = createQuery();
        execQuery(query,
                  QStringLiteral(R"(
                    INSERT OR REPLACE INTO )" DB_TABLE_OMEMO_SIGNED_PRE_KEY_PAIRS R"( (account, id, data, creationTimestamp)
                    VALUES (:account, :id, :data, :creationTimestamp)
                  )"),
                  {
                      {u":account", accountJid()},
                      {u":id", key.id},
                      {u":data", key.data},
                      {u":creationTimestamp", SqlUtils::serialize(key.creationDate)},
                  });
    });
}

QXmppTask<void> OmemoDb::removeSignedPreKey(uint32_t id)
{
    return runTask([this, id] {
        auto query = createQuery();
        execQuery(query,
                  QStringLiteral("DELETE FROM " DB_TABLE_OMEMO_SIGNED_PRE_KEY_PAIRS " WHERE account = :account AND id = :id"),
                  {
                      {u":account", accountJid()},
                      {u":id", id},
                  });
    });
}

QXmppTask<void> OmemoDb::addPreKeys(const QList<PreKey> &keys)
{
    return runTask([this, keys] {
        transaction();
        auto query = createQuery();
        prepareQuery(query, QStringLiteral(R"(
                               INSERT OR REPLACE INTO )" DB_TABLE_OMEMO_PRE_KEY_PAIRS R"( (account, version, id, data)
                               VALUES (:account, :version, :id, :data)
                             )"));

        for (const auto &key : keys) {
            bindValues(query,
                       {
                           {u":account", accountJid()},
                           {u":version", versionNumber(key.version)},
                           {u":id", key.id},
                           {u":data", key.data},
                       });
            execQuery(query);
        }
        commit();
    });
}

QXmppTask<void> OmemoDb::removePreKey(Version version, uint32_t id)
{
    return runTask([this, version, id] {
        auto query = createQuery();
        execQuery(query,
                  QStringLiteral("DELETE FROM " DB_TABLE_OMEMO_PRE_KEY_PAIRS " WHERE account = :account AND version = :version AND id = :id"),
                  {
                      {u":account", accountJid()},
                      {u":version", versionNumber(version)},
                      {u":id", id},
                  });
    });
}

QXmppTask<void> OmemoDb::addDevice(const Device &device)
{
    return runTask([this, device] {
        auto query = createQuery();
        const QueryBindValues values = {
            {u":account", accountJid()},
            {u":version", versionNumber(device.version)},
            {u":jid", device.jid},
            {u":id", device.id},
            {u":label", device.label},
            {u":labelSignature", device.labelSignature},
            {u":keyId", device.keyId},
            {u":session", device.session},
            {u":unrespondedStanzasSent", device.unrespondedSentStanzasCount},
            {u":unrespondedStanzasReceived", device.unrespondedReceivedStanzasCount},
            {u":removalTimestamp", SqlUtils::serialize(device.removalFromDeviceListDate)},
        };

        execQuery(query,
                  QStringLiteral(R"(
                    INSERT OR REPLACE INTO )" DB_TABLE_OMEMO_DEVICES R"( (
                        account, version, userJid, id, label, labelSignature, keyId, session, unrespondedStanzasSent,
                        unrespondedStanzasReceived, removalTimestamp
                    )
                    VALUES (
                        :account, :version, :jid, :id, :label, :labelSignature, :keyId, :session, :unrespondedStanzasSent,
                        :unrespondedStanzasReceived, :removalTimestamp
                    )
                  )"),
                  values);
    });
}

QXmppTask<void> OmemoDb::removeDevice(Version version, const QString &jid, uint32_t id)
{
    return runTask([this, version, jid, id] {
        auto query = createQuery();
        execQuery(query,
                  QStringLiteral("DELETE FROM " DB_TABLE_OMEMO_DEVICES " WHERE account = :account AND version = :version AND userJid = :jid AND id = :id"),
                  {
                      {u":account", accountJid()},
                      {u":version", versionNumber(version)},
                      {u":jid", jid},
                      {u":id", id},
                  });
    });
}

QXmppTask<void> OmemoDb::removeDevices(const QString &jid)
{
    return runTask([this, jid] {
        auto query = createQuery();
        execQuery(query,
                  QStringLiteral("DELETE FROM " DB_TABLE_OMEMO_DEVICES " WHERE account = :account AND userJid = :jid"),
                  {
                      {u":account", accountJid()},
                      {u":jid", jid},
                  });
    });
}

QXmppTask<void> OmemoDb::addSubscription(const Subscription &subscription)
{
    return runTask([this, subscription] {
        auto query = createQuery();
        execQuery(query,
                  QStringLiteral(R"(
                    INSERT OR REPLACE INTO )" DB_TABLE_OMEMO_SUBSCRIPTIONS R"( (account, version, jid, subscriberJid)
                    VALUES (:account, :version, :jid, :subscriberJid)
                  )"),
                  {
                      {u":account", accountJid()},
                      {u":version", versionNumber(subscription.version)},
                      {u":jid", subscription.jid},
                      {u":subscriberJid", subscription.subscriberJid},
                  });
    });
}

QXmppTask<void> OmemoDb::removeSubscription(const Subscription &subscription)
{
    return runTask([this, subscription] {
        auto query = createQuery();
        execQuery(query,
                  QStringLiteral(R"(
                    DELETE FROM )" DB_TABLE_OMEMO_SUBSCRIPTIONS R"(
                    WHERE account = :account AND version = :version AND jid = :jid AND subscriberJid = :subscriberJid
                  )"),
                  {
                      {u":account", accountJid()},
                      {u":version", versionNumber(subscription.version)},
                      {u":jid", subscription.jid},
                      {u":subscriberJid", subscription.subscriberJid},
                  });
    });
}

QXmppTask<void> OmemoDb::resetAll()
{
    return runTask([this] {
        auto query = createQuery();
        for (auto table : OMEMO_TABLES) {
            execQuery(query, QStringLiteral("DELETE FROM %1 WHERE account = :account").arg(table), {{u":account", accountJid()}});
        }
    });
}

std::optional<OmemoDb::OwnDevice> OmemoDb::_ownDevice()
{
    auto query = createQuery();
    execQuery(query,
              QStringLiteral("SELECT id, privateKey, publicKey, latestSignedPreKeyId FROM " DB_TABLE_OMEMO_OWN_DEVICES " WHERE account = :account"),
              {{u":account", accountJid()}});

    if (!query.next()) {
        return std::nullopt;
    }

    OwnDevice device{
        .id = query.value(0).toUInt(),
        .privateIdentityKey = query.value(1).toByteArray(),
        .publicIdentityKey = query.value(2).toByteArray(),
        .latestSignedPreKeyId = query.value(3).toUInt(),
    };

    execQuery(query,
              QStringLiteral("SELECT version, id FROM " DB_TABLE_OMEMO_LATEST_PRE_KEY_IDS " WHERE account = :account ORDER BY version"),
              {{u":account", accountJid()}});

    while (query.next()) {
        device.latestPreKeyIds.append({parseVersion(query.value(0)), query.value(1).toUInt()});
    }

    return device;
}

QList<OmemoDb::SignedPreKey> OmemoDb::_signedPreKeys()
{
    auto query = createQuery();
    execQuery(query,
              QStringLiteral("SELECT id, data, creationTimestamp FROM " DB_TABLE_OMEMO_SIGNED_PRE_KEY_PAIRS " WHERE account = :account ORDER BY id"),
              {{u":account", accountJid()}});

    QList<SignedPreKey> keys;
    while (query.next()) {
        keys.append({query.value(0).toUInt(), query.value(1).toByteArray(), parseDateTime(query, 2)});
    }
    return keys;
}

QList<OmemoDb::PreKey> OmemoDb::_preKeys()
{
    auto query = createQuery();
    execQuery(query,
              QStringLiteral("SELECT version, id, data FROM " DB_TABLE_OMEMO_PRE_KEY_PAIRS " WHERE account = :account ORDER BY version, id"),
              {{u":account", accountJid()}});

    QList<PreKey> keys;
    while (query.next()) {
        keys.append({parseVersion(query.value(0)), query.value(1).toUInt(), query.value(2).toByteArray()});
    }
    return keys;
}

QList<OmemoDb::Device> OmemoDb::_devices()
{
    auto query = createQuery();
    execQuery(query,
              QStringLiteral(R"(
                SELECT version, userJid, id, label, labelSignature, keyId, unrespondedStanzasSent, unrespondedStanzasReceived, removalTimestamp,
                    session
                FROM )" DB_TABLE_OMEMO_DEVICES R"(
                WHERE account = :account
                ORDER BY version, userJid, id
              )"),
              {{u":account", accountJid()}});

    QList<Device> devices;
    while (query.next()) {
        devices.append({
            .version = parseVersion(query.value(0)),
            .jid = query.value(1).toString(),
            .id = query.value(2).toUInt(),
            .label = query.value(3).toString(),
            .labelSignature = query.value(4).toByteArray(),
            .keyId = query.value(5).toByteArray(),
            .session = query.value(9).toByteArray(),
            .unrespondedSentStanzasCount = query.value(6).toInt(),
            .unrespondedReceivedStanzasCount = query.value(7).toInt(),
            .removalFromDeviceListDate = parseDateTime(query, 8),
        });
    }
    return devices;
}

QList<OmemoDb::Subscription> OmemoDb::_subscriptions()
{
    auto query = createQuery();
    execQuery(query,
              QStringLiteral("SELECT version, jid, subscriberJid FROM " DB_TABLE_OMEMO_SUBSCRIPTIONS " WHERE account = :account"),
              {{u":account", accountJid()}});

    QList<Subscription> subscriptions;
    while (query.next()) {
        subscriptions.append({parseVersion(query.value(0)), query.value(1).toString(), query.value(2).toString()});
    }
    return subscriptions;
}

QString OmemoDb::accountJid() const
{
    return m_accountSettings->jid();
}

#include "moc_OmemoDb.cpp"
