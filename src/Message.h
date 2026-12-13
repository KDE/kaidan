// SPDX-FileCopyrightText: 2019 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2019 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2022 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2023 Tibor Csötönyi <work@taibsu.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Qt
#include <QCoreApplication>
#include <QImage>
#include <QMimeType>
#include <QUrl>
#include <QtQml/qqmlregistration.h>
// QXmpp
#include <QXmppGlobal.h>
#include <QXmppHash.h>
#include <QXmppMessage.h>
// Kaidan
#include "Enums.h"

class QGeoCoordinate;

using namespace Enums;

struct FileHash {
    qint64 dataId = 0;
    QXmpp::HashAlgorithm hashType;
    QByteArray hashValue;

    QXmppHash toQXmpp() const;

    bool operator==(const FileHash &other) const = default;
};

struct HttpSource {
    qint64 fileId = 0;
    QUrl url;

    QXmppHttpFileSource toQXmpp() const;

    bool operator==(const HttpSource &other) const = default;
};

struct EncryptedSource {
    qint64 fileId = 0;
    QUrl url;
    QXmpp::Cipher cipher;
    QByteArray key;
    QByteArray iv;
    std::optional<qint64> encryptedDataId;
    QList<FileHash> encryptedHashes;

    QXmppEncryptedFileSource toQXmpp() const;

    bool operator==(const EncryptedSource &other) const = default;
};

struct File {
    Q_GADGET
    Q_PROPERTY(QString fileId READ fileId CONSTANT)
    Q_PROPERTY(qint64 fileGroupId MEMBER fileGroupId)
    Q_PROPERTY(QString name READ _name CONSTANT)
    Q_PROPERTY(QString description READ _description CONSTANT)
    Q_PROPERTY(QString mimeTypeName READ mimeTypeName CONSTANT)
    Q_PROPERTY(QString mimeTypeIcon READ mimeTypeIcon CONSTANT)
    Q_PROPERTY(QString formattedSize READ formattedSize CONSTANT)
    Q_PROPERTY(QDateTime lastModified MEMBER lastModified)
    Q_PROPERTY(bool displayInline READ displayInline CONSTANT)
    Q_PROPERTY(QUrl downloadUrl READ downloadUrl CONSTANT)
    Q_PROPERTY(bool locallyAvailable READ locallyAvailable CONSTANT)
    Q_PROPERTY(QString localFilePath MEMBER localFilePath)
    Q_PROPERTY(QUrl localFileUrl READ localFileUrl CONSTANT)
    Q_PROPERTY(QString externalId MEMBER externalId)
    Q_PROPERTY(bool hasThumbnail READ hasThumbnail CONSTANT)
    Q_PROPERTY(QSize dimensions READ dimensions CONSTANT)
    Q_PROPERTY(Enums::MessageType type READ type CONSTANT)
    Q_PROPERTY(QString details READ details CONSTANT)
    Q_PROPERTY(bool isNew MEMBER isNew)
    Q_PROPERTY(bool transferOutgoing MEMBER transferOutgoing CONSTANT)
    Q_PROPERTY(TransferState transferState MEMBER transferState CONSTANT)

public:
    enum class TransferState {
        Pending,
        Transferring,
        CanceledByUser,
        Failed,
        Done,
    };
    Q_ENUM(TransferState)

    qint64 id = 0;
    qint64 fileGroupId = 0;
    std::optional<QString> name;
    std::optional<QString> description;
    QMimeType mimeType;
    std::optional<qint64> size;
    std::optional<uint32_t> width;
    std::optional<uint32_t> height;
    QDateTime lastModified;
    std::optional<QXmppFileShare::Disposition> disposition;
    QString localFilePath;
    QString externalId;
    QList<FileHash> hashes;
    QByteArray thumbnail;
    QList<HttpSource> httpSources;
    QList<EncryptedSource> encryptedSources;
    bool isNew = false;
    bool transferOutgoing = false;
    TransferState transferState = TransferState::Pending;

    [[nodiscard]] QXmppFileShare toQXmpp() const;

    bool operator==(const File &other) const = default;

    [[nodiscard]] QString _name() const
    {
        return name.value_or(QString());
    }
    [[nodiscard]] QString _description() const
    {
        return description.value_or(QString());
    }
    [[nodiscard]] QString mimeTypeName() const
    {
        return mimeType.name();
    }
    [[nodiscard]] QString mimeTypeIcon() const
    {
        return mimeType.genericIconName();
    }
    [[nodiscard]] qint64 _size() const
    {
        return size.value_or(-1);
    }
    [[nodiscard]] bool displayInline() const
    {
        return disposition != QXmppFileShare::Disposition::Attachment;
    }
    [[nodiscard]] QUrl downloadUrl() const;
    [[nodiscard]] bool locallyAvailable() const;
    [[nodiscard]] QUrl localFileUrl() const;
    [[nodiscard]] bool hasThumbnail() const;
    [[nodiscard]] QSize dimensions() const;
    [[nodiscard]] Enums::MessageType type() const;
    [[nodiscard]] QString fileId() const
    {
        return QString::number(id);
    }
    [[nodiscard]] QString details() const;
    [[nodiscard]] QString formattedSize() const;
    [[nodiscard]] QString formattedDateTime() const;
};

class MessageReactionDeliveryState
{
    Q_GADGET

public:
    enum Enum {
        PendingAddition,
        PendingRemovalAfterSent,
        PendingRemovalAfterDelivered,
        ErrorOnAddition,
        ErrorOnRemovalAfterSent,
        ErrorOnRemovalAfterDelivered,
        Sent,
        Delivered,
    };
    Q_ENUM(Enum)
};

struct MessageReaction {
    Q_GADGET
    Q_PROPERTY(QString emoji MEMBER emoji)
    Q_PROPERTY(MessageReactionDeliveryState::Enum deliveryState MEMBER deliveryState)

public:
    QString emoji;
    MessageReactionDeliveryState::Enum deliveryState = MessageReactionDeliveryState::Delivered;

    bool operator==(const MessageReaction &other) const = default;
};

struct MessageReactionSender {
    QDateTime latestTimestamp;
    QList<MessageReaction> reactions;

    bool operator==(const MessageReactionSender &other) const = default;
};

struct GroupChatInvitation {
    QString inviterJid;
    QString inviteeJid;
    QString groupChatJid;
    QString token;

    [[nodiscard]] QXmppMixInvitation toQXmpp() const;

    bool operator==(const GroupChatInvitation &other) const = default;
};

class Message
{
    Q_GADGET
    Q_DECLARE_TR_FUNCTIONS(Message)

    Q_PROPERTY(QString referenceId READ referenceId CONSTANT)
    Q_PROPERTY(bool isOwn MEMBER isOwn CONSTANT)
    Q_PROPERTY(QString groupChatSenderId MEMBER groupChatSenderId CONSTANT)
    Q_PROPERTY(QString groupChatSenderJid MEMBER groupChatSenderJid CONSTANT)
    Q_PROPERTY(QString groupChatSenderName MEMBER groupChatSenderName CONSTANT)
    Q_PROPERTY(QString formattedTimestamp READ formattedTimestamp CONSTANT)
    Q_PROPERTY(bool isEncrypted READ isEncrypted CONSTANT)
    Q_PROPERTY(DeliveryState deliveryState MEMBER deliveryState CONSTANT)
    Q_PROPERTY(QString body MEMBER m_body CONSTANT)

public:
    enum class TrustLevel {
        Untrusted,
        Trusted,
        Authenticated,
    };
    Q_ENUM(TrustLevel)

    // State of an own message's retraction that has not been sent yet
    enum class RetractionState {
        None,
        Pending,
        Error,
    };

    struct Reply {
        // Empty for a reply to an own message in a normal chat or for a reply in an anonymous group
        // chat.
        QString toJid;
        // Empty in a normal chat or for a reply to an own message in a group chat.
        QString toGroupChatParticipantId;
        // Empty for a reply to an own message in a group chat.
        QString toGroupChatParticipantName;
        QString id;
        QString quote;

        bool operator==(const Reply &other) const;
    };

    /**
     * Compares another @c Message with this. Only attributes that are saved in the
     * database are checked.
     */
    bool operator==(const Message &m) const = default;
    bool operator!=(const Message &m) const = default;

    QString accountJid;
    QString chatJid;
    bool isOwn = false;
    QString groupChatSenderId;
    QString groupChatSenderJid;
    QString groupChatSenderName;
    QString id;
    QString originId;
    QString stanzaId;
    QString replaceId;
    std::optional<Reply> reply;
    QDateTime timestamp;
    // End-to-end encryption used for this message.
    QXmpp::EncryptionMethod encryption = QXmpp::NoEncryption;
    // ID of this message's sender's public long-term end-to-end encryption key.
    QByteArray senderKey;
    QXmpp::TrustLevel preciseTrustLevel = QXmpp::TrustLevel::Undecided;
    // Delivery state of the message, like if it was sent successfully or if it was already delivered
    DeliveryState deliveryState = DeliveryState::Sent;
    bool isSpoiler = false;
    QString spoilerHint;
    std::optional<qint64> fileGroupId;
    QList<File> files;
    QXmppMessage::Marker marker = QXmppMessage::NoMarker;
    QString markerId;
    bool receiptRequested = false;
    // IDs (JIDs or group chat participant IDs) of senders mapped to the senders
    QMap<QString, MessageReactionSender> reactionSenders;
    std::optional<GroupChatInvitation> groupChatInvitation;
    // Text description of an error if it ever happened to the message or its retraction
    QString errorText;
    RetractionState retractionState = RetractionState::None;
    bool marked = false;
    // True if the message's content and related data such as files have been removed locally.
    bool removed = false;

    [[nodiscard]] QXmppMessage toQXmpp() const;
    [[nodiscard]] QList<QXmppMessage> fileFallbackMessages() const;

    QString referenceId() const;
    QString senderJid() const;
    bool isEncrypted() const;
    bool isGroupChatMessage() const;

    /**
     * Returns whether this message may be corrected or retracted by its author within
     * MAX_MESSAGE_MODIFICATION_DAYS.
     *
     * MAX_MESSAGE_MODIFICATION_COUNT is checked by MessageDb::_isMessageModifiable().
     */
    bool isModifiable(bool modifiedByOwnUser, const QDateTime &referenceTime) const;

    const QString &body() const;
    void setPreparedBody(const QString &preparedBody);
    void setUnpreparedBody(const QString &unpreparedBody);

    // Text to be shown for the user depending on the message's content
    QString text() const;

    // Preview of the message in pure text form (used in the contact list for the
    // last message for example)
    QString previewText() const;

    QGeoCoordinate geoCoordinate() const;

    TrustLevel trustLevel() const;

    [[nodiscard]] QString formattedTimestamp() const;

private:
    void toQXmppBase(QXmppMessage &message) const;
    bool fileFallbackIncludedInMainMessage() const;
    static bool addFileFallbackMessageBase(QXmppMessage &message, const File &file);
    QString groupChatInvitationText() const;

    QString m_body;
};

enum class MessageOrigin : quint8 {
    Stream,
    UserInput,
    MamInitial,
    MamCatchUp,
    MamBacklog,
};

namespace FileQmlEnums
{
Q_NAMESPACE
QML_FOREIGN_NAMESPACE(File)
QML_NAMED_ELEMENT(File)
}

namespace MessageReactionDeliveryStateQmlEnums
{
Q_NAMESPACE
QML_FOREIGN_NAMESPACE(MessageReactionDeliveryState)
QML_NAMED_ELEMENT(MessageReactionDeliveryState)
}

namespace MessageQmlEnums
{
Q_NAMESPACE
QML_FOREIGN_NAMESPACE(Message)
QML_NAMED_ELEMENT(Message)
}
