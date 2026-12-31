// SPDX-FileCopyrightText: 2026 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

// std
#include <numeric>
// Qt
#include <QDir>
#include <QTemporaryFile>
#include <QTest>
// QXmpp
#include <QXmppHttpFileSource.h>
// Kaidan
#include "FileSharingController.h"
#include "MediaUtils.h"
#include "Message.h"
#include "SystemUtils.h"
#include "Test.h"

constexpr qint64 MIB = 1024 * 1024;

static QList<File> createFiles(const QList<std::optional<qint64>> &sizes)
{
    QList<File> files;
    for (const auto &size : sizes) {
        File file;
        file.id = files.size() + 1;
        file.updateMetadata([&](QXmppFileMetadata &metadata) {
            metadata.setSize(size);
        });
        file.stored.uploaded.fileShare.setDisposition(QXmppFileShare::Inline);
        files.append(file);
    }
    return files;
}

class FileSharingControllerTest : public Test
{
    Q_OBJECT

private:
    Q_SLOT void automaticDownloads_data();
    Q_SLOT void automaticDownloads();
    Q_SLOT void automaticDownloadsOfAttachments();
    Q_SLOT void fetchingSize();
    Q_SLOT void deletingDownloadedFiles();
};

void FileSharingControllerTest::automaticDownloads_data()
{
    QTest::addColumn<QList<File>>("files");
    QTest::addColumn<QList<qint64>>("expected");

    QList<qint64> firstIds(20);
    std::iota(firstIds.begin(), firstIds.end(), 1);

    QTest::newRow("none") << QList<File>() << QList<qint64>();
    QTest::newRow("maximum-file-size") << createFiles({10 * MIB, 10 * MIB + 1, 1}) << QList<qint64>{1, 3};
    QTest::newRow("negative-size") << createFiles({-1, 1}) << QList<qint64>{2};
    QTest::newRow("maximum-count") << createFiles(QList<std::optional<qint64>>(21, 1)) << firstIds;
    // smaller files following a skipped one still fit
    QTest::newRow("maximum-message-size") << createFiles({10 * MIB, 10 * MIB, 10 * MIB, 10 * MIB, 9 * MIB, 2 * MIB, MIB, 1}) << QList<qint64>{1, 2, 3, 4, 5, 7};
    // files of unknown size count as files of the maximum size
    QTest::newRow("unknown-size") << createFiles(QList<std::optional<qint64>>(6, std::nullopt)) << QList<qint64>{1, 2, 3, 4, 5};
}

void FileSharingControllerTest::automaticDownloads()
{
    QFETCH(QList<File>, files);
    QFETCH(QList<qint64>, expected);

    QCOMPARE(FileSharingController::automaticallyDownloadedFileIds(files), expected);
}

void FileSharingControllerTest::automaticDownloadsOfAttachments()
{
    auto files = createFiles({1, 1});
    files.first().stored.uploaded.fileShare.setDisposition(QXmppFileShare::Attachment);
    QCOMPARE(FileSharingController::automaticallyDownloadedFileIds(files), QList<qint64>{2});
}

void FileSharingControllerTest::fetchingSize()
{
    // downloaded automatically, attachment, attachment with a size, attachment without sources,
    // downloaded attachment
    auto files = createFiles({std::nullopt, std::nullopt, 1, std::nullopt, std::nullopt});
    QTemporaryFile localFile;
    QVERIFY(localFile.open());
    files[4].localFilePath = localFile.fileName();
    for (auto &file : files) {
        if (file.id != 1) {
            file.stored.uploaded.fileShare.setDisposition(QXmppFileShare::Attachment);
        }
        if (file.id != 4) {
            file.stored.uploaded.fileShare.setHttpSources({QUrl(QStringLiteral("https://example.org/a"))});
        }
    }
    QCOMPARE(FileSharingController::fileIdsForFetchingSize(files), QList<qint64>{2});

    // The number of requests triggered by a message is limited.
    files = createFiles(QList<std::optional<qint64>>(100, std::nullopt));
    for (auto &file : files) {
        file.stored.uploaded.fileShare.setDisposition(QXmppFileShare::Attachment);
        file.stored.uploaded.fileShare.setHttpSources({QUrl(QStringLiteral("https://example.org/a"))});
    }
    QCOMPARE(FileSharingController::fileIdsForFetchingSize(files).size(), 20);
}

void FileSharingControllerTest::deletingDownloadedFiles()
{
    const auto directory = SystemUtils::downloadDirectory();
    QVERIFY(QDir().mkpath(directory));
    const auto createFile = [](const QString &path) {
        QFile file(path);
        return file.open(QIODevice::WriteOnly);
    };

    const auto downloadedFile = directory + QStringLiteral("/a.png");
    QVERIFY(createFile(downloadedFile));
    MediaUtils::deleteDownloadedFile(downloadedFile);
    QVERIFY(!QFile::exists(downloadedFile));

    // outside of the directory
    const auto otherFile = directory + QStringLiteral(".png");
    QVERIFY(createFile(otherFile));
    MediaUtils::deleteDownloadedFile(otherFile);
    QVERIFY(QFile::exists(otherFile));
    QVERIFY(QFile::remove(otherFile));
}

QTEST_GUILESS_MAIN(FileSharingControllerTest)
#include "FileSharingControllerTest.moc"
