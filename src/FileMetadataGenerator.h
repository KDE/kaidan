// SPDX-FileCopyrightText: 2026 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// QXmpp
#include <QXmppFileSharingManager.h>
#include <QXmppTask.h>

class QXmppClient;
class QImage;

/**
 * Generates the metadata of sent files, i.e., the dimensions of images and videos, the durations
 * of audio and video files and thumbnails of images, videos and PDF documents.
 *
 * Images and PDF documents are read in the thread pool. Audio and video files are loaded via
 * Qt Multimedia, which decodes them in its own threads, and only the frame used as thumbnail is
 * converted in the thread pool. Thus, the thread of the client is not blocked.
 */
namespace FileMetadataGenerator
{
// Adds a handler of QXmpp::FileSharing::GenerateMetadata to the client.
void add(QXmppClient *client);

// Generates the metadata of the file of the request. The task always finishes unless the context
// object is destroyed.
QXmppTask<void> generate(QXmpp::FileSharing::MetadataRequest &request, QObject *context);

// Returns the image scaled to the size of thumbnails and encoded as JPEG with at most maximumBytes.
std::pair<QByteArray, QSize> encodeThumbnail(QImage image, qsizetype maximumBytes);
}
