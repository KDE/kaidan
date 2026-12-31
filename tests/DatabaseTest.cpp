// SPDX-FileCopyrightText: 2024 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: LGPL-2.1-or-later

// std
#include <algorithm>
#include <ranges>
// Qt
#include <QSqlDatabase>
#include <QSqlField>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QTest>
// QXmpp
#include <QXmppEncryptedFileSource.h>
#include <QXmppHttpFileSource.h>
// Kaidan
#include "Account.h"
#include "Algorithms.h"
#include "Database.h"
#include "Message.h"
#include "RosterItem.h"
#include "Settings.h"
#include "SqlUtils.h"
#include "Test.h"

using namespace SqlUtils;
using std::ranges::sort;
using std::views::iota;
using std::views::zip;

static auto dbTableRecords(QSqlDatabase &db)
{
    auto tables = db.tables();
    std::sort(tables.begin(), tables.end());

    auto records = transform(tables, [&](const auto &tableName) {
        return db.record(tableName);
    });

    return std::tuple{std::move(tables), std::move(records)};
}

static auto fieldNames(const QSqlRecord &record)
{
    return transform<QStringList>(iota(0, record.count()), [&record](int i) {
        return record.fieldName(i);
    });
}

class DatabaseTest : public Test
{
    Q_OBJECT

private:
    Q_SLOT void conversion();
    Q_SLOT void omemoMigration();
    Q_SLOT void encryptionRuleMigration();
    Q_SLOT void fileDataMigration();
};

void DatabaseTest::conversion()
{
    new Settings(this);
    Database db;
    auto sqlDb = db.currentDatabase();

    // create database using conversion functions
    db.createV3Database();
    db.createTables();

    // dump tables
    auto [tableNamesConversion, recordsConversion] = dbTableRecords(sqlDb);

    // remove all created tables
    QSqlQuery query(sqlDb);
    for (const auto &tableName : sqlDb.tables()) {
        execQuery(query, QStringLiteral("DROP TABLE ") + tableName);
    }
    for (const auto &viewName : sqlDb.tables(QSql::Views)) {
        execQuery(query, QStringLiteral("DROP VIEW ") + viewName);
    }

    // create tables directly (without conversion functions)
    db.createNewDatabase();

    // dump tables
    auto [tableNamesNew, recordsNew] = dbTableRecords(sqlDb);

    // check the same tables exist in both cases
    QCOMPARE(tableNamesConversion, tableNamesNew);

    Q_ASSERT(tableNamesConversion.size() == recordsConversion.size());
    Q_ASSERT(tableNamesNew.size() == recordsNew.size());

    // check records of each table
    for (const auto &[tableName, recordC, recordN] : zip(tableNamesConversion, recordsConversion, recordsNew)) {
        auto fieldNamesC = fieldNames(recordC);
        auto fieldNamesN = fieldNames(recordN);

        bool orderMatches = (fieldNamesC == fieldNamesN);

        // compare without order
        std::sort(fieldNamesC.begin(), fieldNamesC.end());
        std::sort(fieldNamesN.begin(), fieldNamesN.end());
        QCOMPARE(fieldNamesC.join(u", "), fieldNamesN.join(u", "));

        // print warning if order does not match
        if (!orderMatches) {
            qWarning() << "Order of fields of" << tableName << "does not match between conversion/new variant.";
            qWarning() << "  " << fieldNames(recordC);
            qWarning() << "  " << fieldNames(recordN);
        }

        // check optional/required property of each field
        for (const auto &fieldName : fieldNamesC) {
            auto fieldC = recordC.field(recordC.indexOf(fieldName));
            auto fieldN = recordN.field(recordN.indexOf(fieldName));

            // check 'NOT NULL'
            if (fieldC.requiredStatus() != fieldN.requiredStatus()) {
                qDebug() << tableName << fieldName << "has wrong required status (NOT NULL)!";
                qDebug() << "  Conversion variant is:" << fieldC.requiredStatus();
                qDebug() << "  New variant is:" << fieldN.requiredStatus();
                QFAIL("Field required status of conversion/new variant does not match.");
            }

            // check data type
            if (fieldC.metaType() != fieldN.metaType()) {
                qDebug() << tableName << fieldName << "data type mismatch!";
                qDebug() << "  Conversion variant:" << fieldC.metaType();
                qDebug() << "  New variant is:" << fieldN.metaType();
                QFAIL("Field data type of conversion/new variant does not match.");
            }
        }
    }
}

// The OMEMO data of QXmppOmemoManager is kept for OMEMO 2.
void DatabaseTest::omemoMigration()
{
    Database db;
    auto sqlDb = db.currentDatabase();
    QSqlQuery query(sqlDb);

    // tables before version 63
    execQuery(query, QStringLiteral("DROP TABLE IF EXISTS omemoOwnDevices"));
    execQuery(query, QStringLiteral("DROP TABLE IF EXISTS omemoLatestPreKeyIds"));
    execQuery(query, QStringLiteral("DROP TABLE IF EXISTS omemoPreKeyPairs"));
    execQuery(query, QStringLiteral("DROP TABLE IF EXISTS omemoPreKeyPairsSigned"));
    execQuery(query, QStringLiteral("DROP TABLE IF EXISTS omemoDevices"));
    execQuery(query, QStringLiteral("DROP TABLE IF EXISTS omemoSubscriptions"));
    execQuery(query,
              QStringLiteral("CREATE TABLE omemoDevicesOwn (account TEXT NOT NULL, id INTEGER NOT NULL, label TEXT, privateKey BLOB, publicKey BLOB, "
                             "latestSignedPreKeyId INTEGER NOT NULL, latestPreKeyId INTEGER NOT NULL, PRIMARY KEY(account))"));
    execQuery(query,
              QStringLiteral("CREATE TABLE omemoDevices (account TEXT NOT NULL, userJid TEXT NOT NULL, id INTEGER NOT NULL, label TEXT, keyId BLOB, "
                             "session BLOB, unrespondedStanzasSent INTEGER DEFAULT 0, unrespondedStanzasReceived INTEGER DEFAULT 0, "
                             "removalTimestamp INTEGER, PRIMARY KEY(account, userJid, id))"));
    execQuery(query, QStringLiteral("CREATE TABLE omemoPreKeyPairs (account TEXT NOT NULL, id BLOB NOT NULL, data BLOB NOT NULL, PRIMARY KEY(account, id))"));
    execQuery(query,
              QStringLiteral("CREATE TABLE omemoPreKeyPairsSigned (account TEXT NOT NULL, id BLOB NOT NULL, data BLOB NOT NULL, creationTimestamp INTEGER, "
                             "PRIMARY KEY(account, id))"));

    execQuery(query, QStringLiteral("INSERT INTO omemoDevicesOwn VALUES ('user@example.org', 7, 'Kaidan', x'01', x'02', 3, 42)"));
    execQuery(query, QStringLiteral("INSERT INTO omemoDevices VALUES ('user@example.org', 'alice@example.org', 5, 'Phone', x'03', x'04', 1, 2, 0)"));
    execQuery(query, QStringLiteral("INSERT INTO omemoPreKeyPairs VALUES ('user@example.org', 42, x'05')"));
    execQuery(query, QStringLiteral("INSERT INTO omemoPreKeyPairsSigned VALUES ('user@example.org', 3, x'06', 1000)"));

    const auto migration = std::ranges::find(Database::migrations(), 63, &Database::Migration::version);
    QVERIFY(migration != Database::migrations().end());
    migration->apply(query);

    auto values = [&query](const QString &sql) {
        execQuery(query, sql);
        QList<QVariant> values;
        while (query.next()) {
            for (int i = 0; i < query.record().count(); ++i) {
                values.append(query.value(i));
            }
        }
        return values;
    };

    QCOMPARE(values(QStringLiteral("SELECT account, id, privateKey, publicKey, latestSignedPreKeyId FROM omemoOwnDevices")),
             (QList<QVariant>{QStringLiteral("user@example.org"), 7, QByteArray("\x01"), QByteArray("\x02"), 3}));
    QCOMPARE(values(QStringLiteral("SELECT version, id FROM omemoLatestPreKeyIds")), (QList<QVariant>{2, 42}));
    QCOMPARE(values(QStringLiteral("SELECT version, userJid, id, label, keyId, session, unrespondedStanzasSent, unrespondedStanzasReceived FROM omemoDevices")),
             (QList<QVariant>{2, QStringLiteral("alice@example.org"), 5, QStringLiteral("Phone"), QByteArray("\x03"), QByteArray("\x04"), 1, 2}));
    QCOMPARE(values(QStringLiteral("SELECT version, typeof(id), id, data FROM omemoPreKeyPairs")),
             (QList<QVariant>{2, QStringLiteral("integer"), 42, QByteArray("\x05")}));
    QCOMPARE(values(QStringLiteral("SELECT typeof(id), id, data, creationTimestamp FROM omemoPreKeyPairsSigned")),
             (QList<QVariant>{QStringLiteral("integer"), 3, QByteArray("\x06"), 1000}));
    QVERIFY(values(QStringLiteral("SELECT * FROM omemoSubscriptions")).isEmpty());
    QVERIFY(!sqlDb.tables().contains(QStringLiteral("omemoDevicesOwn")));
    const auto tables = sqlDb.tables();
    QVERIFY(std::ranges::none_of(tables, [](const QString &table) {
        return table.endsWith(u"_tmp");
    }));
}

// The encryption of accounts and chats is converted to rules.
void DatabaseTest::encryptionRuleMigration()
{
    Database db;
    auto sqlDb = db.currentDatabase();
    QSqlQuery query(sqlDb);

    // tables before version 64 with the relevant columns
    execQuery(query, QStringLiteral("DROP TABLE IF EXISTS accounts"));
    execQuery(query, QStringLiteral("DROP TABLE IF EXISTS chats"));
    execQuery(query, QStringLiteral("CREATE TABLE accounts (jid TEXT NOT NULL, encryption INTEGER, PRIMARY KEY(jid))"));
    execQuery(query, QStringLiteral("CREATE TABLE chats (accountJid TEXT NOT NULL, jid TEXT NOT NULL, encryption INTEGER)"));

    const auto noEncryption = QString::number(QXmpp::NoEncryption);
    const auto omemo2 = QString::number(QXmpp::Omemo2);
    execQuery(query,
              QStringLiteral("INSERT INTO accounts VALUES ('a@example.org', %1), ('b@example.org', %2), ('c@example.org', NULL)").arg(omemo2, noEncryption));
    execQuery(query,
              QStringLiteral("INSERT INTO chats VALUES ('a@example.org', 'a1', %1), ('a@example.org', 'a2', %2), ('a@example.org', 'a3', NULL), "
                             "('b@example.org', 'b1', %2), ('b@example.org', 'b2', %1), ('c@example.org', 'c1', %1), ('c@example.org', 'c2', %2)")
                  .arg(omemo2, noEncryption));

    const auto migration = std::ranges::find(Database::migrations(), 64, &Database::Migration::version);
    QVERIFY(migration != Database::migrations().end());
    migration->apply(query);

    auto values = [&query](const QString &sql) {
        execQuery(query, sql);
        QList<QVariant> values;
        while (query.next()) {
            values.append(query.value(0));
        }
        return values;
    };

    using AccountRule = AccountSettings::EncryptionRule;
    using ChatRule = RosterItem::EncryptionRule;
    auto rules = [](auto... rules) {
        return QList<QVariant>{int(rules)...};
    };

    // An unset rule stays unset to use the default.
    QCOMPARE(values(QStringLiteral("SELECT IFNULL(encryptionRule, -1) FROM accounts ORDER BY jid")),
             (QList<QVariant>{int(AccountRule::Omemo2AndOmemo0), int(AccountRule::NoEncryption), -1}));
    QCOMPARE(values(QStringLiteral("SELECT encryptionRule FROM chats ORDER BY jid")),
             rules(ChatRule::Account,
                   ChatRule::NoEncryption,
                   ChatRule::Account,
                   ChatRule::Account,
                   ChatRule::Omemo2AndOmemo0,
                   ChatRule::Account,
                   ChatRule::NoEncryption));
}

// The metadata, hashes and sources of files are moved from several columns and tables to one column.
void DatabaseTest::fileDataMigration()
{
    Database db;
    auto sqlDb = db.currentDatabase();
    QSqlQuery query(sqlDb);

    // tables before version 68
    execQuery(query, QStringLiteral("DROP TABLE IF EXISTS files"));
    execQuery(query,
              QStringLiteral("CREATE TABLE files (id INTEGER NOT NULL, fileGroupId INTEGER NOT NULL, name TEXT, description TEXT, mimeType TEXT NOT NULL, "
                             "size INTEGER, width INTEGER, height INTEGER, lastModified INTEGER NOT NULL, disposition INTEGER, thumbnail BLOB, "
                             "localFilePath TEXT, externalId TEXT, transferOutgoing BOOL NOT NULL, transferState INTEGER NOT NULL, PRIMARY KEY(id))"));
    execQuery(query, QStringLiteral("CREATE TABLE fileHashes (dataId INTEGER NOT NULL, hashType INTEGER NOT NULL, hashValue BLOB NOT NULL)"));
    execQuery(query, QStringLiteral("CREATE TABLE fileHttpSources (fileId INTEGER NOT NULL, url BLOB NOT NULL, PRIMARY KEY(fileId))"));
    execQuery(query,
              QStringLiteral("CREATE TABLE fileEncryptedSources (fileId INTEGER NOT NULL, url BLOB NOT NULL, cipher INTEGER NOT NULL, "
                             "key BLOB NOT NULL, iv BLOB NOT NULL, encryptedDataId INTEGER, PRIMARY KEY(fileId))"));

    const auto sha256 = QString::number(int(QXmpp::HashAlgorithm::Sha256));
    execQuery(query,
              QStringLiteral("INSERT INTO files VALUES (1, 10, 'a & b.png', 'text', 'image/png', 1000, 20, 30, 1700000000123, 1, 'thumbnail', "
                             "'/tmp/a.png', 'file-1', 1, 2), (2, 11, NULL, NULL, '', NULL, NULL, NULL, 0, NULL, NULL, NULL, NULL, 0, 0)"));
    execQuery(query, QStringLiteral("INSERT INTO fileHashes VALUES (1, %1, 'hash'), (3, %1, 'encrypted')").arg(sha256));
    execQuery(query, QStringLiteral("INSERT INTO fileHttpSources VALUES (1, 'https://example.org/a%20b')"));
    execQuery(query,
              QStringLiteral("INSERT INTO fileEncryptedSources VALUES (1, 'https://example.org/c', %1, '%2', '%3', 3)")
                  .arg(int(QXmpp::Aes256CbcPkcs7))
                  .arg(QString(32, u'k'), QString(16, u'i')));

    const auto migration = std::ranges::find(Database::migrations(), 68, &Database::Migration::version);
    QVERIFY(migration != Database::migrations().end());
    migration->apply(query);

    for (const auto &table : {QStringLiteral("fileHashes"), QStringLiteral("fileHttpSources"), QStringLiteral("fileEncryptedSources")}) {
        QVERIFY(!sqlDb.tables().contains(table));
    }

    execQuery(query, QStringLiteral("SELECT id, fileGroupId, localFilePath, transferOutgoing, transferState, data FROM files ORDER BY id"));
    QVERIFY(query.next());
    QCOMPARE(query.value(0).toInt(), 1);
    QCOMPARE(query.value(1).toInt(), 10);
    QCOMPARE(query.value(2).toString(), QStringLiteral("/tmp/a.png"));
    QCOMPARE(query.value(3).toBool(), true);
    QCOMPARE(query.value(4).toInt(), 2);

    File file;
    file.parse(query.value(5).toByteArray());
    QCOMPARE(file.metadata().filename(), QStringLiteral("a & b.png"));
    QCOMPARE(file.metadata().description(), QStringLiteral("text"));
    QCOMPARE(file.mimeType().name(), QStringLiteral("image/png"));
    QCOMPARE(file.metadata().size(), 1000);
    QCOMPARE(file.metadata().width(), 20u);
    QCOMPARE(file.metadata().height(), 30u);
    QCOMPARE(file.metadata().lastModified()->toMSecsSinceEpoch(), 1700000000123);
    QCOMPARE(file.fileShare().dispositionOpt(), QXmppFileShare::Attachment);
    QCOMPARE(file.thumbnail(), QByteArrayLiteral("thumbnail"));
    QCOMPARE(file.externalId(), QStringLiteral("file-1"));
    QCOMPARE(file.metadata().hashes().size(), 1);
    QCOMPARE(file.metadata().hashes().first().algorithm(), QXmpp::HashAlgorithm::Sha256);
    QCOMPARE(file.metadata().hashes().first().hash(), QByteArrayLiteral("hash"));
    QCOMPARE(file.fileShare().httpSources(), QList<QXmppHttpFileSource>{QUrl(QStringLiteral("https://example.org/a%20b"))});
    QCOMPARE(file.fileShare().encryptedSources().size(), 1);
    const auto &source = file.fileShare().encryptedSources().first();
    QCOMPARE(source.httpSources(), QList<QXmppHttpFileSource>{QUrl(QStringLiteral("https://example.org/c"))});
    QCOMPARE(source.cipher(), QXmpp::Aes256CbcPkcs7);
    QCOMPARE(source.key(), QByteArray(32, 'k'));
    QCOMPARE(source.iv(), QByteArray(16, 'i'));
    QCOMPARE(source.hashes().size(), 1);
    QCOMPARE(source.hashes().first().hash(), QByteArrayLiteral("encrypted"));

    QVERIFY(query.next());
    QVERIFY(query.value(2).isNull());
    File emptyFile;
    emptyFile.parse(query.value(5).toByteArray());
    QCOMPARE(emptyFile, File());
    QVERIFY(!query.next());
}

QTEST_GUILESS_MAIN(DatabaseTest)
#include "DatabaseTest.moc"
