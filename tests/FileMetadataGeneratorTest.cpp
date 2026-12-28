// SPDX-FileCopyrightText: 2026 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

// Qt
#include <QBuffer>
#include <QImage>
#include <QMimeDatabase>
#include <QPainter>
#include <QProcess>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#ifdef HAVE_QTPDF
#include <QPdfWriter>
#endif
// Kaidan
#include "FileMetadataGenerator.h"
#include "Globals.h"
#include "Test.h"

using namespace Qt::StringLiterals;
using QXmpp::FileSharing::MetadataRequest;

class FileMetadataGeneratorTest : public Test
{
    Q_OBJECT

private:
    Q_SLOT void initTestCase();
    Q_SLOT void testImage();
    Q_SLOT void testTransparentImage();
    Q_SLOT void testPdf();
    Q_SLOT void testVideo();
    Q_SLOT void testAudio();
    Q_SLOT void testOtherFile();
    Q_SLOT void testThumbnailLimit();

    MetadataRequest generate(const QString &filePath);
    void createWithFfmpeg(const QString &filePath, const QStringList &input);

    QTemporaryDir m_dir;
};

void FileMetadataGeneratorTest::initTestCase()
{
    QVERIFY(m_dir.isValid());
}

MetadataRequest FileMetadataGeneratorTest::generate(const QString &filePath)
{
    // QXmpp determines the type of sent files
    MetadataRequest request(filePath, QMimeDatabase().mimeTypeForFile(filePath));
    auto task = FileMetadataGenerator::generate(request, this);
    [&]() {
        QTRY_VERIFY_WITH_TIMEOUT(task.isFinished(), 10000);
    }();
    return request;
}

void FileMetadataGeneratorTest::createWithFfmpeg(const QString &filePath, const QStringList &input)
{
    if (QStandardPaths::findExecutable(u"ffmpeg"_s).isEmpty()) {
        QSKIP("ffmpeg is needed for creating the file");
    }
    QProcess ffmpeg;
    ffmpeg.start(u"ffmpeg"_s, QStringList{u"-loglevel"_s, u"error"_s, u"-y"_s} + input + QStringList{filePath});
    QVERIFY(ffmpeg.waitForFinished(30000));
    QCOMPARE(ffmpeg.exitCode(), 0);
}

void FileMetadataGeneratorTest::testImage()
{
    const auto filePath = m_dir.filePath(u"image.jpg"_s);
    QImage image(300, 200, QImage::Format_RGB32);
    image.fill(Qt::red);
    QVERIFY(image.save(filePath));

    const auto request = generate(filePath);
    QCOMPARE(request.dimensions(), QSize(300, 200));
    QVERIFY(!request.length());
    QCOMPARE(request.thumbnails().size(), 1);

    const auto thumbnail = request.thumbnails().constFirst();
    QCOMPARE(thumbnail.mediaType.name(), u"image/jpeg"_s);
    QCOMPARE(thumbnail.dimensions, QSize(THUMBNAIL_EDGE_PIXEL_COUNT, THUMBNAIL_EDGE_PIXEL_COUNT * 2 / 3));
    QCOMPARE(QImage::fromData(thumbnail.data).size(), thumbnail.dimensions);
}

void FileMetadataGeneratorTest::testTransparentImage()
{
    const auto filePath = m_dir.filePath(u"transparent.png"_s);
    QImage image(20, 20, QImage::Format_ARGB32);
    image.fill(Qt::transparent);
    QVERIFY(image.save(filePath));

    const auto request = generate(filePath);
    QCOMPARE(request.dimensions(), QSize(20, 20));
    QCOMPARE(request.thumbnails().size(), 1);

    // JPEG has no transparency, so the background becomes white instead of black.
    const auto thumbnail = QImage::fromData(request.thumbnails().constFirst().data);
    QCOMPARE(thumbnail.size(), QSize(20, 20));
    QVERIFY(qGray(thumbnail.pixel(10, 10)) > 240);
}

void FileMetadataGeneratorTest::testPdf()
{
#ifdef HAVE_QTPDF
    const auto filePath = m_dir.filePath(u"document.pdf"_s);
    {
        QPdfWriter writer(filePath);
        writer.setPageSize(QPageSize(QPageSize::A4));
        QPainter painter(&writer);
        painter.drawText(100, 100, u"Kaidan"_s);
    }

    const auto request = generate(filePath);
    QVERIFY(!request.dimensions());
    QCOMPARE(request.thumbnails().size(), 1);

    // A4 is higher than wide.
    const auto size = request.thumbnails().constFirst().dimensions;
    QCOMPARE(size.height(), THUMBNAIL_EDGE_PIXEL_COUNT);
    QVERIFY(size.width() < size.height());
#else
    QSKIP("Qt PDF is not available");
#endif
}

void FileMetadataGeneratorTest::testVideo()
{
    const auto filePath = m_dir.filePath(u"video.mp4"_s);
    createWithFfmpeg(filePath, {u"-f"_s, u"lavfi"_s, u"-i"_s, u"testsrc=size=320x240:rate=10"_s, u"-t"_s, u"2"_s, u"-pix_fmt"_s, u"yuv420p"_s});

    const auto request = generate(filePath);
    QCOMPARE(request.dimensions(), QSize(320, 240));
    QVERIFY(request.length());
    QVERIFY(qAbs(int(*request.length()) - 2000) < 200);
    QCOMPARE(request.thumbnails().size(), 1);
    QCOMPARE(request.thumbnails().constFirst().dimensions, QSize(320, 240).scaled(THUMBNAIL_EDGE_PIXEL_COUNT, THUMBNAIL_EDGE_PIXEL_COUNT, Qt::KeepAspectRatio));
}

void FileMetadataGeneratorTest::testAudio()
{
    const auto filePath = m_dir.filePath(u"audio.ogg"_s);
    createWithFfmpeg(filePath, {u"-f"_s, u"lavfi"_s, u"-i"_s, u"sine=frequency=440:duration=3"_s});

    const auto request = generate(filePath);
    QVERIFY(!request.dimensions());
    QVERIFY(request.length());
    QVERIFY(qAbs(int(*request.length()) - 3000) < 200);
    QVERIFY(request.thumbnails().isEmpty());
}

void FileMetadataGeneratorTest::testOtherFile()
{
    const auto filePath = m_dir.filePath(u"text.txt"_s);
    QFile file(filePath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write("text");
    file.close();

    const auto request = generate(filePath);
    QVERIFY(!request.dimensions());
    QVERIFY(!request.length());
    QVERIFY(request.thumbnails().isEmpty());
}

// Thumbnails are compressed more or scaled down to fit into the limit.
void FileMetadataGeneratorTest::testThumbnailLimit()
{
    QImage noise(THUMBNAIL_EDGE_PIXEL_COUNT, THUMBNAIL_EDGE_PIXEL_COUNT, QImage::Format_RGB32);
    auto *random = QRandomGenerator::global();
    for (int y = 0; y < noise.height(); ++y) {
        for (int x = 0; x < noise.width(); ++x) {
            noise.setPixel(x, y, random->generate());
        }
    }

    const auto [data, size] = FileMetadataGenerator::encodeThumbnail(noise, 1000);
    QVERIFY(!data.isEmpty());
    QVERIFY(data.size() <= 1000);
    QCOMPARE(QImage::fromData(data).size(), size);
    QVERIFY(FileMetadataGenerator::encodeThumbnail(QImage(), 1000).first.isEmpty());
}

QTEST_MAIN(FileMetadataGeneratorTest)
#include "FileMetadataGeneratorTest.moc"
