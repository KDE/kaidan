// SPDX-FileCopyrightText: 2019 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2019 Filipe Azevedo <pasnox@gmail.com>
// SPDX-FileCopyrightText: 2022 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2022 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2023 Tibor Csötönyi <work@taibsu.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "Message.h"

// std
#include <utility>
// Qt
#include <QDomDocument>
#include <QFileInfo>
#include <QStringBuilder>
#include <QXmlStreamWriter>
// QXmpp
#include <QXmppBitsOfBinaryDataList.h>
#include <QXmppE2eeMetadata.h>
#include <QXmppEncryptedFileSource.h>
#include <QXmppFallback.h>
#include <QXmppFileMetadata.h>
#include <QXmppHttpFileSource.h>
#include <QXmppMixInvitation.h>
#include <QXmppNamespaces.h>
#include <QXmppThumbnail.h>
// Kaidan
#include "Algorithms.h"
#include "Globals.h"
#include "KaidanCoreLog.h"
#include "MediaUtils.h"
#include "MessageDb.h"
#include "QmlUtils.h"
#include "RosterModel.h"

using namespace Qt::StringLiterals;

using QXmpp::Namespace;
using QXmpp::namespaceUri;

QByteArray File::serialize() const
{
    QByteArray data;
    QXmlStreamWriter writer(&data);
    stored.toXml(&writer);
    return data;
}

void File::parse(const QByteArray &data)
{
    QDomDocument document;
    if (document.setContent(data, QDomDocument::ParseOption::UseNamespaceProcessing)) {
        if (auto parsed = QXmpp::FileSharing::StoredFile::fromDom(document.documentElement())) {
            stored = std::move(*parsed);
            return;
        }
    }
    qCWarning(KAIDAN_CORE_LOG) << "Could not parse the stored data of file" << id;
}

const QXmppFileMetadata &File::metadata() const
{
    return fileShare().metadata();
}

void File::updateMetadata(const std::function<void(QXmppFileMetadata &)> &update)
{
    auto metadata = fileShare().metadata();
    update(metadata);
    stored.uploaded.fileShare.setMetadata(metadata);
}

void File::setThumbnail(const QByteArray &data)
{
    updateMetadata([](QXmppFileMetadata &metadata) {
        metadata.setThumbnails({});
    });
    stored.uploaded.dataBlobs.clear();

    if (!data.isEmpty()) {
        stored.uploaded.addThumbnail(data, MediaUtils::mimeDatabase().mimeTypeForData(data), QImage::fromData(data).size());
    }
}

void File::setUploadedFile(const QXmpp::FileSharing::Uploaded &uploaded)
{
    const auto previousMetadata = metadata();
    stored.uploaded = uploaded;

    // chosen by the user
    updateMetadata([&](QXmppFileMetadata &metadata) {
        if (previousMetadata.filename()) {
            metadata.setFilename(previousMetadata.filename());
        }
        if (previousMetadata.description()) {
            metadata.setDescription(previousMetadata.description());
        }
    });
}

void File::setGeneratedMetadata(const QXmppFileShare &fileShare, const QXmppBitsOfBinaryDataList &dataBlobs)
{
    const auto &generated = fileShare.metadata();
    updateMetadata([&](QXmppFileMetadata &metadata) {
        metadata.setHashes(generated.hashes());
        if (generated.width() && generated.height()) {
            metadata.setWidth(generated.width());
            metadata.setHeight(generated.height());
        }
    });
    // also thumbnails of OMEMO Media Sharing, which are contained in a data URI
    if (const auto data = fileShare.thumbnailData(dataBlobs)) {
        setThumbnail(*data);
    }
}

bool File::hasSenderSources() const
{
    return !fileShare().httpSources().isEmpty() || std::ranges::any_of(fileShare().encryptedSources(), [](const QXmppEncryptedFileSource &source) {
        return !source.httpSources().isEmpty();
    });
}

QString File::_name() const
{
    const auto name = metadata().filename();
    if (transferOutgoing || !name) {
        return name.value_or(QString());
    }
    if (!localFilePath.isEmpty()) {
        return QFileInfo(localFilePath).fileName();
    }
    return QXmpp::FileSharing::safeFilename(metadata());
}

QString File::_description() const
{
    return metadata().description().value_or(QString());
}

QMimeType File::mimeType() const
{
    return metadata().mediaType().value_or(QMimeType());
}

QUrl File::downloadUrl() const
{
    if (const auto &httpSources = fileShare().httpSources(); !httpSources.isEmpty()) {
        return httpSources.constFirst().url();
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

bool File::awaitingSources() const
{
    return !transferOutgoing && !hasSenderSources() && !hasThirdPartySources() && !locallyAvailable();
}

QByteArray File::thumbnail() const
{
    return fileShare().thumbnailData(stored.uploaded.dataBlobs).value_or(QByteArray());
}

bool File::hasThumbnail() const
{
    return !thumbnail().isEmpty();
}

MessageType File::type() const
{
    return MediaUtils::messageType(mimeType());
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

QString File::formattedSize() const
{
    if (const auto size = metadata().size()) {
        return QmlUtils::formattedDataSize(*size);
    }

    if (const QFileInfo fileInfo(localFilePath); fileInfo.exists()) {
        return QmlUtils::formattedDataSize(fileInfo.size());
    }

    return {};
}

QString File::formattedDateTime() const
{
    if (const auto lastModified = metadata().lastModified(); lastModified && lastModified->isValid()) {
        return QLocale::system().toString(lastModified->toLocalTime(), QLocale::ShortFormat);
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

QXmppMessage Message::createStanza() const
{
    Q_ASSERT(isOwn);

    QXmppMessage message;
    if (isGroupChatMessage()) {
        message.setType(QXmppMessage::GroupChat);
    }
    message.setTo(chatJid);
    message.setStamp(timestamp);
    message.setIsSpoiler(isSpoiler);
    message.setSpoilerHint(spoilerHint);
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

    if (groupChatInvitation) {
        message.setMixInvitation(groupChatInvitation->toQXmpp());
    }

    return message;
}

void Message::addFiles(QXmppMessage &stanza) const
{
    QList<QXmppFileShare> sharedFiles;
    QXmppBitsOfBinaryDataList thumbnails;
    for (const auto &file : files) {
        auto [fileShare, dataBlobs] = file.stored.uploaded;
        sharedFiles.append(fileShare);
        thumbnails.append(dataBlobs);
    }
    stanza.setSharedFiles(sharedFiles);
    stanza.setBitsOfBinaryData(thumbnails);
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

bool Message::isSent() const
{
    return deliveryState == Enums::DeliveryState::Sent || deliveryState == Enums::DeliveryState::Delivered;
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
    auto mediaType = MediaUtils::messageType(files.front().mimeType());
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

QString Message::groupChatInvitationText() const
{
    return tr("Invitation to group %1", "%1 is the group JID").arg(groupChatInvitation->groupChatJid);
}

bool Message::Reply::operator==(const Reply &other) const
{
    return toJid == other.toJid && toGroupChatParticipantId == other.toGroupChatParticipantId && id == other.id && quote == other.quote;
}

#include "moc_Message.cpp"
