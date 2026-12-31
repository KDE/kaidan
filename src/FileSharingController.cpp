// SPDX-FileCopyrightText: 2022 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2022 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2024 Filipe Azevedo <pasnox@gmail.com>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "FileSharingController.h"

// std
#include <any>
// Qt
#include <QLocale>
// QXmpp
#include <QXmppError.h>
#include <QXmppFileMetadata.h>
#include <QXmppHash.h>
#include <QXmppHttpUploadManager.h>
#include <QXmppMessage.h>
#include <QXmppSendResult.h>
// Kaidan
#include "Account.h"
#include "Algorithms.h"
#include "FileProgressCache.h"
#include "FutureUtils.h"
#include "KaidanCoreLog.h"
#include "MainController.h"
#include "MessageDb.h"
#include "RosterModel.h"
#include "SystemUtils.h"

using namespace std::chrono_literals;

// Maximum size of a downloaded file whose size is unknown, i.e., neither in its metadata nor in the
// HTTP response (Content-Length), so a server sending endless data does not fill the storage
constexpr quint64 MAX_DOWNLOAD_SIZE_WITHOUT_KNOWN_SIZE = 10 * 1024 * 1024;
// Larger files and attachments (e.g., documents) are only downloaded on request. QXmpp limits the
// number of parallel downloads.
constexpr qint64 MAX_AUTOMATIC_DOWNLOAD_SIZE = 10 * 1024 * 1024;
// Further files of a message are only downloaded on request.
constexpr qsizetype MAX_AUTOMATIC_DOWNLOADS_PER_MESSAGE = 20;
constexpr qint64 MAX_AUTOMATIC_DOWNLOAD_SIZE_PER_MESSAGE = 50 * 1024 * 1024;

using std::ranges::all_of;

FileSharingController::FileSharingController(AccountSettings *accountSettings, Connection *connection, ClientController *clientController, QObject *parent)
    : QObject(parent)
    , m_accountSettings(accountSettings)
    , m_connection(connection)
    , m_clientController(clientController)
    , m_manager(clientController->fileSharingManager())
    , m_uploadServicesWatch(clientController->uploadManager()->watchServices())
    , m_uploadServicesNotifier(m_uploadServicesWatch.services().addNotifier([this] {
        // Keep the last known limit while no service is discovered, e.g., after starting offline.
        if (const auto services = m_uploadServicesWatch.services().value(); !services.isEmpty()) {
            const auto limit = services.constFirst().sizeLimit();
            m_accountSettings->setHttpUploadLimit(limit ? static_cast<qint64>(*limit) : -1);
        }
    }))
{
    // HTTP transfers do not need the connection to the server and continue while disconnected.
    connect(m_connection, &Connection::stateChanged, this, [this]() {
        if (m_connection->state() == Enums::ConnectionState::StateConnected) {
            downloadPendingFiles();
        }
    });
    connect(m_accountSettings, &AccountSettings::enabledChanged, this, [this]() {
        if (!m_accountSettings->enabled()) {
            stopTransfers();
        }
    });
    connect(MessageDb::instance(), &MessageDb::messageAdded, this, &FileSharingController::handleMessageAdded);
    connect(MessageDb::instance(), &MessageDb::fileSourcesAttached, this, &FileSharingController::handleFileSourcesAttached);
}

QFuture<void> FileSharingController::sendMessageWithFiles(Message message, QXmppMessage xmppMessage, MessageResultHandler handleMessageResult)
{
    // The files are already being uploaded, e.g., after reconnecting. Later messages still wait for
    // the message to be sent.
    if (const auto itr = m_sendings.find({message.chatJid, message.id}); itr != m_sendings.end()) {
        auto sentMessage = itr->second.handle.sentMessage();
        co_await sentMessage.withContext(this);
        co_return;
    }

    // The message is sent before the files are uploaded, so it does not wait for the uploads.
    auto sending = m_manager->sendFiles(std::move(xmppMessage), filesToSend(message.files), {.mode = QXmpp::FileSharing::SendMode::AttachSources});
    trackSending(message, sending, std::move(handleMessageResult));
    co_await sending.sentMessage().withContext(this);
}

void FileSharingController::attachSources(const Message &message)
{
    if (m_sendings.contains({message.chatJid, message.id})) {
        return;
    }

    auto unsentMessage = message;
    unsentMessage.files.removeIf([](const File &file) {
        // The recipients know only the files whose IDs have been sent.
        return file.transferState == File::TransferState::Done || file.externalId().isEmpty();
    });

    if (unsentMessage.files.isEmpty()) {
        return;
    }

    const auto chatJid = QXmpp::Jid::fromString(message.chatJid);
    if (!chatJid) {
        return;
    }

    // The sources are attached to the stanza ID assigned by the group chat (XEP-0367), which is
    // known once the message has been reflected. The files are encrypted like the message, also
    // if the encryption of the chat has been changed in the meantime, and checked against the
    // sizes and hashes sent with the message.
    const bool groupChat = message.isGroupChatMessage();
    const QXmpp::FileSharing::AttachTarget target{
        .chat = *chatJid,
        .groupChat = groupChat,
        // After a correction, the IDs are the ones of the correction, but the recipients know the
        // original message.
        // TODO: Store the IDs of the original message separately from the ones of the correction.
        .id = groupChat ? message.stanzaId : (!message.replaceId.isEmpty() ? message.replaceId : (message.originId.isEmpty() ? message.id : message.originId)),
        .encryption = QXmpp::E2ee::fromMethod(message.encryption).toString(),
        .files = transform(unsentMessage.files,
                           [](const File &file) {
                               return file.fileShare();
                           }),
    };
    if (target.id.isEmpty()) {
        return;
    }

    auto sending = m_manager->attachSources(target, filesToSend(unsentMessage.files));
    trackSending(unsentMessage, sending, {});
}

QFuture<void> FileSharingController::attachPendingFiles()
{
    const auto messages = co_await withContext(MessageDb::instance()->fetchMessagesWithPendingUploads(m_accountSettings->jid()), this);
    for (const auto &message : messages) {
        attachSources(message);
    }
}

QList<qint64> FileSharingController::automaticallyDownloadedFileIds(const QList<File> &files)
{
    QList<qint64> fileIds;
    qint64 totalSize = 0;
    for (const auto &file : files) {
        // A file of unknown size can have the maximum size.
        const auto size = qint64(file.metadata().size().value_or(MAX_AUTOMATIC_DOWNLOAD_SIZE));
        if (!file.displayInline() || size < 0 || size > MAX_AUTOMATIC_DOWNLOAD_SIZE || totalSize + size > MAX_AUTOMATIC_DOWNLOAD_SIZE_PER_MESSAGE) {
            continue;
        }
        if (fileIds.size() == MAX_AUTOMATIC_DOWNLOADS_PER_MESSAGE) {
            break;
        }
        totalSize += size;
        fileIds.append(file.id);
    }
    return fileIds;
}

QList<qint64> FileSharingController::fileIdsForFetchingSize(const QList<File> &files)
{
    const auto automaticFileIds = automaticallyDownloadedFileIds(files);
    QList<qint64> fileIds;
    for (const auto &file : files) {
        if (fileIds.size() == MAX_AUTOMATIC_DOWNLOADS_PER_MESSAGE) {
            break;
        }
        if (!file.metadata().size() && file.hasSenderSources() && !file.locallyAvailable() && !automaticFileIds.contains(file.id)) {
            fileIds.append(file.id);
        }
    }
    return fileIds;
}

QList<QXmpp::FileSharing::FileToSend> FileSharingController::filesToSend(const QList<File> &files)
{
    // Files uploaded before are uploaded again by QXmpp if they can not be used, e.g., since the
    // chat has been encrypted in the meantime.
    return transform(files, [](const File &file) {
        return QXmpp::FileSharing::FileToSend{
            .filePath = file.localFilePath,
            .uploaded = file.hasSenderSources() ? std::optional(file.stored.file) : std::nullopt,
            .description = file.metadata().description(),
            .id = file.externalId(),
            .disposition = file.fileShare().dispositionOpt(),
        };
    });
}

QFuture<void> FileSharingController::trackSending(Message message, QXmpp::FileSharing::Sending sending, MessageResultHandler handleMessageResult)
{
    const auto key = std::pair{message.chatJid, message.id};
    const auto &[chatJid, messageId] = key;
    const auto fileIds = transform(message.files, [](const File &file) {
        return file.id;
    });

    // Files are done once their sources are sent. An error of an earlier attempt is not shown
    // during the new one.
    updateTransferStates(chatJid, messageId, fileIds, File::TransferState::Transferring);

    m_sendings.emplace(key, SendingTransfer{sending, fileIds, {}});

    // The notifiers live as long as the coroutine, i.e., until the result is reported.
    std::vector<QPropertyNotifier> notifiers;
    const auto files = sending.files();
    for (qsizetype i = 0; i < files.size(); i++) {
        const auto fileId = fileIds.at(i);
        const auto &file = files.at(i);

        // A file is done as soon as its sources are sent, so they are not attached again after a
        // restart while other files are still being uploaded.
        notifiers.push_back(file.state().addNotifier([this, chatJid, messageId, fileId, file]() {
            if (file.state().value() == QXmpp::FileSharing::SendingFile::State::Sent) {
                // The message attaching the sources is retracted together with the message.
                if (const auto sourcesMessageId = file.sourcesMessageId(); !sourcesMessageId.isEmpty()) {
                    updateFiles(chatJid, messageId, {fileId}, [sourcesMessageId](File &file) {
                        if (!file.stored.sourcesMessageIds.contains(sourcesMessageId)) {
                            file.stored.sourcesMessageIds.append(sourcesMessageId);
                        }
                    });
                }
                updateTransferStates(chatJid, messageId, {fileId}, File::TransferState::Done);
            }
        }));

        if (!file.uploaded().value()) {
            FileProgressCache::instance().add(fileId, {file.bytesTransferred(), file.bytesTotal()});
        }

        // Uploaded files are stored, so they are not uploaded again if they can not be sent. Files
        // uploaded before are uploaded again if the chat has been encrypted in the meantime.
        notifiers.push_back(file.uploaded().addNotifier([this, chatJid, messageId, fileId, file]() {
            if (const auto uploaded = file.uploaded().value()) {
                updateFiles(chatJid, messageId, {fileId}, [uploaded = *uploaded](File &file) {
                    file.setUploadedFile(uploaded);
                });
                FileProgressCache::instance().remove(fileId);
            } else {
                FileProgressCache::instance().add(fileId, {file.bytesTransferred(), file.bytesTotal()});
            }
        }));
    }

    // Errors are reported with the result.
    bool messageSent = !handleMessageResult;
    // unset if the message had already been sent with all files
    std::optional<QXmppMessage> sentStanza;
    if (!messageSent) {
        if (auto sentMessage = co_await sending.sentMessage().withContext(this)) {
            messageSent = true;
            sentStanza = sentMessage->message();
            storeSentMetadata(chatJid, messageId, fileIds, *sentStanza);
            handleMessageResult(std::move(*sentMessage));
        } else if (const auto unconfirmedMessage = sending.unconfirmedMessage()) {
            // The recipients may have received the message.
            storeSentMetadata(chatJid, messageId, fileIds, *unconfirmedMessage);
        }
    }

    auto result = co_await sending.result().withContext(this);
    const auto canceledFileIds = m_sendings.at(key).canceledFileIds;
    m_sendings.erase(key);

    for (const auto fileId : fileIds) {
        FileProgressCache::instance().remove(fileId);
    }

    using SendingFile = QXmpp::FileSharing::SendingFile;
    using TransferError = QXmpp::FileSharing::TransferError;

    // The errors why sources have not been sent: the error of the result if nothing has been sent,
    // otherwise those of the files.
    QList<TransferError> errors;
    if (const auto *error = std::get_if<TransferError>(&result)) {
        errors.append(*error);
    }

    // Files whose sources are sent are already done. Uploaded files of a message that has not been
    // sent are sent with it once it is sent again.
    QList<qint64> uploadedFileIds;
    QList<qint64> unsentFileIds;
    QList<qint64> storedCanceledFileIds;
    // canceled files that are not contained in the sent message
    QList<qint64> unknownFileIds;
    // Sending stopped because the account has been disabled is continued once it is enabled again.
    bool stopped = std::holds_alternative<QXmpp::Cancelled>(result);

    for (qsizetype i = 0; i < files.size(); i++) {
        const auto &file = files.at(i);
        const auto fileId = fileIds.at(i);
        const auto state = file.state().value();

        if (state == SendingFile::State::Sent) {
            continue;
        }
        if (state == SendingFile::State::Cancelled) {
            if (canceledFileIds.contains(fileId)) {
                storedCanceledFileIds.append(fileId);
                if (sentStanza && !std::ranges::contains(sentStanza->sharedFiles(), file.id(), &QXmppFileShare::id)) {
                    unknownFileIds.append(fileId);
                }
                continue;
            }
            stopped = true;
        }

        (file.uploaded().value() && !messageSent ? uploadedFileIds : unsentFileIds).append(fileId);
        if (auto error = file.error(); error && messageSent) {
            errors.append(std::move(*error));
        }
    }

    updateTransferStates(chatJid, messageId, uploadedFileIds, File::TransferState::Done);
    if (!storedCanceledFileIds.isEmpty()) {
        storeCanceledFiles(chatJid, messageId, storedCanceledFileIds, unknownFileIds);
    }

    // Sending is retried unless it failed for a reason that does not go away by itself.
    if (!stopped && (!messageSent || !unsentFileIds.isEmpty()) && all_of(errors, &TransferError::isTemporary)) {
        updateTransferStates(chatJid, messageId, unsentFileIds, File::TransferState::Pending);
        qCDebug(KAIDAN_CORE_LOG) << "Sending files is retried:" << (errors.isEmpty() ? QString() : errors.constFirst().description);
        retryLater(message, messageSent ? MessageResultHandler{} : std::move(handleMessageResult));
        co_return;
    }

    m_retryAttempts.erase(key);

    if (stopped) {
        updateTransferStates(chatJid, messageId, unsentFileIds, File::TransferState::Pending);
        co_return;
    }
    if (errors.isEmpty()) {
        co_return;
    }
    const auto &error = errors.constFirst();

    // If the message could not be sent, e.g., because there are no trusted devices, the message
    // fails and can be sent again.
    if (!messageSent && error.stage == TransferError::Stage::Message) {
        updateTransferStates(chatJid, messageId, unsentFileIds, File::TransferState::Pending);
        handleMessageResult(QXmpp::Result<QXmpp::Messages::Sent>(QXmppError{error.description, error.details}));
        co_return;
    }

    qCDebug(KAIDAN_CORE_LOG) << "Could not send files:" << error.description;
    updateTransferStates(chatJid, messageId, unsentFileIds, File::TransferState::Failed, error.description);
    Q_EMIT MainController::instance()->passiveNotificationRequested(tr("Could not upload file: %1", "%1 is an error message").arg(error.description));
}

QFuture<void> FileSharingController::retryLater(Message original, MessageResultHandler handleMessageResult)
{
    const auto key = std::pair{original.chatJid, original.id};
    const auto attempt = m_retryAttempts[key]++;

    // 5 s, 10 s, 20 s and so on, up to 5 min
    const auto delay = std::min<std::chrono::milliseconds>(5s * (1 << std::min(attempt, 6)), 5min);
    co_await withContext(later(delay, this), this);

    // Canceled, finished or replaced by another attempt, e.g., after reconnecting. Pending messages
    // are sent again once connected.
    if (const auto itr = m_retryAttempts.find(key);
        itr == m_retryAttempts.end() || itr->second != attempt + 1 || m_connection->state() != Enums::ConnectionState::StateConnected) {
        co_return;
    }

    auto message = co_await withContext(MessageDb::instance()->fetchMessage(m_accountSettings->jid(), key.first, key.second), this);
    if (!message || message->retractionState != Message::RetractionState::None) {
        co_return;
    }

    // canceled while waiting
    message->files.removeIf([](const File &file) {
        return file.transferState == File::TransferState::CanceledByUser;
    });

    if (message->isSent()) {
        attachSources(*message);
    } else if (message->deliveryState == Enums::DeliveryState::Pending && handleMessageResult) {
        // The stored files contain the uploads finished in the meantime.
        message->encryption = original.encryption;
        message->receiptRequested = original.receiptRequested;
        if (message->files.isEmpty()) {
            m_clientController->xmppClient()->sendMessage(message->createStanza()).then(this, std::move(handleMessageResult));
        } else {
            sendMessageWithFiles(*message, message->createStanza(), std::move(handleMessageResult));
        }
    }
}

QFuture<void> FileSharingController::storeCanceledFiles(QString chatJid, QString messageId, QList<qint64> fileIds, QList<qint64> unsentFileIds)
{
    auto isCanceled = [](const File &file) {
        return file.transferOutgoing && file.transferState == File::TransferState::CanceledByUser;
    };
    // The message has no content anymore. Its recipients would wait for files that are never sent.
    auto isEmpty = [isCanceled](const Message &message) {
        return message.body().isEmpty() && !message.files.isEmpty() && all_of(message.files, isCanceled);
    };

    MessageDb::instance()->updateMessage(m_accountSettings->jid(), chatJid, messageId, [fileIds, unsentFileIds, isEmpty](Message &message) {
        for (auto &file : message.files) {
            if (fileIds.contains(file.id)) {
                file.transferState = File::TransferState::CanceledByUser;
            }
        }
        // An empty message is removed as a whole.
        if (!isEmpty(message)) {
            message.files.removeIf([&, isSent = message.isSent()](const File &file) {
                return isSent ? unsentFileIds.contains(file.id) : fileIds.contains(file.id);
            });
        }
    });

    const auto message = co_await withContext(MessageDb::instance()->fetchMessage(m_accountSettings->jid(), chatJid, messageId), this);
    if (message && isEmpty(*message)) {
        Q_EMIT allFilesCanceled(*message);
    }
}

void FileSharingController::storeSentMetadata(const QString &chatJid, const QString &messageId, const QList<qint64> &fileIds, const QXmppMessage &sentMessage)
{
    // The recipients check the file with the sent hashes, so a file changed before its upload is
    // continued after a restart must not be attached.
    updateFiles(chatJid, messageId, fileIds, [sharedFiles = sentMessage.sharedFiles(), dataBlobs = sentMessage.bitsOfBinaryData()](File &file) {
        const auto sharedFile = std::ranges::find_if(sharedFiles, [&](const QXmppFileShare &sharedFile) {
            return !file.externalId().isEmpty() && sharedFile.id() == file.externalId();
        });
        if (sharedFile != sharedFiles.end()) {
            file.setGeneratedMetadata(*sharedFile, dataBlobs);
        }
    });
}

void FileSharingController::downloadFile(const QString &chatJid, const QString &messageId, const File &file, bool localNetworkAllowed)
{
    startDownload(chatJid, messageId, file, false, localNetworkAllowed);
}

void FileSharingController::startDownload(const QString &chatJid, const QString &messageId, const File &file, bool automatic, bool localNetworkAllowed)
{
    // The sources are attached by the sender after uploading the file. A file of a message
    // received while connecting is also requested as a pending file.
    if ((!file.hasSenderSources() && !file.hasThirdPartySources()) || m_downloads.contains(file.id)) {
        return;
    }

    if (m_connection->state() != Enums::ConnectionState::StateConnected) {
        updateTransferStates(chatJid, messageId, {file.id}, File::TransferState::Pending);
        return;
    }

    updateTransferStates(chatJid, messageId, {file.id}, File::TransferState::Transferring);
    download(chatJid, messageId, file, automatic, localNetworkAllowed);
}

QFuture<void> FileSharingController::download(QString chatJid, QString messageId, File file, bool automatic, bool localNetworkAllowed)
{
    using TransferError = QXmpp::FileSharing::TransferError;

    const auto fileId = file.id;

    // The servers of sources attached by others learn the IP address of the user, so they are only
    // used on request.
    const auto options = automatic ? QXmpp::FileSharing::DownloadOptions{.maxSize = MAX_AUTOMATIC_DOWNLOAD_SIZE, .requireTls = true, .rejectLocalNetwork = true}
                                   : QXmpp::FileSharing::DownloadOptions{
                                         .maxSizeIfUnknown = MAX_DOWNLOAD_SIZE_WITHOUT_KNOWN_SIZE,
                                         .rejectLocalNetwork = !localNetworkAllowed,
                                         .useThirdPartySources = true,
                                     };
    auto download = m_manager->downloadFile(file.stored, SystemUtils::downloadDirectory(), options);
    m_downloads.insert_or_assign(fileId, DownloadTransfer{download});
    FileProgressCache::instance().add(fileId, {download.bytesTransferred(), download.bytesTotal()});

    const auto result = co_await download.result().withContext(this);

    // The progress refers to the download, so it is removed first.
    FileProgressCache::instance().remove(fileId);
    const bool canceledByUser = m_downloads.at(fileId).canceledByUser;
    m_downloads.erase(fileId);

    if (const auto *downloaded = std::get_if<QXmpp::FileSharing::Downloaded>(&result)) {
        // TODO: generate possibly missing metadata, e.g., if the sender only used out of band URLs
        updateFiles(chatJid, messageId, {fileId}, [filePath = downloaded->filePath](File &file) {
            file.localFilePath = filePath;
            file.transferState = File::TransferState::Done;
        });
    } else if (const auto *error = std::get_if<TransferError>(&result)) {
        using enum TransferError::Type;

        qCDebug(KAIDAN_CORE_LOG) << "Could not download file:" << error->description;

        if (automatic && (error->type == FileTooLarge || error->type == NoSupportedSource || error->type == LocalNetwork)) {
            // like files that are known to be too large, it can still be downloaded by the user
            updateTransferStates(chatJid, messageId, {fileId}, File::TransferState::Done);
            if (error->type == FileTooLarge && !file.metadata().size()) {
                fetchSize(chatJid, messageId, file);
            }
        } else if (error->type == LocalNetwork) {
            updateTransferStates(chatJid, messageId, {fileId}, File::TransferState::Done);
            const auto url = error->value<QUrl>();
            Q_EMIT MainController::instance()->localDownloadConfirmationRequested(this, chatJid, messageId, file, url ? url->host() : QString());
        } else {
            const auto description = error->type == FileTooLarge
                ? tr("The file is larger than %1 and its size is unknown").arg(QLocale().formattedDataSize(MAX_DOWNLOAD_SIZE_WITHOUT_KNOWN_SIZE))
                : error->description;
            updateTransferStates(chatJid, messageId, {fileId}, File::TransferState::Failed, description);
            Q_EMIT MainController::instance()->passiveNotificationRequested(tr("Could not download file: %1").arg(description));
        }
    } else {
        // A download stopped because the account has been disabled is started again once it is
        // enabled and connected.
        updateTransferStates(chatJid, messageId, {fileId}, canceledByUser ? File::TransferState::CanceledByUser : File::TransferState::Pending);
    }
}

QFuture<void> FileSharingController::fetchSize(QString chatJid, QString messageId, File file)
{
    const auto result = co_await m_manager->fetchSize(file.fileShare(), {.requireTls = true, .rejectLocalNetwork = true}).withContext(this);

    // Some servers do not support requests for the size and answer them with an empty response.
    if (const auto *size = std::get_if<quint64>(&result); size && *size > 0) {
        updateFiles(chatJid, messageId, {file.id}, [size = *size](File &file) {
            if (!file.metadata().size()) {
                file.updateMetadata([size](QXmppFileMetadata &metadata) {
                    metadata.setSize(size);
                });
            }
        });
    }
}

void FileSharingController::cancelTransfer(const QString &chatJid, const QString &messageId, const File &file)
{
    if (m_sendings.contains({chatJid, messageId})) {
        cancelSending(chatJid, messageId, file.id);
    } else if (const auto itr = m_downloads.find(file.id); itr != m_downloads.end()) {
        // The handle is copied, since the download may be removed while it is canceled.
        auto handle = itr->second.handle;
        itr->second.canceledByUser = true;
        handle.cancel();
    } else if (file.transferOutgoing) {
        // not running, e.g., while waiting for a retry
        storeCanceledFiles(chatJid, messageId, {file.id});
    } else {
        updateTransferStates(chatJid, messageId, {file.id}, File::TransferState::CanceledByUser);
    }
}

void FileSharingController::cancelSending(const QString &chatJid, const QString &messageId, qint64 fileId)
{
    using State = QXmpp::FileSharing::SendingFile::State;

    const auto key = std::pair{chatJid, messageId};
    auto &transfer = m_sendings.at(key);
    const auto index = transfer.fileIds.indexOf(fileId);
    if (index < 0) {
        return;
    }

    // The handle is copied, since the transfer may be removed while it is canceled.
    auto sending = transfer.handle;
    const auto files = sending.files();
    auto file = files.at(index);
    const auto previouslyCanceledFileIds = transfer.canceledFileIds;
    transfer.canceledFileIds.append(fileId);

    bool canceled = file.cancel();
    // The only file left of a message without a text can not be canceled on its own.
    if (!canceled && file.state().value() != State::Cancelled
        && std::ranges::count_if(files,
                                 [](const auto &other) {
                                     return other.state().value() != State::Cancelled;
                                 })
            == 1) {
        canceled = sending.cancel();
    }

    if (canceled) {
        updateTransferStates(chatJid, messageId, {fileId}, File::TransferState::CanceledByUser);
    } else if (const auto itr = m_sendings.find(key); itr != m_sendings.end()) {
        // e.g., because the sources are already being sent
        itr->second.canceledFileIds = previouslyCanceledFileIds;
    }
}

QFuture<void> FileSharingController::downloadPendingFiles()
{
    const auto files = co_await withContext(MessageDb::instance()->fetchAutomaticallyDownloadableFiles(m_accountSettings->jid()), this);
    for (const auto &[chatJid, messageId, file] : files) {
        // Other files are only pending if the user requested them, see handleMessageAdded() and
        // handleFileSourcesAttached().
        const bool automatic = file.hasSenderSources() && file.displayInline() && file.metadata().size().value_or(0) <= MAX_AUTOMATIC_DOWNLOAD_SIZE;
        startDownload(chatJid, messageId, file, automatic);
    }
}

void FileSharingController::handleMessageAdded(const Message &message, MessageOrigin origin)
{
    if (origin == MessageOrigin::UserInput || message.accountJid != m_accountSettings->jid() || message.files.isEmpty()) {
        return;
    }

    downloadReceivedFiles(message, message.files);
}

void FileSharingController::handleFileSourcesAttached(const Message &message, qint64 fileId)
{
    if (message.accountJid != m_accountSettings->jid()) {
        return;
    }

    const auto file = std::ranges::find(message.files, fileId, &File::id);
    if (file == message.files.end() || file->transferOutgoing || file->locallyAvailable()) {
        return;
    }
    // The file can be downloaded on request.
    if (!file->hasSenderSources()) {
        if (file->transferState == File::TransferState::Pending) {
            updateTransferStates(message.chatJid, message.id, {fileId}, File::TransferState::Done);
        }
        return;
    }
    // The download may have failed with sources attached before. A file that has only had sources of
    // others is done without having been downloaded.
    if (file->transferState != File::TransferState::Pending && file->transferState != File::TransferState::Failed
        && !(file->transferState == File::TransferState::Done && file->localFilePath.isEmpty())) {
        return;
    }

    downloadReceivedFiles(message, {*file});
}

void FileSharingController::downloadReceivedFiles(const Message &message, const QList<File> &files)
{
    // The limits apply to all files of the message.
    QList<qint64> automaticFileIds;
    QList<qint64> fileIdsWithoutSize;
    if (const auto rosterItem = RosterModel::instance()->item(message.accountJid, message.chatJid); rosterItem && rosterItem->automaticDownloadsEnabled()) {
        automaticFileIds = automaticallyDownloadedFileIds(message.files);
        fileIdsWithoutSize = fileIdsForFetchingSize(message.files);
    }

    QList<qint64> skippedFileIds;
    for (const auto &file : files) {
        if (automaticFileIds.contains(file.id)) {
            if (!file.locallyAvailable()) {
                startDownload(message.chatJid, message.id, file, true);
            }
            continue;
        }
        if (file.transferState == File::TransferState::Pending) {
            skippedFileIds.append(file.id);
        }
        if (fileIdsWithoutSize.contains(file.id)) {
            fetchSize(message.chatJid, message.id, file);
        }
    }

    // not downloaded by downloadPendingFiles() either
    updateTransferStates(message.chatJid, message.referenceId(), skippedFileIds, File::TransferState::Done);
}

void FileSharingController::updateFiles(const QString &chatJid,
                                        const QString &messageId,
                                        const QList<qint64> &fileIds,
                                        std::function<void(File &)> update,
                                        const QString &error)
{
    if (fileIds.isEmpty()) {
        return;
    }

    MessageDb::instance()->updateMessage(m_accountSettings->jid(), chatJid, messageId, [fileIds, update = std::move(update), error](Message &message) {
        for (auto &file : message.files) {
            if (fileIds.contains(file.id)) {
                update(file);
            }
        }

        if (!error.isEmpty()) {
            message.errorText = tr("Transfer failed: %1", "%1 is an error message").arg(error);
        } else if (std::ranges::none_of(message.files, [](const File &file) {
                       return file.transferState == File::TransferState::Failed;
                   })) {
            // Canceling is no error but a normal action of the user.
            message.errorText.clear();
        }
    });
}

void FileSharingController::updateTransferStates(const QString &chatJid,
                                                 const QString &messageId,
                                                 const QList<qint64> &fileIds,
                                                 File::TransferState state,
                                                 const QString &error)
{
    updateFiles(
        chatJid,
        messageId,
        fileIds,
        [state](File &file) {
            file.transferState = state;
        },
        error);
}

void FileSharingController::stopTransfers()
{
    // Nothing is transferred for a disabled account. The transfers are started again once it is
    // enabled and connected. The maps are copied, since finished transfers are removed from them.
    m_retryAttempts.clear();

    for (auto [key, sending] : std::map(m_sendings)) {
        sending.handle.cancel();
    }
    for (auto [fileId, download] : std::unordered_map(m_downloads)) {
        download.handle.cancel();
    }
}

#include "moc_FileSharingController.cpp"
