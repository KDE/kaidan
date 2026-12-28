// SPDX-FileCopyrightText: 2019 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2019 Filipe Azevedo <pasnox@gmail.com>
// SPDX-FileCopyrightText: 2022 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2022 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2023 Tibor Csötönyi <work@taibsu.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Message.h"

// Qt
#include <QFileInfo>
#include <QStringBuilder>
// QXmpp
#include <QXmppBitsOfBinaryContentId.h>
#include <QXmppBitsOfBinaryData.h>
#include <QXmppBitsOfBinaryDataList.h>
#include <QXmppE2eeMetadata.h>
#include <QXmppEncryptedFileSource.h>
#include <QXmppFallback.h>
#include <QXmppFileMetadata.h>
#include <QXmppHttpFileSource.h>
#include <QXmppMixInvitation.h>
#include <QXmppNamespaces.h>
#include <QXmppOutOfBandUrl.h>
#include <QXmppThumbnail.h>
// Kaidan
#include "Algorithms.h"
#include "Globals.h"
#include "MediaUtils.h"
#include "QmlUtils.h"
#include "RosterModel.h"

using QXmpp::Namespace;
using QXmpp::namespaceUri;

QXmppHash FileHash::toQXmpp() const
{
    QXmppHash hash;
    hash.setAlgorithm(hashType);
    hash.setHash(hashValue);
    return hash;
}

QXmppHttpFileSource HttpSource::toQXmpp() const
{
    QXmppHttpFileSource source;
    source.setUrl(url);
    return source;
}

QXmppEncryptedFileSource EncryptedSource::toQXmpp() const
{
    QXmppHttpFileSource encryptedHttpSource;
    encryptedHttpSource.setUrl(url);

    QXmppEncryptedFileSource source;
    source.setHttpSources({encryptedHttpSource});
    source.setCipher(cipher);
    source.setIv(iv);
    source.setKey(key);
    source.setHashes(transform(encryptedHashes, [](const auto &fileHash) {
        return fileHash.toQXmpp();
    }));
    return source;
}

QXmppFileShare File::toQXmpp() const
{
    QXmppFileMetadata metadata;
    metadata.setFilename(name);
    metadata.setDescription(description);
    metadata.setMediaType(mimeType);
    metadata.setHashes(transform(hashes, [](const FileHash &fileHash) {
        return fileHash.toQXmpp();
    }));
    metadata.setLastModified(lastModified);
    metadata.setMediaType(mimeType);
    metadata.setSize(size);
    metadata.setWidth(width);
    metadata.setHeight(height);

    const auto thumbnailImage = QImage::fromData(thumbnail);

    QXmppThumbnail thumb;
    thumb.setMediaType(MediaUtils::mimeDatabase().mimeTypeForData(thumbnail));
    thumb.setUri(QXmppBitsOfBinaryData::fromByteArray(thumbnail).cid().toCidUrl());
    thumb.setWidth(thumbnailImage.width());
    thumb.setHeight(thumbnailImage.height());
    metadata.setThumbnails({thumb});

    QXmppFileShare fs;
    fs.setDisposition(disposition);
    fs.setMetadata(metadata);
    fs.setId(externalId);
    fs.setHttpSources(transform(httpSources, [](const HttpSource &fileSource) {
        return fileSource.toQXmpp();
    }));
    fs.setEncryptedSourecs(transform(encryptedSources, [](const EncryptedSource &fileSource) {
        return fileSource.toQXmpp();
    }));
    return fs;
}

QUrl File::downloadUrl() const
{
    if (!httpSources.isEmpty()) {
        return httpSources.front().url;
    }
    // don't use encrypted source urls (can't be opened externally)
    return {};
}

bool File::locallyAvailable() const
{
    return MediaUtils::localFileAvailable(localFilePath);
}

QUrl File::localFileUrl() const
{
    if (locallyAvailable()) {
        return MediaUtils::localFileUrl(localFilePath);
    }

    return QUrl();
}

bool File::hasThumbnail() const
{
    return !thumbnail.isEmpty();
}

MessageType File::type() const
{
    return MediaUtils::messageType(mimeType);
}

QString File::details() const
{
    const auto sizeText = formattedSize();
    const auto dateTime = formattedDateTime();

    if (sizeText.isEmpty() && dateTime.isEmpty()) {
        return QObject::tr("No information");
    }

    if (sizeText.isEmpty()) {
        return dateTime;
    }

    if (dateTime.isEmpty()) {
        return sizeText;
    }

    return QStringLiteral("%1, %2").arg(sizeText, dateTime);
}

QString File::mimeTypeIcon() const
{
    return MediaUtils::iconName(mimeType);
}

QString File::formattedSize() const
{
    if (size) {
        return QmlUtils::formattedDataSize(*size);
    }

    if (const QFileInfo fileInfo(localFilePath); fileInfo.exists()) {
        return QmlUtils::formattedDataSize(fileInfo.size());
    }

    return {};
}

QString File::formattedDateTime() const
{
    if (lastModified.isValid()) {
        return QLocale::system().toString(lastModified.toLocalTime(), QLocale::ShortFormat);
    }

    return {};
}

QXmppMixInvitation GroupChatInvitation::toQXmpp() const
{
    QXmppMixInvitation mixInvitation;

    mixInvitation.setInviterJid(inviterJid);
    mixInvitation.setInviteeJid(inviteeJid);
    mixInvitation.setChannelJid(groupChatJid);
    mixInvitation.setToken(token);

    return mixInvitation;
}

QXmppMessage Message::toQXmpp() const
{
    QXmppMessage message;
    toQXmppBase(message);

    message.setId(id);
    message.setOriginId(originId);
    message.setReplaceId(replaceId);

    if (reply) {
        QXmpp::Reply qxmppReply;

        auto &toJid = reply->toJid;
        auto &toGroupChatParticipantId = reply->toGroupChatParticipantId;

        // "toJid" and "toGroupChatParticipantId" are empty if the reply is to an own message.
        if (toJid.isEmpty() && toGroupChatParticipantId.isEmpty()) {
            if (isGroupChatMessage()) {
                qxmppReply.to = RosterModel::instance()->item(accountJid, chatJid)->groupChatParticipantId;
            } else {
                qxmppReply.to = accountJid;
            }
        } else {
            qxmppReply.to = isGroupChatMessage() ? reply->toGroupChatParticipantId : reply->toJid;
        }

        qxmppReply.id = reply->id;

        message.setReply(qxmppReply);

        if (!reply->quote.isEmpty()) {
            const auto quote = QmlUtils::quote(reply->quote);

            message.setBody(quote + m_body);
            message.setFallbackMarkers({QXmppFallback{
                namespaceUri(Namespace::Reply0),
                {QXmppFallback::Reference{QXmppFallback::Body, QXmppFallback::Range{0, uint32_t(quote.size())}}},
            }});
        } else {
            message.setBody(m_body);
        }
    } else {
        message.setBody(m_body);
    }

    message.setMarkable(true);
    message.setMarker(marker);
    message.setMarkerId(markerId);
    message.setReceiptRequested(!isGroupChatMessage());

    // attached files
    message.setSharedFiles(transform(files, [](const File &file) {
        return file.toQXmpp();
    }));

    // attach data for thumbnails
    message.setBitsOfBinaryData(transform(files, [](const File &file) {
        return QXmppBitsOfBinaryData::fromByteArray(file.thumbnail);
    }));

    // compat for clients without Stateless File Sharing
    if (fileFallbackIncludedInMainMessage()) {
        addFileFallbackMessageBase(message, files.first());
    }

    if (groupChatInvitation) {
        message.setMixInvitation(groupChatInvitation->toQXmpp());
    }

    return message;
}

QList<QXmppMessage> Message::fileFallbackMessages() const
{
    if (files.isEmpty() || fileFallbackIncludedInMainMessage()) {
        return {};
    }

    int i = 0;
    return transformFilter(files, [this, &i](const File &file) -> std::optional<QXmppMessage> {
        QXmppMessage message;

        if (addFileFallbackMessageBase(message, file)) {
            toQXmppBase(message);

            const QString extendedId = id + u'_' + QString::number(++i);

            message.setId(extendedId);
            message.setOriginId(extendedId);
            message.setAttachId(id);

            return message;
        }

        return {};
    });
}

QString Message::referenceId() const
{
    // The ID this message is referenced by when reacting to / replying to / retracting it,
    // following XEP-0359 as required by XEP-0444, XEP-0461 and XEP-0424.

    // A correction overwrites id/originId/stanzaId in place (see
    // MessageController::handleCorrection), so replaceId is the only handle left on the original.
    if (!replaceId.isEmpty()) {
        return replaceId;
    }

    // Only group chats assign a stanza ID both parties see. In a one-to-one chat the only one
    // available is added by the own server via MAM/carbons and is invisible to the contact.
    if (!stanzaId.isEmpty() && isGroupChatMessage()) {
        return stanzaId;
    }

    // TODO: Without an origin ID and a message ID, the message cannot be referenced at all. Return
    // an empty string here and disable the actions requiring it, once MessageController stops
    // generating a message ID if there is none.
    if (!originId.isEmpty()) {
        return originId;
    }

    return id;
}

QString Message::senderJid() const
{
    if (isOwn) {
        return accountJid;
    }

    if (isGroupChatMessage()) {
        return groupChatSenderJid;
    }

    return chatJid;
}

bool Message::isEncrypted() const
{
    return encryption != QXmpp::NoEncryption;
}

bool Message::isGroupChatMessage() const
{
    return !groupChatSenderId.isEmpty();
}

bool Message::isModifiable(bool modifiedByOwnUser, const QDateTime &referenceTime) const
{
    if (isOwn != modifiedByOwnUser) {
        return false;
    }

    return timestamp >= referenceTime.addDays(-MAX_MESSAGE_MODIFICATION_DAYS);
}

const QString &Message::body() const
{
    return m_body;
}

void Message::setPreparedBody(const QString &preparedBody)
{
    m_body = preparedBody;
}

void Message::setUnpreparedBody(const QString &unpreparedBody)
{
    // Remove all leading/trailing whitespace to not display/store useless characters.
    m_body = unpreparedBody.trimmed();

    // Shorten the body to prevent denial-of-service attacks.
    m_body.truncate(MESSAGE_MAX_CHARS);
}

QString Message::text() const
{
    if (groupChatInvitation) {
        return groupChatInvitationText();
    }

    return m_body;
}

QString Message::previewText() const
{
    if (isSpoiler) {
        if (spoilerHint.isEmpty()) {
            return tr("Spoiler");
        }
        return spoilerHint;
    }

    if (groupChatInvitation) {
        return groupChatInvitationText();
    }

    if (geoCoordinate().isValid()) {
        return tr("Location");
    }

    if (files.isEmpty()) {
        return m_body;
    }

    // Use first file for detection (could be improved with more complex logic)
    auto mediaType = MediaUtils::messageType(files.front().mimeType);
    auto mediaPreviewText = MediaUtils::mediaTypeName(mediaType);

    if (!m_body.isEmpty()) {
        return mediaPreviewText % QStringLiteral(": ") % m_body;
    }

    return mediaPreviewText;
}

QGeoCoordinate Message::geoCoordinate() const
{
    return QmlUtils::geoCoordinate(m_body);
}

QString Message::formattedTimestamp() const
{
    if (timestamp.isValid()) {
        return QLocale::system().toString(timestamp.toLocalTime(), QLocale::ShortFormat);
    }

    return {};
}

Message::TrustLevel Message::trustLevel() const
{
    if (preciseTrustLevel == QXmpp::TrustLevel::Authenticated) {
        return Message::TrustLevel::Authenticated;
    }

    if ((QXmpp::TrustLevel::AutomaticallyTrusted | QXmpp::TrustLevel::ManuallyTrusted).testFlag(preciseTrustLevel)) {
        return Message::TrustLevel::Trusted;
    }

    return Message::TrustLevel::Untrusted;
}

void Message::toQXmppBase(QXmppMessage &message) const
{
    if (isGroupChatMessage()) {
        message.setType(QXmppMessage::GroupChat);
    }

    Q_ASSERT(isOwn);

    message.setTo(chatJid);
    message.setStamp(timestamp);
    message.setIsSpoiler(isSpoiler);
    message.setSpoilerHint(spoilerHint);
}

bool Message::fileFallbackIncludedInMainMessage() const
{
    return files.size() == 1 && m_body.isEmpty();
}

bool Message::addFileFallbackMessageBase(QXmppMessage &message, const File &file)
{
    const auto httpSources = file.httpSources;
    const auto encryptedSources = file.encryptedSources;

    if (httpSources.isEmpty() && encryptedSources.isEmpty()) {
        return false;
    }

    QString url;

    if (encryptedSources.isEmpty()) {
        url = httpSources.first().url.toString();
    } else {
        url = encryptedSources.first().url.toString();
    }

    QXmppOutOfBandUrl oobUrl;
    oobUrl.setUrl(url);
    oobUrl.setDescription(file.description);

    message.setBody(url);
    message.setOutOfBandUrls({oobUrl});
    message.setFallbackMarkers({QXmppFallback{
        namespaceUri(Namespace::StatelessFileSharing0),
        {QXmppFallback::Reference{QXmppFallback::Body, {}}},
    }});

    return true;
}

QString Message::groupChatInvitationText() const
{
    return tr("Invitation to group %1", "%1 is the group JID").arg(groupChatInvitation->groupChatJid);
}

bool Message::Reply::operator==(const Reply &other) const
{
    return toJid == other.toJid && toGroupChatParticipantId == other.toGroupChatParticipantId && id == other.id && quote == other.quote;
}

#include "moc_Message.cpp"
