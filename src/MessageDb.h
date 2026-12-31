// SPDX-FileCopyrightText: 2019 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2020 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2020 Yury Gubich <blue@macaw.me>
// SPDX-FileCopyrightText: 2022 Tibor Csötönyi <dev@taibsu.de>
// SPDX-FileCopyrightText: 2023 Filipe Azevedo <pasnox@gmail.com>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Qt
#include <QObject>
// Kaidan
#include "DatabaseComponent.h"
#include "Message.h"
#include "SqlUtils.h"

class Database;
class QSqlQuery;
class QSqlRecord;

using namespace SqlUtils;

class MessageDb : public DatabaseComponent
{
    Q_OBJECT

public:
    /**
     * @struct The MessageResult is used inside the MessageDb class to retrieve
     * the messages as QList as well as the queryIndex.
     * @brief The default constructor sets queryIndex to -1 which defines that
     * the MessageResult is empty.
     */
    struct MessageResult {
        QList<Message> messages;
        int queryIndex = -1;
    };

    struct DownloadableFile {
        QString chatJid;
        QString messageId;
        File file;
    };

    explicit MessageDb(QObject *parent = nullptr);
    ~MessageDb() override;

    static MessageDb *instance();

    qint64 newFileId();
    qint64 newFileGroupId();

    /**
     * Creates an @c QSqlRecord for updating an old message to a new message.
     *
     * @param oldMsg Full message as it is currently saved
     * @param newMsg Full message as it should be after the update query ran.
     */
    static QSqlRecord createUpdateRecord(const Message &oldMsg, const Message &newMsg);

    /**
     * Fetches a message.
     *
     * @param accountJid bare JID of the user's account
     * @param chatJid bare JID of the chat
     * @param messageId ID of the message
     *
     * @return the fetched messages
     */
    QFuture<std::optional<Message>> fetchMessage(const QString &accountJid, const QString &chatJid, const QString &messageId);

    /**
     * Fetches messages.
     *
     * @param accountJid bare JID of the user's account
     * @param chatJid bare JID of the chat
     * @param index number of entries to be skipped, used for paging
     *
     * @return the fetched messages
     */
    QFuture<QList<Message>> fetchMessages(const QString &accountJid, const QString &chatJid, int index);

    /**
     * Fetches shared media for an account from the database.
     *
     * @param accountJid bare JID of the user's account
     *
     * @return the fetched files
     */
    QFuture<QList<Message>> fetchFiles(const QString &accountJid);

    /**
     * Fetches shared media of a chat from the database.
     *
     * @param accountJid bare JID of the user's account
     * @param chatJid bare JID of the chat
     *
     * @return the fetched files
     */
    QFuture<QList<Message>> fetchFiles(const QString &accountJid, const QString &chatJid);

    /**
     * Fetches automatically downloadable shared media of an account from the database.
     *
     * @param accountJid bare JID of the user's account
     *
     * @return the fetched files
     */
    QFuture<QList<DownloadableFile>> fetchAutomaticallyDownloadableFiles(const QString &accountJid);

    /**
     * Fetches sent messages with files that are not uploaded yet, containing only those files.
     */
    QFuture<QList<Message>> fetchMessagesWithPendingUploads(const QString &accountJid);

    /**
     * Fetches messages until the first message of a specific chat.
     *
     * Entries are fetched until a message from chatJid is found.
     * Those entries plus DB_QUERY_LIMIT_MESSAGES entries are returned.
     * If no message from chatJid could be found, only DB_QUERY_LIMIT_MESSAGES entries are returned.
     *
     * @param accountJid bare JID of the user's account
     * @param chatJid bare JID of the chat
     * @param index number of entries to be skipped, used for paging
     *
     * @return the fetched messages
     */
    QFuture<QList<Message>> fetchMessagesUntilFirstContactMessage(const QString &accountJid, const QString &chatJid, int index);

    /**
     * Fetches messages until a specific ID.
     *
     * Entries are fetched until a message with messageId is found.
     * Those entries plus DB_QUERY_LIMIT_MESSAGES entries are returned.
     *
     * @param accountJid bare JID of the user's account
     * @param chatJid bare JID of the chat
     * @param index number of entries to be skipped, used for paging
     * @param limitingId ID of the message until messages are fetched
     * @param fetchMessageMinimum whether to return a minimum of DB_QUERY_LIMIT_MESSAGES entries if
     *        no message with messageId could be found
     *
     * @return the fetched messages and the found message's index
     */
    QFuture<MessageResult>
    fetchMessagesUntilId(const QString &accountJid, const QString &chatJid, int index, const QString &limitingId, bool fetchMessageMinimum = true);

    /**
     * Fetches messages until a message with a specific query string.
     *
     * Entries are fetched until a message with queryString is found.
     * Those entries plus DB_QUERY_LIMIT_MESSAGES entries are returned.
     * If no message with queryString could be found, no messages are returned.
     *
     * The returned query index is -1 if no message with queryString could be found,
     * otherwise the found message's index.
     *
     * @param accountJid bare JID of the user's account
     * @param chatJid bare JID of the chat
     * @param index number of entries to be skipped, used for paging
     * @param queryString string to be queried
     *
     * @return the fetched messages and the found message's index
     */
    QFuture<MessageResult> fetchMessagesUntilQueryString(const QString &accountJid, const QString &chatJid, int index, const QString &queryString);

    /**
     * Fetches messages that are marked as pending.
     *
     * @param accountJid JID of the account whose messages should be fetched
     */
    QFuture<QList<Message>> fetchPendingMessages(const QString &accountJid);

    /**
     * Fetches messages whose retractions are to be sent automatically (i.e., are pending).
     */
    QFuture<QList<Message>> fetchPendingMessageRetractions(const QString &accountJid);

    /**
     * Fetches message reactions marked as pending.
     *
     * @param accountJid JID of the account whose message reactions are fetched
     *
     * @return the IDs of the chats mapped to their reactions (message IDs mapped to the message
     *         reaction senders)
     */
    QFuture<QMap<QString, QMap<QString, MessageReactionSender>>> fetchPendingReactions(const QString &accountJid);

    /**
     * Fetches the last message from the database synchronously.
     */
    Message _fetchLastMessage(const QString &accountJid, const QString &chatJid);

    QFuture<QString> firstContactMessageId(const QString &accountJid, const QString &chatJid, int index);

    bool _hasMessage(const QString &accountJid, const QString &chatJid, const QString &groupChatSenderId);

    /**
     * Returns the count of the latest contact messages after a specified message.
     *
     * @param accountJid JID of the account
     * @param chatJid JID of the chat
     * @param messageIdBegin ID of the message to start the counting after it
     *
     * @return the message count
     */
    QFuture<int> latestContactMessageCount(const QString &accountJid, const QString &chatJid, const QString &messageIdBegin);
    int _latestContactMessageCount(const QString &accountJid, const QString &chatJid, const QString &messageIdBegin);

    QFuture<int> markedMessageCount(const QString &accountJid, const QString &chatJid);
    int _markedMessageCount(const QString &accountJid, const QString &chatJid);

    /**
     * Checks Message::isModifiable() and MAX_MESSAGE_MODIFICATION_COUNT.
     *
     * Only the messages until "referenceTime" (i.e., the time of the modification) are counted.
     * Otherwise, a modification received after more recent messages (e.g., from an archive)
     * would be rejected because of messages that have been exchanged after the modification.
     */
    QFuture<bool> isMessageModifiable(const Message &message, bool modifiedByOwnUser, const QDateTime &referenceTime);
    bool _isMessageModifiable(const Message &message, bool modifiedByOwnUser, const QDateTime &referenceTime);

    /**
     * Adds a message to the database.
     */
    QFuture<void> addMessage(const Message &message, MessageOrigin origin);
    Q_SIGNAL void messageAdded(const Message &msg, MessageOrigin origin);

    void _addMessage(Message message, MessageOrigin origin);

    /**
     * Updates a stored message or adds it if it is not stored.
     */
    QFuture<void> addOrUpdateMessage(const Message &message, MessageOrigin origin, const std::function<void(Message &)> &update);

    /**
     * Loads a message, runs the update lambda and writes it to the DB again.
     *
     * @param accountJid JID of account
     * @param chatJid JID of the chat
     * @param messageId ID of the message
     * @param updateMsg Function that changes the message
     */
    QFuture<void> updateMessage(const QString &accountJid, const QString &chatJid, const QString &messageId, const std::function<void(Message &)> &updateMsg);

    /**
     * Loads exactly the passed message instead of any message with the same ID, runs an update
     * function and writes it to the DB again.
     *
     * @param message message to be updated
     * @param updateMsg function that changes the message
     */
    QFuture<void> updateMessage(const Message &message, const std::function<void(Message &)> &updateMsg);
    Q_SIGNAL void messageUpdated(const Message &message);

    /**
     * Removes all messages from an account.
     *
     * @param accountJid JID of the account whose messages are being removed
     */
    QFuture<void> removeMessages(const QString &accountJid);

    /**
     * Removes all messages from an account's chat.
     *
     * @param accountJid JID of the account whose messages are being removed
     * @param chatJid JID of the chat whose messages are being removed
     */
    QFuture<void> removeMessages(const QString &accountJid, const QString &chatJid);
    Q_SIGNAL void messagesRemoved(const QString &accountJid, const QString &chatJid);

    /**
     * Removes a chat message locally.
     *
     * @param accountJid JID of account
     * @param chatJid JID of the chat
     * @param messageId ID of the message
     */
    QFuture<void> removeMessage(const QString &accountJid, const QString &chatJid, const QString &messageId);

    /**
     * Removes exactly the passed chat message locally instead of any message with the same ID.
     */
    QFuture<void> removeMessage(const Message &message);
    Q_SIGNAL void messageRemoved(const Message &message, const Message &newLastMessage);

    /**
     * Removes the retracted message if "check" returns true for it.
     */
    QFuture<void>
    applyMessageRetraction(const QString &accountJid, const QString &chatJid, const QString &messageId, const std::function<bool(const Message &)> &check);

    using AcceptSources = std::function<std::optional<QXmpp::FileSharing::AcceptedSources>(const Message &, const File &)>;

    /**
     * Adds additional file sources to a file.
     *
     * messageId is the ID the sources are attached to (XEP-0367): the stanza ID assigned by the
     * group chat if groupChat is set, otherwise the origin ID or the ID of the message, also of a
     * corrected one.
     *
     * senderId identifies who attached the sources, it is stored for sources of others than the
     * sender of the file.
     *
     * acceptSources returns the sources to add for the stored message and file, if any.
     * The whole message is fetched and messageUpdated() is emitted.
     *
     * If the message is not stored yet, e.g., because it is on an older page of the archive, the
     * sources are attached once it is added. They are kept in memory for a limited time.
     */
    QFuture<void> attachFileSources(const QString &accountJid,
                                    const QString &chatJid,
                                    const QString &messageId,
                                    bool groupChat,
                                    const QString &fileId,
                                    const QString &senderId,
                                    const AcceptSources &acceptSources,
                                    const QString &sourcesMessageId = {});
    Q_SIGNAL void fileSourcesAttached(const Message &message, qint64 fileId);

    /**
     * Fetches a draft message from the database.
     */
    QFuture<std::optional<Message>> fetchDraftMessage(const QString &accountJid, const QString &chatJid);

    /**
     * Adds a draft message to the database.
     */
    QFuture<void> addDraftMessage(const Message &msg);
    Q_SIGNAL void draftMessageAdded(const Message &msg);

    /**
     * Updates a draft message from the database.
     */
    QFuture<void> updateDraftMessage(const QString &accountJid, const QString &chatJid, const std::function<void(Message &)> &update);
    Q_SIGNAL void draftMessageUpdated(const Message &msg);

    /**
     * Removes a draft message from the database.
     */
    QFuture<void> removeDraftMessage(const QString &accountJid, const QString &chatJid);
    Q_SIGNAL void draftMessageRemoved(const Message &newLastMessage);

private:
    void _addMessage(const Message &message);
    void _updateMessage(const QString &accountJid, const QString &chatJid, const QString &messageId, const std::function<void(Message &)> &updateMsg);
    void _updateMessage(const Message &oldMessage, const std::function<void(Message &)> &updateMsg);
    void _removeMessage(const Message &message);

    // Setters do INSERT OR REPLACE INTO
    void fetchLatestFileData();
    void _fetchLatestFileId();
    void _fetchLatestFileGroupId();
    void _setFiles(const QList<File> &files);
    void _removeFiles(const QString &accountJid);
    void _removeFiles(const QString &accountJid, const QString &chatJid);
    void _removeFiles(const QList<qint64> &fileIds);
    void _removeFiles(const QString &statement, const QueryBindValues &bindValues);
    QList<Message> _fetchMessagesFromQuery(QSqlQuery &query);
    QList<File> _fetchFiles(qint64 fileGroupId);

    void _fetchAdditionalData(QList<Message> &messages);

    void _fetchReactions(QList<Message> &messages);
    void _removeReactions(const QString &accountJid);
    void _removeReactions(const QString &accountJid, const QString &chatJid);
    void _removeReactions(const QString &accountJid, const QString &chatJid, const QString &messageId);

    static void _fetchGroupChatUsers(QList<Message> &messages);
    static void _fetchGroupChatUser(Message &message);

    void _fetchTrustLevels(QList<Message> &messages);
    void _fetchTrustLevel(Message &messages);

    void _fetchReply(Message &message);

    /**
     * Fetches the stored version of the passed message by its ID and timestamp.
     */
    std::optional<Message> _fetchMessage(const Message &message);
    std::optional<Message> _fetchDraftMessage(const QString &accountJid, const QString &chatJid);

    /**
     * Checks whether a message already exists in the database
     */
    bool _checkMessageExists(const Message &message);

    /**
     * Checks whether there are more than "offset" messages from "timestamp" until "referenceTime".
     */
    bool
    _checkMoreRecentMessageExists(const QString &accountJid, const QString &chatJid, const QDateTime &timestamp, const QDateTime &referenceTime, int offset);

    Message _initializeLastMessage(const QString &accountJid, const QString &chatJid);

    // Sources attached to a file of a message.
    struct FileSourcesAttachment {
        QString accountJid;
        QString chatJid;
        QString messageId;
        bool groupChat = false;
        QString fileId;
        QString senderId;
        AcceptSources acceptSources;
        QDateTime received;
        // the ID of the message attaching the sources, for retracting it with the message
        QString sourcesMessageId;
    };

    // Returns whether the message has been found.
    bool _attachFileSources(const FileSourcesAttachment &attachment);
    // Attaches the waiting sources of files of the added message.
    void _attachWaitingFileSources(const Message &message);

    qint64 m_latestFileId = -1;
    qint64 m_latestFileGroupId = -1;
    // Sources whose message is not stored yet, only accessed by the database thread.
    std::vector<FileSourcesAttachment> m_waitingFileSources;

    static MessageDb *s_instance;
};
