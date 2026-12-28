// SPDX-FileCopyrightText: 2022 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2022 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2023 Filipe Azevedo <pasnox@gmail.com>
// SPDX-FileCopyrightText: 2024 Filipe Azevedo <pasnox@gmail.com>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "MessageComposition.h"

// Qt
#include <QFileDialog>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QImageReader>
// KDE
#include <KFileItem>
#include <KIO/PreviewJob>
// QXmpp
#include <QXmppUtils.h>
// Kaidan
#include "Account.h"
#include "Algorithms.h"
#include "ChatController.h"
#include "FileSharingController.h"
#include "GroupChatUser.h"
#include "GroupChatUserDb.h"
#include "ImageProvider.h"
#include "MainController.h"
#include "MediaUtils.h"
#include "MessageController.h"
#include "MessageDb.h"
#include "QmlUtils.h"
#include "RosterModel.h"

MessageComposition::MessageComposition()
    : m_fileSelectionModel(new FileSelectionModel(this))
{
    connect(qGuiApp, &QGuiApplication::aboutToQuit, this, [this]() {
        saveDraft();
    });
}

void MessageComposition::setChatController(ChatController *chatController)
{
    if (m_chatController != chatController) {
        m_chatController = chatController;

        connect(m_chatController, &ChatController::aboutToChangeChat, this, &MessageComposition::finishCurrentChat);
        connect(m_chatController, &ChatController::chatChanged, this, &MessageComposition::prepareForNewChat);
        connect(m_chatController, &ChatController::accountChanged, this, &MessageComposition::updateAccount);

        prepareForNewChat();
        updateAccount();
    }
}

void MessageComposition::setReplaceId(const QString &newReplaceId)
{
    if (m_replaceId != newReplaceId) {
        m_replaceId = newReplaceId;
        Q_EMIT replaceIdChanged();
    }
}

void MessageComposition::setReplyToJid(const QString &newReplyToJid)
{
    if (m_replyToJid != newReplyToJid) {
        m_replyToJid = newReplyToJid;
        Q_EMIT replyToJidChanged();
    }
}

void MessageComposition::setReplyToGroupChatParticipantId(const QString &newReplyToGroupChatParticipantId)
{
    if (m_replyToGroupChatParticipantId != newReplyToGroupChatParticipantId) {
        m_replyToGroupChatParticipantId = newReplyToGroupChatParticipantId;
        Q_EMIT replyToGroupChatParticipantIdChanged();
    }
}

void MessageComposition::setReplyToName(const QString &newReplyToName)
{
    if (m_replyToName != newReplyToName) {
        m_replyToName = newReplyToName;
        Q_EMIT replyToNameChanged();
    }
}

void MessageComposition::setReplyId(const QString &newReplyId)
{
    if (m_replyId != newReplyId) {
        m_replyId = newReplyId;
        Q_EMIT replyIdChanged();
    }
}

void MessageComposition::setOriginalReplyId(const QString &newOriginalReplyId)
{
    if (m_originalReplyId != newOriginalReplyId) {
        m_originalReplyId = newOriginalReplyId;
        Q_EMIT originalReplyIdChanged();
    }
}

void MessageComposition::setReplyQuote(const QString &newReplyQuote)
{
    if (m_replyQuote != newReplyQuote) {
        m_replyQuote = newReplyQuote;
        Q_EMIT replyQuoteChanged();
    }
}

void MessageComposition::setBody(const QString &newBody)
{
    if (m_body != newBody) {
        m_body = newBody;
        Q_EMIT bodyChanged();
    }
}

void MessageComposition::setOriginalBody(const QString &newOriginalBody)
{
    if (m_originalBody != newOriginalBody) {
        m_originalBody = newOriginalBody;
        Q_EMIT originalBodyChanged();
    }
}

void MessageComposition::setSpoiler(bool spoiler)
{
    if (m_isSpoiler != spoiler) {
        m_isSpoiler = spoiler;
        Q_EMIT isSpoilerChanged();
    }
}

void MessageComposition::setSpoilerHint(const QString &newSpoilerHint)
{
    if (m_spoilerHint != newSpoilerHint) {
        m_spoilerHint = newSpoilerHint;
        Q_EMIT spoilerHintChanged();
    }
}

void MessageComposition::setIsDraft(bool newIsDraft)
{
    if (m_isDraft != newIsDraft) {
        m_isDraft = newIsDraft;
        Q_EMIT isDraftChanged();
    }
}

void MessageComposition::send(const QString &customBody)
{
    Q_ASSERT(!m_chatController->account()->settings()->jid().isNull());
    // cppcheck-suppress assertWithSideEffect ; jid() only returns a member
    Q_ASSERT(!m_chatController->jid().isNull());

    Message message;

    message.accountJid = m_chatController->account()->settings()->jid();
    message.chatJid = m_chatController->jid();
    message.isOwn = true;

    const auto rosterItem = RosterModel::instance()->item(m_chatController->account()->settings()->jid(), m_chatController->jid());

    if (rosterItem->isGroupChat()) {
        message.groupChatSenderId = rosterItem->groupChatParticipantId;
    }

    const auto originId = QXmppUtils::generateStanzaUuid();
    message.id = originId;
    message.originId = originId;
    setReply(message, m_replyToJid, m_replyToGroupChatParticipantId, m_replyId, m_replyQuote);
    message.timestamp = QDateTime::currentDateTimeUtc();

    if (customBody.isEmpty()) {
        message.setUnpreparedBody(m_body);
    } else {
        message.setPreparedBody(customBody);
    }

    message.encryption = m_messageController->currentEncryption(message);
    message.deliveryState = DeliveryState::Pending;
    message.isSpoiler = m_isSpoiler;
    message.spoilerHint = m_spoilerHint;
    message.files = m_fileSelectionModel->files();
    message.receiptRequested = true;

    // generate file IDs if needed
    if (!message.files.isEmpty()) {
        message.fileGroupId = MessageDb::instance()->newFileGroupId();

        for (auto &file : message.files) {
            file.fileGroupId = *message.fileGroupId;
            file.id = MessageDb::instance()->newFileId();
            // needed for attaching the sources after a restart
            file.stored.uploaded.fileShare.setId(QXmppUtils::generateStanzaUuid());
            file.updateMetadata([&](QXmppFileMetadata &metadata) {
                metadata.setFilename(QUrl::fromLocalFile(file.localFilePath).fileName());
            });
        }
    }

    // add pending message to database
    MessageDb::instance()->addMessage(message, MessageOrigin::UserInput);

    m_messageController->sendPendingMessage(std::move(message));

    reset();
}

void MessageComposition::sendGeoUri(const QGeoCoordinate &geoCoordinate)
{
    send(QmlUtils::geoUri(geoCoordinate));
}

void MessageComposition::correct()
{
    MessageDb::instance()->updateMessage(
        m_chatController->account()->settings()->jid(),
        m_chatController->jid(),
        m_replaceId,
        [this,
         replaceId = m_replaceId,
         replyToJid = m_replyToJid,
         replyToGroupChatParticipantId = m_replyToGroupChatParticipantId,
         replyId = m_replyId,
         replyQuote = m_replyQuote,
         body = m_body,
         spoilerHint = m_spoilerHint](Message &message) {
            setReply(message, replyToJid, replyToGroupChatParticipantId, replyId, replyQuote);
            message.setUnpreparedBody(body);
            message.isSpoiler = !spoilerHint.isEmpty();
            message.spoilerHint = spoilerHint;

            if (message.deliveryState != Enums::DeliveryState::Pending) {
                message.id = QXmppUtils::generateStanzaUuid();
                message.originId = message.id;

                // Set "replaceId" only on first correction.
                // That way, "replaceId" stays the ID of the originally corrected message.
                if (message.replaceId.isEmpty()) {
                    message.replaceId = replaceId;
                }

                message.deliveryState = Enums::DeliveryState::Pending;

                QMetaObject::invokeMethod(this, [this, message]() mutable {
                    if (m_connection->state() == Enums::ConnectionState::StateConnected) {
                        auto stanza = message.createStanza();
                        message.addFiles(stanza);
                        m_messageController->send(std::move(stanza))
                            .then([accountJid = message.accountJid, chatJid = message.chatJid, messageId = message.id](QXmpp::SendResult &&result) {
                                if (std::holds_alternative<QXmppError>(result)) {
                                    // TODO store in the database only error codes, assign text messages right in the
                                    // QML
                                    Q_EMIT MainController::instance()->passiveNotificationRequested(tr("Message correction was not successful"));

                                    MessageDb::instance()->updateMessage(accountJid, chatJid, messageId, [](Message &message) {
                                        message.deliveryState = DeliveryState::Error;
                                        message.errorText = QStringLiteral("Message correction was not successful");
                                    });
                                } else {
                                    MessageDb::instance()->updateMessage(accountJid, chatJid, messageId, [](Message &message) {
                                        message.deliveryState = DeliveryState::Sent;
                                        message.errorText.clear();
                                    });
                                }
                            });
                    }
                });
            }
        });

    reset();
}

void MessageComposition::clear()
{
    setReplaceId({});
    setReplyToJid({});
    setReplyToGroupChatParticipantId({});
    setReplyToName({});
    setReplyId({});
    setReplyQuote({});
    setOriginalBody({});
    setSpoiler(false);
    setIsForwarding(false);

    m_fileSelectionModel->clear();
}

void MessageComposition::finishCurrentChat()
{
    if (m_chatController->account()) {
        saveDraft();
        setIsDraft(false);
        clear();
    }
}

void MessageComposition::prepareForNewChat()
{
    loadDraft().then([this]() {
        if (const auto messageBodyToForward = m_chatController->messageBodyToForward(); !messageBodyToForward.isEmpty()) {
            const auto forwardedMessage = [this, messageBodyToForward]() {
                const QString quotedBody = m_chatController->account()->settings()->displayName() + u":\n" + QmlUtils::quote(messageBodyToForward);

                if (m_body.isEmpty()) {
                    return quotedBody;
                } else {
                    return QString{m_body + u"\n" + quotedBody};
                }
            }();

            setBody(forwardedMessage);
            m_chatController->setMessageBodyToForward({});
            setIsForwarding(true);
        }

        Q_EMIT preparedForNewChat();
    });
}

void MessageComposition::updateAccount()
{
    const auto *account = m_chatController->account();

    m_connection = account->connection();
    m_fileSharingController = account->fileSharingController();
    m_messageController = account->messageController();

    m_fileSelectionModel->setAccountSettings(account->settings());
}

void MessageComposition::setReply(Message &message,
                                  const QString &replyToJid,
                                  const QString &replyToGroupChatParticipantId,
                                  const QString &replyId,
                                  const QString &replyQuote)
{
    if (replyId.isEmpty()) {
        message.reply.reset();
    } else {
        Message::Reply reply;

        reply.toJid = replyToJid;
        reply.toGroupChatParticipantId = replyToGroupChatParticipantId;
        reply.id = replyId;
        reply.quote = replyQuote;

        message.reply = reply;
    }
}

QFuture<void> MessageComposition::loadDraft()
{
    return MessageDb::instance()
        ->fetchDraftMessage(m_chatController->account()->settings()->jid(), m_chatController->jid())
        .then(this, [this](std::optional<Message> &&message) {
            if (message) {
                if (const auto replaceId = message->replaceId; !replaceId.isEmpty()) {
                    setReplaceId(replaceId);

                    MessageDb::instance()
                        ->fetchMessage(m_chatController->account()->settings()->jid(), m_chatController->jid(), replaceId)
                        .then(this, [this](std::optional<Message> &&message) {
                            if (message) {
                                if (const auto &reply = message->reply) {
                                    setOriginalReplyId(reply->id);
                                }

                                setOriginalBody(message->body());

                                Q_EMIT isDraftChanged();
                            }
                        });
                }

                if (const auto reply = message->reply) {
                    setReplyToJid(reply->toJid);
                    setReplyToGroupChatParticipantId(reply->toGroupChatParticipantId);

                    // Only process if it is not a reply to an own message.
                    if (!(m_replyToJid.isEmpty() && m_replyToGroupChatParticipantId.isEmpty())) {
                        if (const auto rosterItem = RosterModel::instance()->item(m_chatController->account()->settings()->jid(), m_chatController->jid());
                            rosterItem->isGroupChat()) {
                            GroupChatUserDb::instance()
                                ->user(m_chatController->account()->settings()->jid(), m_chatController->jid(), m_replyToGroupChatParticipantId)
                                .then(this, [this](const std::optional<GroupChatUser> &user) {
                                    setReplyToName(user ? user->displayName() : m_replyToGroupChatParticipantId);
                                    Q_EMIT isDraftChanged();
                                });
                        } else {
                            setReplyToName(rosterItem->displayName());
                        }
                    }

                    setReplyId(reply->id);
                    setReplyQuote(reply->quote);
                }

                setBody(message->body());
                setSpoiler(message->isSpoiler);
                setSpoilerHint(message->spoilerHint);
                setIsDraft(true);
            }
        });
}

void MessageComposition::saveDraft()
{
    if (m_chatController->account()->settings()->jid().isEmpty() || m_chatController->jid().isEmpty()) {
        return;
    }

    const bool savingNeeded = !m_body.isEmpty() || !m_spoilerHint.isEmpty();

    if (m_isDraft) {
        if (savingNeeded) {
            MessageDb::instance()->updateDraftMessage(m_chatController->account()->settings()->jid(),
                                                      m_chatController->jid(),
                                                      [this,
                                                       replaceId = m_replaceId,
                                                       replyToJid = m_replyToJid,
                                                       replyToGroupChatParticipantId = m_replyToGroupChatParticipantId,
                                                       replyId = m_replyId,
                                                       replyQuote = m_replyQuote,
                                                       body = m_body,
                                                       isSpoiler = m_isSpoiler,
                                                       spoilerHint = m_spoilerHint](Message &message) {
                                                          message.replaceId = replaceId;
                                                          setReply(message, replyToJid, replyToGroupChatParticipantId, replyId, replyQuote);
                                                          message.timestamp = QDateTime::currentDateTimeUtc();
                                                          message.setUnpreparedBody(body);
                                                          message.isSpoiler = isSpoiler;
                                                          message.spoilerHint = spoilerHint;
                                                      });
        } else {
            MessageDb::instance()->removeDraftMessage(m_chatController->account()->settings()->jid(), m_chatController->jid());
        }
    } else if (savingNeeded) {
        Message message;
        message.accountJid = m_chatController->account()->settings()->jid();
        message.chatJid = m_chatController->jid();
        message.replaceId = m_replaceId;
        setReply(message, m_replyToJid, m_replyToGroupChatParticipantId, m_replyId, m_replyQuote);
        message.timestamp = QDateTime::currentDateTimeUtc();
        message.setUnpreparedBody(m_body);
        message.isSpoiler = m_isSpoiler;
        message.spoilerHint = m_spoilerHint;
        message.deliveryState = DeliveryState::Draft;

        MessageDb::instance()->addDraftMessage(message);
    }
}

void MessageComposition::setIsForwarding(bool newIsForwarding)
{
    if (m_isForwarding != newIsForwarding) {
        m_isForwarding = newIsForwarding;
        Q_EMIT isForwardingChanged();
    }
}

void MessageComposition::reset()
{
    if (m_isDraft) {
        MessageDb::instance()->removeDraftMessage(m_chatController->account()->settings()->jid(), m_chatController->jid());
        setIsDraft(false);
    }

    clear();
}

FileSelectionModel::FileSelectionModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

FileSelectionModel::~FileSelectionModel() = default;

QHash<int, QByteArray> FileSelectionModel::roleNames() const
{
    static const QHash<int, QByteArray> roles{
        {Name, QByteArrayLiteral("name")},
        {Description, QByteArrayLiteral("description")},
        {Size, QByteArrayLiteral("size")},
        {LocalFileUrl, QByteArrayLiteral("localFileUrl")},
        {PreviewImageUrl, QByteArrayLiteral("previewImageUrl")},
        {Type, QByteArrayLiteral("type")},
    };
    return roles;
}

int FileSelectionModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }
    return m_files.size();
}

QVariant FileSelectionModel::data(const QModelIndex &index, int role) const
{
    if (!hasIndex(index.row(), index.column(), index.parent())) {
        return {};
    }

    const auto &file = m_files.at(index.row());

    switch (role) {
    case Name:
        return QUrl::fromLocalFile(file.localFilePath).fileName();
    case Description:
        return file._description();
    case Size:
        if (file.metadata().size()) {
            return file.formattedSize();
        }
        return tr("Unknown size");
    case LocalFileUrl:
        return file.localFileUrl();
    case PreviewImageUrl:
        return ImageProvider::instance()->generatedFileImageUrl(file);
    case Type:
        return QVariant::fromValue(file.type());
    }

    return {};
}

void FileSelectionModel::setAccountSettings(AccountSettings *accountSettings)
{
    m_accountSettings = accountSettings;
}

void FileSelectionModel::selectFile()
{
    const auto fileUrls = QFileDialog::getOpenFileUrls();

    for (const auto &file : fileUrls) {
        addFile(file);
    }
}

void FileSelectionModel::addVoiceMessageFile(const QUrl &localFileUrl)
{
    const auto localPath = MediaUtils::localFilePath(localFileUrl);
    const auto limit = m_accountSettings->httpUploadLimit();
    const QFileInfo fileInfo(localPath);

    if (fileInfo.size() > limit) {
        Q_EMIT MainController::instance()->passiveNotificationRequested(
            tr("Voice message cannot be sent because it is larger than %2").arg(fileInfo.fileName(), m_accountSettings->httpUploadLimitText()));
        return;
    }

    File file;
    file.localFilePath = localPath;
    file.updateMetadata([&](QXmppFileMetadata &metadata) {
        metadata.setMediaType(MediaUtils::mimeDatabase().mimeTypeForFile(localPath));
        metadata.setSize(fileInfo.size());
    });
    file.stored.uploaded.fileShare.setDisposition(QXmppFileShare::Disposition::Inline);
    file.transferOutgoing = true;

    insertFile(file);
}

void FileSelectionModel::addFile(const QUrl &localFileUrl, bool isNew)
{
    const auto localPath = MediaUtils::localFilePath(localFileUrl);

    bool alreadyAdded = containsIf(m_files, [=](const auto &file) {
        return file.localFilePath == localPath;
    });

    if (alreadyAdded) {
        return;
    }

    const auto limit = m_accountSettings->httpUploadLimit();
    const QFileInfo fileInfo(localPath);
    const auto size = fileInfo.size();

    if (size > limit) {
        Q_EMIT MainController::instance()->passiveNotificationRequested(
            tr("'%1' cannot be sent because it is larger than %2", "%1 is a filename, %2 is a human-readable storage amount (e.g. 5 MB)")
                .arg(fileInfo.fileName(), m_accountSettings->httpUploadLimitText()));
        return;
    }

    File file;
    file.localFilePath = localPath;
    file.updateMetadata([&](QXmppFileMetadata &metadata) {
        metadata.setMediaType(MediaUtils::mimeDatabase().mimeTypeForFile(localPath));
        metadata.setSize(size);

        if (const auto dimensions = MediaUtils::dimensions(localPath); dimensions.isValid()) {
            metadata.setWidth(dimensions.width());
            metadata.setHeight(dimensions.height());
        }
    });
    file.stored.uploaded.fileShare.setDisposition(QXmppFileShare::Disposition::Attachment);
    file.isNew = isNew;
    file.transferOutgoing = true;

    insertFile(file);
}

void FileSelectionModel::removeFile(int index)
{
    deleteNewFile(m_files.at(index));

    beginRemoveRows({}, index, index);
    m_files.remove(index);
    endRemoveRows();
}

void FileSelectionModel::deleteNewFiles()
{
    std::ranges::for_each(m_files, deleteNewFile);
}

void FileSelectionModel::clear()
{
    beginResetModel();
    m_files.clear();
    endResetModel();
}

bool FileSelectionModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    auto &file = m_files[index.row()];

    switch (role) {
    case Description:
        file.updateMetadata([&](QXmppFileMetadata &metadata) {
            metadata.setDescription(value.toString());
        });
        break;
    default:
        return false;
    }

    return true;
}

const QList<File> &FileSelectionModel::files() const
{
    return m_files;
}

void FileSelectionModel::insertFile(const File &file)
{
    const int row = m_files.size();
    beginInsertRows({}, row, row);
    m_files.append(std::move(file));
    endInsertRows();
}

void FileSelectionModel::deleteNewFile(const File &file)
{
    if (file.isNew) {
        QFile::remove(file.localFilePath);
    }
}

#include "moc_MessageComposition.cpp"
