// SPDX-FileCopyrightText: 2022 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2022 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// std
#include <functional>
#include <map>
#include <memory>
#include <unordered_map>
// Qt
#include <QFuture>
#include <QObject>
#include <QProperty>
// QXmpp
#include <QXmppFileSharingManager.h>
#include <QXmppHttpUploadManager.h>
#include <QXmppMessages.h>
// Kaidan
#include <Message.h>

class AccountSettings;
class ClientController;
class Connection;
struct File;
class QXmppClient;
class Message;

class FileSharingController : public QObject
{
    Q_OBJECT
public:
    using MessageResultHandler = std::function<void(QXmpp::Result<QXmpp::Messages::Sent> &&)>;

    FileSharingController(AccountSettings *accountSettings, Connection *connection, ClientController *clientController, QObject *parent = nullptr);

    // Sends xmppMessage with the files of message. Their sources are attached once the files that
    // are not uploaded yet are uploaded. handleMessageResult is not called if uploading fails before
    // the message is sent. The returned future is finished once the message has been sent or
    // sending it failed.
    QFuture<void> sendMessageWithFiles(Message message, QXmppMessage xmppMessage, MessageResultHandler handleMessageResult);
    // Continues uploading the files of sent messages, e.g. after a restart.
    QFuture<void> attachPendingFiles();
    // Uploads the files of a sent message that have not been sent yet.
    void attachSources(const Message &message);
    // Emitted after the user canceled sending all files of a message without a text.
    Q_SIGNAL void allFilesCanceled(const Message &message);

    // Returns the IDs of the files of a message that are downloaded without a request by the user.
    static QList<qint64> automaticallyDownloadedFileIds(const QList<File> &files);
    // Returns the IDs of the other files of a message whose size is fetched for the user.
    static QList<qint64> fileIdsForFetchingSize(const QList<File> &files);
    // Requests to devices within the local network could trigger actions on them. If the file is stored
    // on such a device, the user is asked via MainController::localDownloadConfirmationRequested()
    // unless localNetworkAllowed is set or the server of the account is within the local network, too.
    Q_INVOKABLE void downloadFile(const QString &chatJid, const QString &messageId, const File &file, bool localNetworkAllowed = false);
    Q_INVOKABLE void cancelTransfer(const QString &chatJid, const QString &messageId, const File &file);

private:
    static QList<QXmpp::FileSharing::FileToSend> filesToSend(const QList<File> &files);
    // Coroutines take their parameters by value, since references would dangle after co_await.
    QFuture<void> trackSending(Message message, QXmpp::FileSharing::Sending sending, MessageResultHandler handleMessageResult);
    QFuture<void> retryLater(Message original, MessageResultHandler handleMessageResult);
    void cancelSending(const QString &chatJid, const QString &messageId, qint64 fileId);
    // Stores that the user canceled sending files. Files that are not contained in the sent message
    // are removed from it. unsentFileIds are such files if the message has already been sent.
    QFuture<void> storeCanceledFiles(QString chatJid, QString messageId, QList<qint64> fileIds, QList<qint64> unsentFileIds = {});
    // An automatic download is not started by the user, so its size is limited.
    void startDownload(const QString &chatJid, const QString &messageId, const File &file, bool automatic, bool localNetworkAllowed = false);
    QFuture<void> download(QString chatJid, QString messageId, File file, bool automatic, bool localNetworkAllowed);
    // Fetches the size of a file that is not downloaded automatically and stores it. The server is
    // chosen by the sender, so it must only be used if automatic downloads are allowed.
    QFuture<void> fetchSize(QString chatJid, QString messageId, File file);
    // Stores the metadata generated for the files of a sent message.
    void storeSentMetadata(const QString &chatJid, const QString &messageId, const QList<qint64> &fileIds, const QXmppMessage &sentMessage);
    // Updates the files of a message and its error, which is cleared if no file failed.
    void
    updateFiles(const QString &chatJid, const QString &messageId, const QList<qint64> &fileIds, std::function<void(File &)> update, const QString &error = {});
    void
    updateTransferStates(const QString &chatJid, const QString &messageId, const QList<qint64> &fileIds, File::TransferState state, const QString &error = {});
    void stopTransfers();

    QFuture<void> downloadPendingFiles();

    void handleMessageAdded(const Message &message, MessageOrigin origin);
    void handleFileSourcesAttached(const Message &message, qint64 fileId);
    // Downloads those of the received files that are downloaded automatically and fetches the
    // missing sizes of the others.
    void downloadReceivedFiles(const Message &message, const QList<File> &files);

    struct DownloadTransfer {
        QXmpp::FileSharing::Download handle;
        bool canceledByUser = false;
    };

    struct SendingTransfer {
        QXmpp::FileSharing::Sending handle;
        // in the order of the files of the handle
        QList<qint64> fileIds;
        QList<qint64> canceledFileIds;
    };

    AccountSettings *const m_accountSettings;
    Connection *const m_connection;
    ClientController *const m_clientController;
    QXmppFileSharingManager *const m_manager;

    QXmpp::Disco::ServicesWatch<QXmppHttpUploadService> m_uploadServicesWatch;
    QPropertyNotifier m_uploadServicesNotifier;
    // by chat JID and message ID
    std::map<std::pair<QString, QString>, SendingTransfer> m_sendings;
    // number of the last attempt to send the files of a message again
    std::map<std::pair<QString, QString>, int> m_retryAttempts;
    // by file ID
    std::unordered_map<qint64, DownloadTransfer> m_downloads;
};
