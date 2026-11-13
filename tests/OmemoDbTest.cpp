// SPDX-FileCopyrightText: 2022 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2022 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: LGPL-2.1-or-later

// std
#include <memory>
// Qt
#include <QTest>
// Kaidan
#include "Account.h"
#include "Database.h"
#include "OmemoDb.h"
#include "Test.h"
#include "TestUtils.h"

using QXmpp::Omemo::Version;
using Storage = OmemoDb;

class OmemoDbTest : public Test
{
    Q_OBJECT

public:
    OmemoDbTest();

private:
    Q_SLOT void testOwnDevice();
    Q_SLOT void testSignedPreKeys();
    Q_SLOT void testPreKeys();
    Q_SLOT void testDevices();
    Q_SLOT void testSubscriptions();
    Q_SLOT void testResetAll();

    Database db;
    std::unique_ptr<OmemoDb> storage;
};

OmemoDbTest::OmemoDbTest()
{
    AccountSettings::Data settingsData;
    settingsData.jid = QStringLiteral("user@example.org");
    storage = std::make_unique<OmemoDb>(new AccountSettings(settingsData, this));
}

void OmemoDbTest::testOwnDevice()
{
    QVERIFY(!wait(this, storage->allData()).ownDevice.has_value());

    Storage::OwnDevice ownDevice;
    storage->setOwnDevice(ownDevice);

    // Check the default values.
    QCOMPARE(wait(this, storage->allData()).ownDevice, ownDevice);

    ownDevice = Storage::OwnDevice{
        .id = 1,
        .privateIdentityKey = QByteArray::fromBase64("ZDVNZFdJeFFUa3N6ZWdSUG9scUdoQXFpWERGbHRsZTIK"),
        .publicIdentityKey = QByteArray::fromBase64("dUsxSTJyM2tKVHE1TzNXbk1Xd0tpMGY0TnFleDRYUGkK"),
        .latestSignedPreKeyId = 2,
        .latestPreKeyIds = {{Version::Omemo0, 50}, {Version::Omemo2, 100}},
    };
    storage->setOwnDevice(ownDevice);

    // Check the set values.
    QCOMPARE(wait(this, storage->allData()).ownDevice, ownDevice);

    storage->setOwnDevice(std::nullopt);
    QVERIFY(!wait(this, storage->allData()).ownDevice.has_value());
}

void OmemoDbTest::testSignedPreKeys()
{
    QVERIFY(wait(this, storage->allData()).signedPreKeys.isEmpty());

    const Storage::SignedPreKey key1{
        .id = 1,
        .data = "FaZmWjwqppAoMff72qTzUIktGUbi4pAmds1Cuh6OElmi",
        .creationDate = QDateTime(QDate(2022, 01, 01), QTime()),
    };
    const Storage::SignedPreKey key2{
        .id = 2,
        .data = "jsrj4UYQqaHJrlysNu0uoHgmAU8ffknPpwKJhdqLYgIU",
        .creationDate = QDateTime(QDate(2022, 01, 02), QTime()),
    };

    storage->addSignedPreKey(key1);
    storage->addSignedPreKey(key2);
    QCOMPARE(wait(this, storage->allData()).signedPreKeys, (QList<Storage::SignedPreKey>{key1, key2}));

    storage->removeSignedPreKey(1);
    QCOMPARE(wait(this, storage->allData()).signedPreKeys, QList<Storage::SignedPreKey>{key2});
}

void OmemoDbTest::testPreKeys()
{
    QVERIFY(wait(this, storage->allData()).preKeys.isEmpty());

    // The same ID is used by both versions.
    const Storage::PreKey key0{Version::Omemo0, 1, "RZLgD0lmL2WpJbskbGKFRMZL4zqSSvU0rElmO7UwGSVt"};
    const Storage::PreKey key1{Version::Omemo2, 1, "3PGPNsf9P7pPitp9dt2uvZYT4HkxdHJAbWqLvOPXUeca"};
    const Storage::PreKey key2{Version::Omemo2, 2, "LpLBVXejfU4d0qcPOJCRNDDg9IMbOujpV3UTYtZU9LTy"};

    storage->addPreKeys({key0, key1});
    storage->addPreKeys({key2});
    QCOMPARE(wait(this, storage->allData()).preKeys, (QList<Storage::PreKey>{key0, key1, key2}));

    storage->removePreKey(Version::Omemo2, 1);
    QCOMPARE(wait(this, storage->allData()).preKeys, (QList<Storage::PreKey>{key0, key2}));
}

void OmemoDbTest::testDevices()
{
    QVERIFY(wait(this, storage->allData()).devices.isEmpty());

    const auto alice = QStringLiteral("alice@example.org");
    const auto bob = QStringLiteral("bob@example.com");

    const Storage::Device deviceAlice{
        .version = Version::Omemo2,
        .jid = alice,
        .id = 1,
        .label = QStringLiteral("Desktop"),
        .labelSignature = QByteArray::fromBase64("c2lnbmF0dXJlIG9mIERlc2t0b3A="),
        .keyId = QByteArray::fromBase64("bEFLaDRQRkFlYXdyakE2aURoN0wyMzk2NTJEM2hRMgo="),
        .session = QByteArray::fromBase64("Cs8CCAQSIQWIhBRMdJ80tLVT7ius0H1LutRLeXBid68NH90M/kwhGxohBT+2kM/wV"),
        .unrespondedSentStanzasCount = 10,
        .unrespondedReceivedStanzasCount = 11,
    };
    // the same device in the device list of OMEMO 0
    auto deviceAlice0 = deviceAlice;
    deviceAlice0.version = Version::Omemo0;
    deviceAlice0.label.clear();
    deviceAlice0.labelSignature.clear();
    deviceAlice0.keyId = QByteArray::fromBase64("BWTV6c3B2UFhYbE9OQ1d0N0ZScUhLWXpmYnY2emJoego=");

    const Storage::Device deviceBob1{
        .version = Version::Omemo2,
        .jid = bob,
        .id = 1,
        .label = QStringLiteral("Phone"),
        .labelSignature = QByteArray::fromBase64("c2lnbmF0dXJlIG9mIFBob25l"),
        .keyId = QByteArray::fromBase64("WTV6c3B2UFhYbE9OQ1d0N0ZScUhLWXpmYnY2emJoego="),
        .session = QByteArray::fromBase64("CvgCCAQSIQXZwE+G9R6ECMxKWPMidwcx3lPboUT2KEoea3B2T3vjUBohBQ7qW+Fb9Gi/"),
        .unrespondedSentStanzasCount = 20,
        .unrespondedReceivedStanzasCount = 21,
        .removalFromDeviceListDate = QDateTime(QDate(2022, 01, 02), QTime()),
    };
    const Storage::Device deviceBob2{
        .version = Version::Omemo2,
        .jid = bob,
        .id = 2,
        .label = QStringLiteral("Tablet"),
        .keyId = QByteArray::fromBase64("U0tXcUlSVHVISzZLYUdGcW53czBtdXYxTEt2blVsbQo="),
    };

    storage->addDevice(deviceAlice);
    storage->addDevice(deviceAlice0);
    storage->addDevice(deviceBob1);
    storage->addDevice(deviceBob2);
    QCOMPARE(wait(this, storage->allData()).devices, (QList<Storage::Device>{deviceAlice0, deviceAlice, deviceBob1, deviceBob2}));

    auto updatedDeviceAlice = deviceAlice;
    updatedDeviceAlice.session = "session";
    storage->addDevice(updatedDeviceAlice);
    QCOMPARE(wait(this, storage->allData()).devices, (QList<Storage::Device>{deviceAlice0, updatedDeviceAlice, deviceBob1, deviceBob2}));

    storage->removeDevice(Version::Omemo2, bob, 2);
    QCOMPARE(wait(this, storage->allData()).devices, (QList<Storage::Device>{deviceAlice0, updatedDeviceAlice, deviceBob1}));

    storage->removeDevices(alice);
    QCOMPARE(wait(this, storage->allData()).devices, QList<Storage::Device>{deviceBob1});

    storage->removeDevices(bob);
    QVERIFY(wait(this, storage->allData()).devices.isEmpty());
}

void OmemoDbTest::testSubscriptions()
{
    QVERIFY(wait(this, storage->allData()).subscriptions.isEmpty());

    const Storage::Subscription subscription0{Version::Omemo0, QStringLiteral("alice@example.org"), QStringLiteral("user@example.org/kaidan")};
    const Storage::Subscription subscription2{Version::Omemo2, QStringLiteral("alice@example.org"), QStringLiteral("user@example.org/kaidan")};

    storage->addSubscription(subscription0);
    storage->addSubscription(subscription2);
    QCOMPARE(wait(this, storage->allData()).subscriptions.size(), 2);

    storage->removeSubscription(subscription0);
    QCOMPARE(wait(this, storage->allData()).subscriptions, QList<Storage::Subscription>{subscription2});
}

void OmemoDbTest::testResetAll()
{
    storage->setOwnDevice(Storage::OwnDevice{.id = 1, .latestPreKeyIds = {{Version::Omemo2, 1}}});
    storage->addSignedPreKey({1, "FaZmWjwqppAoMff72qTzUIktGUbi4pAmds1Cuh6OElmi", QDateTime(QDate(2022, 01, 01), QTime())});
    storage->addPreKeys({{Version::Omemo2, 1, "RZLgD0lmL2WpJbskbGKFRMZL4zqSSvU0rElmO7UwGSVt"}});
    storage->addDevice({.jid = QStringLiteral("alice@example.org"), .id = 123, .keyId = "r4nd0m1d"});
    storage->addSubscription({Version::Omemo2, QStringLiteral("alice@example.org"), QStringLiteral("user@example.org/kaidan")});

    storage->resetAll();

    // check everything's empty
    auto data = wait(this, storage->allData());
    QVERIFY(!data.ownDevice);
    QVERIFY(data.signedPreKeys.isEmpty());
    QVERIFY(data.preKeys.isEmpty());
    QVERIFY(data.devices.isEmpty());
    QVERIFY(data.subscriptions.isEmpty());
}

QTEST_GUILESS_MAIN(OmemoDbTest)
#include "OmemoDbTest.moc"
