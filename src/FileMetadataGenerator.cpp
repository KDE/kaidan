// SPDX-FileCopyrightText: 2026 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "FileMetadataGenerator.h"

// Qt
#include <QBuffer>
#include <QImage>
#include <QImageReader>
#include <QMediaPlayer>
#include <QMimeDatabase>
#include <QPainter>
#include <QPromise>
#include <QTimer>
#include <QVideoFrame>
#include <QVideoSink>
#include <QtConcurrentRun>
#ifdef HAVE_QTPDF
#include <QPdfDocument>
#endif
// QXmpp
#include <QXmppClient.h>
// Kaidan
#include "FutureUtils.h"
#include "Globals.h"
#include "MediaUtils.h"

using namespace std::chrono_literals;
using QXmpp::FileSharing::MetadataRequest;

namespace
{
// Larger thumbnails are not sent via OMEMO Media Sharing (XEP-0454).
constexpr qsizetype MAXIMUM_THUMBNAIL_BYTES = 8 * 1024;
// Audio and video files not loaded within that time are sent without their duration and thumbnail.
constexpr auto MEDIA_LOADING_TIMEOUT = 5s;

using Thumbnail = std::pair<QByteArray, QSize>;

enum class FileKind {
    Other,
    Image,
    Pdf,
    // audio or video, loaded via Qt Multimedia
    Media,
};

// Metadata generated in the thread pool
struct FileInfo {
    FileKind kind = FileKind::Other;
    std::optional<QSize> dimensions;
    Thumbnail thumbnail;
};

// Metadata of audio and video files
struct MediaInfo {
    std::optional<uint32_t> length;
    // frame used as thumbnail
    QVideoFrame frame;
};

QSize thumbnailSize(QSize size)
{
    if (size.width() <= THUMBNAIL_EDGE_PIXEL_COUNT && size.height() <= THUMBNAIL_EDGE_PIXEL_COUNT) {
        return size;
    }
    return size.scaled(THUMBNAIL_EDGE_PIXEL_COUNT, THUMBNAIL_EDGE_PIXEL_COUNT, Qt::KeepAspectRatio);
}

FileInfo readImage(const QString &filePath)
{
    FileInfo info;
    info.kind = FileKind::Image;

    QImageReader reader(filePath);
    reader.setAutoTransform(true);

    if (const auto size = reader.size(); size.isValid()) {
        // Decoding only the resolution of the thumbnail is much faster for formats such as JPEG.
        reader.setScaledSize(thumbnailSize(size));

        auto dimensions = size;
        if (reader.transformation() & QImageIOHandler::TransformationRotate90) {
            dimensions.transpose();
        }
        info.dimensions = dimensions;
    }

    const auto image = reader.read();
    if (image.isNull()) {
        return info;
    }

    // The size is not provided by all formats without reading the image.
    if (!info.dimensions) {
        info.dimensions = image.size();
    }
    info.thumbnail = FileMetadataGenerator::encodeThumbnail(image, MAXIMUM_THUMBNAIL_BYTES);
    return info;
}

#ifdef HAVE_QTPDF
FileInfo readPdf(const QString &filePath)
{
    FileInfo info;
    info.kind = FileKind::Pdf;

    QPdfDocument document;
    if (document.load(filePath) != QPdfDocument::Error::None || document.pageCount() < 1) {
        return info;
    }

    // The thumbnail shows the first page.
    if (const auto pageSize = document.pagePointSize(0).toSize(); !pageSize.isEmpty()) {
        info.thumbnail = FileMetadataGenerator::encodeThumbnail(document.render(0, thumbnailSize(pageSize)), MAXIMUM_THUMBNAIL_BYTES);
    }
    return info;
}
#endif

// Runs in the thread pool.
FileInfo readFile(const QString &filePath, const QString &mimeType)
{
    if (mimeType.startsWith(u"image/")) {
        return readImage(filePath);
    }
    if (mimeType.startsWith(u"video/") || mimeType.startsWith(u"audio/")) {
        FileInfo info;
        info.kind = FileKind::Media;
        return info;
    }
#ifdef HAVE_QTPDF
    if (mimeType == u"application/pdf") {
        return readPdf(filePath);
    }
#endif
    return {};
}

// Loads an audio or video file and its first frame. The file is decoded in the threads of Qt
// Multimedia. The future is finished on errors and after MEDIA_LOADING_TIMEOUT as well.
QFuture<MediaInfo> loadMedia(const QString &filePath, QObject *context)
{
    auto promise = std::make_shared<QPromise<MediaInfo>>();
    promise->start();
    auto future = promise->future();

    // Without an audio output, nothing is played back.
    auto *player = new QMediaPlayer(context);
    auto *sink = new QVideoSink(player);
    player->setVideoSink(sink);

    auto finish = [promise, player](const QVideoFrame &frame) {
        if (promise->future().isFinished()) {
            return;
        }

        MediaInfo info;
        info.frame = frame;
        if (const auto duration = player->duration(); duration > 0) {
            info.length = uint32_t(std::min<qint64>(duration, std::numeric_limits<uint32_t>::max()));
        }

        promise->addResult(std::move(info));
        promise->finish();

        player->stop();
        player->deleteLater();
    };

    QObject::connect(player, &QMediaPlayer::mediaStatusChanged, player, [player, finish](QMediaPlayer::MediaStatus status) {
        switch (status) {
        case QMediaPlayer::LoadedMedia:
            if (player->hasVideo()) {
                // The first frame is only decoded while playing.
                player->play();
            } else {
                finish({});
            }
            break;
        case QMediaPlayer::InvalidMedia:
        case QMediaPlayer::EndOfMedia:
            finish({});
            break;
        default:
            break;
        }
    });
    QObject::connect(player, &QMediaPlayer::errorOccurred, player, [finish]() {
        finish({});
    });
    QObject::connect(sink, &QVideoSink::videoFrameChanged, player, [finish](const QVideoFrame &frame) {
        if (frame.isValid()) {
            finish(frame);
        }
    });
    QTimer::singleShot(MEDIA_LOADING_TIMEOUT, player, [finish]() {
        finish({});
    });

    player->setSource(MediaUtils::localFileUrl(filePath));
    return future;
}

void addThumbnail(MetadataRequest &request, const Thumbnail &thumbnail)
{
    // Empty data is ignored.
    request.addThumbnail(thumbnail.first, QMimeDatabase().mimeTypeForName(QStringLiteral("image/jpeg")), thumbnail.second);
}
}

void FileMetadataGenerator::add(QXmppClient *client)
{
    client->hooks(client).add<QXmpp::FileSharing::GenerateMetadata>([client](MetadataRequest &request) {
        return generate(request, client);
    });
}

QXmppTask<void> FileMetadataGenerator::generate(MetadataRequest &request, QObject *context)
{
    // The request stays valid until the task has finished.
    const auto filePath = request.filePath();
    const auto info = co_await withContext(QtConcurrent::run(readFile, filePath, request.mediaType().name()), context);
    request.setDimensions(info.dimensions);
    addThumbnail(request, info.thumbnail);

    if (info.kind != FileKind::Media) {
        co_return;
    }

    const auto media = co_await withContext(loadMedia(filePath, context), context);
    request.setLength(media.length);

    if (!media.frame.isValid()) {
        co_return;
    }

    // Converting the frame and encoding the thumbnail is done in the thread pool.
    auto encodeFrame = [frame = media.frame]() {
        const auto image = frame.toImage();
        return std::pair{image.size(), encodeThumbnail(image, MAXIMUM_THUMBNAIL_BYTES)};
    };
    const auto [dimensions, thumbnail] = co_await withContext(QtConcurrent::run(encodeFrame), context);
    request.setDimensions(dimensions);
    addThumbnail(request, thumbnail);
}

std::pair<QByteArray, QSize> FileMetadataGenerator::encodeThumbnail(QImage image, qsizetype maximumBytes)
{
    if (image.isNull()) {
        return {};
    }

    image.setDevicePixelRatio(1);
    if (const auto size = thumbnailSize(image.size()); size != image.size()) {
        image = image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }

    if (image.hasAlphaChannel()) {
        // JPEG has no transparency, it would become black.
        QImage opaque(image.size(), QImage::Format_RGB32);
        opaque.fill(Qt::white);
        QPainter(&opaque).drawImage(0, 0, image);
        image = opaque;
    }

    while (!image.isNull()) {
        for (int quality : {85, 70, 50, 30}) {
            QByteArray data;
            QBuffer buffer(&data);
            buffer.open(QIODevice::WriteOnly);

            if (!image.save(&buffer, "JPEG", quality)) {
                return {};
            }
            if (data.size() <= maximumBytes) {
                return {data, image.size()};
            }
        }

        if (image.width() < 16 || image.height() < 16) {
            break;
        }
        image = image.scaled(image.size() / 2, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    return {};
}
