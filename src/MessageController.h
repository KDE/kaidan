// SPDX-FileCopyrightText: 2017 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2019 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2020 Yury Gubich <blue@macaw.me>
// SPDX-FileCopyrightText: 2020 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2020 caca hueto <cacahueto@olomono.de>
// SPDX-FileCopyrightText: 2022 Bhavy Airi <airiragahv@gmail.com>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// std
#include <map>
// QXmpp
#include <QXmppMessageReceiptManager.h>
#include <QXmppMessages.h>
// Kaidan
#include "Message.h"

class AccountSettings;
class ClientController;
class Connection;
class EncryptionController;
class FileSharingController;
class QXmppClient;
class QXmppMamManager;
class QXmppMessage;
class QXmppMessageReceiptManager;
class RosterController;

struct RosterItem;

class MessageController : public QObject
{
    Q_OBJECT

public:
    MessageController(AccountSettings *accountSettings,
                      Connection *connection,
                      EncryptionController *encryptionController,
                      RosterController *rosterController,
                      FileSharingController *fileSharingController,
                      QXmppClient *client,
                      QXmppMamManager *mamManager,
                      QXmppMessageReceiptManager *messageReceiptManager,
                      QObject *parent = nullptr);

    /**
     * Sends a message.
     *
     * It is end-to-end encrypted if the encryption is enabled for the chat, see selectEncryption().
     * If there are no devices to encrypt for, sending fails with
     * QXmpp::SendError::NoEncryptionRecipients instead of sending the message unencrypted.
     */
    QFuture<QXmpp::SendResult> send(QXmppMessage &&message);

    /**
     * Stores and sends a message with the encryption of its chat.
     */
    void sendMessageWithChatEncryption(Message message);

    void sendPendingData();

    /**
     * Returns the encryption of the message's chat, which is stored for a message until it is sent.
     */
    QXmpp::EncryptionMethod currentEncryption(const Message &message) const;

    void sendChatState(const QString &chatJid, bool isGroupChat, const QXmppMessage::State state);
    Q_SIGNAL void chatStateReceived(const QString &senderJid, QXmppMessage::State state);

    void markMessageAsRead(const RosterItem &rosterItem, const QString &messageId);

    Q_SIGNAL void contactMessageRead(const QString &accountJid, const QString &chatJid);

    QFuture<QXmpp::SendResult> sendMessageReaction(const QString &chatJid, const QString &messageId, bool isGroupChatMessage, const QList<QString> &emojis);

    void updateMessageReactionsAfterSending(const QString &chatJid, const QString &messageId, const QString &senderJid);

    void sendPendingMessage(Message message);

    /**
     * Sends the files of a message again, e.g., after uploading them failed.
     */
    Q_INVOKABLE void resendFiles(const QString &chatJid, const QString &messageId);

    void retractMessage(const Message &message);

    QFuture<bool> retrieveBacklogMessages(const QString &jid, bool isGroupChat, const QString &oldestMessageStanzaId = QLatin1String(""));

private:
    void handleAllFilesCanceled(const Message &message);

    void retrieveMessages();
    void retrieveInitialMessages();

    /**
     * Retrieves one message before offsetMessageId with a body or shared files.
     *
     * offsetMessageId must be "" instead of a default-consctructed string to retrieve the latest
     * message with the given JID
     */
    void retrieveInitialMessage(const QString &jid, bool isGroupChat, const QString &offsetMessageId = QLatin1String(""));
    void retrieveAllMessages(const QString &groupChatJid = {});
    void retrieveCatchUpMessages(const QString &latestMessageStanzaId, const QString &groupChatJid = {});

    void selectEncryption(QXmpp::Messages::EncryptionSelection &selection);
    QXmpp::HookResult handleReceivedMessage(QXmpp::Messages::Context &context);

    /**
     * Handles incoming messages from the server.
     */
    void handleMessage(const QXmpp::Messages::Context &context, MessageOrigin origin);

    void updateLatestMessage(const QString &chatJid, const QString &stanzaId, const QDateTime &timestamp, bool receivedFromGroupChat);

    /**
     * Handles a message that may contain a read marker.
     *
     * @return whether the message is handled because it contains a read marker
     */
    bool handleReadMarker(const QXmppMessage &message, const QString &senderJid, const QString &recipientJid, bool isOwnMessage);

    bool handleReaction(const QXmppMessage &message, const QString &chatJid, const QString &senderJid);
    bool handleFileSourcesAttachments(const QXmpp::Messages::Context &context, const QString &chatJid, bool isOwn, const QString &groupChatSenderId);

    bool handleCorrection(const Message &message, const QString &accountJid, const QString &chatJid, const QString &replaceId, MessageOrigin origin);

    /**
     * @return whether the message is a retraction or a tombstone and has thus been handled
     */
    bool handleRetraction(const QXmpp::Messages::Context &context,
                          const QString &accountJid,
                          const QString &chatJid,
                          bool isOwnMessage,
                          const QString &groupChatSenderId);

    /**
     * Updates a message's delivery state and stores the received "stanzaId" if the message is sent
     * from this device and reflected from a group chat or the chat with oneself.
     *
     * The "stanzaId" is updated to be used when the message is referenced (e.g., if message reactions
     * are sent for it).
     */
    static bool updateReflectedMessage(Message &message, const QString &stanzaId);

    /**
     * Returns whether the whole body of a message is a fallback for content that is not supported.
     */
    static bool isUnsupportedFallbackOnly(const QXmppMessage &message);

    static void parseSharedFiles(const QList<QXmppFileShare> &sharedFiles, const QXmppBitsOfBinaryDataList &dataBlobs, Message &messageToEdit);

    void sendPendingMessages();
    void sendHeldMessages(const QString &chatJid);
    void handleSendResult(const QString &accountJid,
                          const QString &chatJid,
                          const QString &messageId,
                          QXmpp::EncryptionMethod attemptedEncryption,
                          QXmpp::Result<QXmpp::Messages::Sent> &&result);
    void updateEncryptionOfPendingMessages(const QString &chatJid = {});
    void sendPendingMessageReactions();
    void sendPendingMessageRetractions();
    void sendPendingReadMarkers();

    void sendReadMarker(const RosterItem &rosterItem, const QString &messageId);

    /**
     * Sends the retraction of an own message and removes the message once it has been sent.
     *
     * If the message cannot be retracted anymore, the retraction is not sent and an error is stored
     * instead.
     */
    void sendMessageRetraction(const Message &message);
    void sendMessageRetractionWithinLimits(const Message &message);
    void handleMessageRetractionError(const Message &message, const QString &errorText);

    AccountSettings *const m_accountSettings;
    Connection *const m_connection;
    EncryptionController *const m_encryptionController;
    RosterController *const m_rosterController;
    FileSharingController *const m_fileSharingController;
    QXmppClient *const m_client;
    QXmppMamManager *const m_mamManager;
    QXmppMessageReceiptManager *const m_messageReceiptManager;

    // Messages of a chat waiting for a message with files to be sent, by chat JID
    std::map<QString, QList<Message>> m_heldMessages;
    // Other stanzas of a chat waiting for it, e.g., reactions, corrections or retractions
    struct HeldStanza {
        QXmppMessage message;
        std::shared_ptr<QPromise<QXmpp::SendResult>> promise;
    };
    std::map<QString, QList<HeldStanza>> m_heldStanzas;
};
