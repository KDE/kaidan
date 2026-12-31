// SPDX-FileCopyrightText: 2017 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2019 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2019 Filipe Azevedo <pasnox@gmail.com>
// SPDX-FileCopyrightText: 2020 Yury Gubich <blue@macaw.me>
// SPDX-FileCopyrightText: 2020 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2020 caca hueto <cacahueto@olomono.de>
// SPDX-FileCopyrightText: 2022 Bhavy Airi <airiragahv@gmail.com>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "MessageController.h"

// Qt
#include <QUrl>
// QXmpp
#include <QXmppBitsOfBinaryDataList.h>
#include <QXmppE2eeMetadata.h>
#include <QXmppEncryptedFileSource.h>
#include <QXmppFallback.h>
#include <QXmppFileMetadata.h>
#include <QXmppFileSharingManager.h>
#include <QXmppHash.h>
#include <QXmppHttpFileSource.h>
#include <QXmppMamManager.h>
#include <QXmppMessageContext.h>
#include <QXmppMessageReaction.h>
#include <QXmppMessageRetraction.h>
#include <QXmppMixInvitation.h>
#include <QXmppThumbnail.h>
#include <QXmppUtils.h>
// Kaidan
#include "Account.h"
#include "AccountDb.h"
#include "Algorithms.h"
#include "EncryptionController.h"
#include "FileSharingController.h"
#include "FutureUtils.h"
#include "Globals.h"
#include "GroupChatUser.h"
#include "GroupChatUserDb.h"
#include "KaidanCoreLog.h"
#include "MainController.h"
#include "MediaUtils.h"
#include "MessageDb.h"
#include "RosterController.h"
#include "RosterDb.h"
#include "RosterModel.h"

// Number of messages fetched at once when loading MAM backlog
constexpr int MAM_BACKLOG_FETCH_COUNT = 40;

using QXmpp::Namespace;
using QXmpp::namespaceUri;
using QXmpp::Messages::DecryptionState;

MessageController::MessageController(AccountSettings *accountSettings,
                                     Connection *connection,
                                     EncryptionController *encryptionController,
                                     RosterController *rosterController,
                                     FileSharingController *fileSharingController,
                                     QXmppClient *client,
                                     QXmppMamManager *mamManager,
                                     QXmppMessageReceiptManager *messageReceiptManager,
                                     QObject *parent)
    : QObject(parent)
    , m_accountSettings(accountSettings)
    , m_connection(connection)
    , m_encryptionController(encryptionController)
    , m_rosterController(rosterController)
    , m_fileSharingController(fileSharingController)
    , m_client(client)
    , m_mamManager(mamManager)
    , m_messageReceiptManager(messageReceiptManager)
{
    connect(m_rosterController, &RosterController::latestStateReceived, this, &MessageController::retrieveMessages);

    connect(m_fileSharingController, &FileSharingController::allFilesCanceled, this, &MessageController::handleAllFilesCanceled);

    // Pending messages use the encryption currently set.
    connect(m_accountSettings, &AccountSettings::encryptionRuleChanged, this, [this]() {
        updateEncryptionOfPendingMessages();
    });
    connect(m_rosterController, &RosterController::encryptionRuleChanged, this, &MessageController::updateEncryptionOfPendingMessages);

    auto hooks = m_client->hooks(this);
    hooks.add<QXmpp::Messages::SelectEncryption>(this, &MessageController::selectEncryption);
    hooks.add<QXmpp::Messages::Received>(this, &MessageController::handleReceivedMessage);
    // OMEMO 0 encrypts only the body. Devices supporting only OMEMO 0 get chat states, the
    // markers of corrections and replies, receipts, read markers, retractions and reactions in
    // the clear, as other clients send them. Thus, the server can see the emojis of reactions.
    hooks.add<QXmpp::Messages::PrepareBodyOnly>([](QXmpp::Messages::BodyOnlyMessage &message) {
        message.allowLowRiskElements();
        message.unprotectedNamespaces().append(namespaceUri(Namespace::Reactions0));
    });

    connect(m_messageReceiptManager, &QXmppMessageReceiptManager::messageDelivered, this, [this](const QString &jid, const QString &messageId) {
        const auto accountJid = m_accountSettings->jid();
        const auto chatJid = QXmppUtils::jidToBareJid(jid);

        MessageDb::instance()->updateMessage(accountJid, chatJid, messageId, [accountJid, chatJid](Message &message) {
            // Only the recipient of the message is allowed to confirm its delivery.
            if (message.accountJid == accountJid && message.chatJid == chatJid) {
                message.deliveryState = Enums::DeliveryState::Delivered;
                message.errorText.clear();
            }
        });
    });
}

QFuture<QXmpp::SendResult> MessageController::send(QXmppMessage &&message)
{
    auto promise = std::make_shared<QPromise<QXmpp::SendResult>>();
    promise->start();

    // Stanzas referring to messages of a chat, e.g., reactions, corrections or retractions, are
    // sent after a message with files that has not been sent yet, since they may refer to it.
    const auto recipientJid = QXmpp::Jid::fromString(message.to());
    const auto chatJid = recipientJid ? recipientJid->bare().toString() : QString();
    if (m_heldMessages.contains(chatJid)) {
        m_heldStanzas[chatJid].append({std::move(message), promise});
        return promise->future();
    }

    m_client->send(std::move(message)).then(this, [promise](QXmpp::SendResult &&result) mutable {
        reportFinishedResult(*promise, result);
    });

    return promise->future();
}

void MessageController::sendMessageWithChatEncryption(Message message)
{
    message.encryption = currentEncryption(message);

    MessageDb::instance()->addMessage(message, MessageOrigin::UserInput);
    sendPendingMessage(std::move(message));
}

QXmpp::EncryptionMethod MessageController::currentEncryption(const Message &message) const
{
    // Until a message is sent, OMEMO 2 only indicates that it is encrypted. With
    // RosterItem::EncryptionRule::Omemo2AndOmemo0, QXmpp selects the version for each device and the
    // version actually used is stored after sending.
    const auto rosterItem = RosterModel::instance()->item(message.accountJid, message.chatJid);
    const auto isEncryptionEnabled = rosterItem && rosterItem->effectiveEncryptionRule() != RosterItem::EncryptionRule::NoEncryption;
    return isEncryptionEnabled ? QXmpp::Omemo2 : QXmpp::NoEncryption;
}

void MessageController::updateEncryptionOfPendingMessages(const QString &chatJid)
{
    // The encryption is selected while sending. The stored one of pending messages is updated after
    // changing an encryption rule, so that the messages show the encryption they will be sent with.
    MessageDb::instance()->fetchPendingMessages(m_accountSettings->jid()).then(this, [this, chatJid](QList<Message> &&messages) {
        for (const auto &message : std::as_const(messages)) {
            if (!chatJid.isEmpty() && message.chatJid != chatJid) {
                continue;
            }

            if (const auto encryption = currentEncryption(message); message.encryption != encryption) {
                MessageDb::instance()->updateMessage(message.accountJid, message.chatJid, message.id, [encryption](Message &msg) {
                    // A message sent in the meantime keeps the encryption actually used.
                    if (msg.deliveryState == Enums::DeliveryState::Pending) {
                        msg.encryption = encryption;
                    }
                });
            }
        }
    });
}

void MessageController::sendPendingData()
{
    sendPendingMessages();
    sendPendingMessageReactions();
    sendPendingMessageRetractions();
    sendPendingReadMarkers();
}

void MessageController::sendChatState(const QString &chatJid, bool isGroupChat, const QXmppMessage::State state)
{
    QXmppMessage message;

    if (isGroupChat) {
        message.setType(QXmppMessage::GroupChat);
    }

    message.setTo(chatJid);
    message.setState(state);
    send(std::move(message));
}

QFuture<QXmpp::SendResult>
MessageController::sendMessageReaction(const QString &chatJid, const QString &messageId, bool isGroupChatMessage, const QList<QString> &emojis)
{
    QXmppMessageReaction reaction;
    reaction.setMessageId(messageId);
    reaction.setEmojis(emojis);

    QXmppMessage message;

    if (isGroupChatMessage) {
        message.setType(QXmppMessage::GroupChat);
    }

    message.setTo(chatJid);
    message.setStamp(QDateTime::currentDateTimeUtc());
    message.addHint(QXmppMessage::Store);
    message.setReaction(reaction);
    message.setReceiptRequested(!isGroupChatMessage);

    return send(std::move(message));
}

void MessageController::updateMessageReactionsAfterSending(const QString &chatJid, const QString &messageId, const QString &senderId)
{
    MessageDb::instance()->updateMessage(m_accountSettings->jid(), chatJid, messageId, [senderId](Message &message) {
        auto &reactionSenders = message.reactionSenders;
        auto &reactionSender = reactionSenders[senderId];
        reactionSender.latestTimestamp = QDateTime::currentDateTimeUtc();
        auto &reactions = reactionSender.reactions;

        for (auto itr = reactions.begin(); itr != reactions.end();) {
            switch (auto &deliveryState = itr->deliveryState) {
            case MessageReactionDeliveryState::PendingAddition:
            case MessageReactionDeliveryState::ErrorOnAddition:
                deliveryState = MessageReactionDeliveryState::Sent;
                ++itr;
                break;
            case MessageReactionDeliveryState::PendingRemovalAfterSent:
            case MessageReactionDeliveryState::PendingRemovalAfterDelivered:
            case MessageReactionDeliveryState::ErrorOnRemovalAfterSent:
            case MessageReactionDeliveryState::ErrorOnRemovalAfterDelivered:
                itr = reactions.erase(itr);
                break;
            default:
                ++itr;
                break;
            }
        }

        // Remove the reaction sender if it has no reactions anymore.
        if (reactions.isEmpty()) {
            reactionSenders.remove(senderId);
        }
    });
}

// Whether sending the files of a message has been canceled or failed, so it is only sent again on
// request (MessageController::resendFiles()).
static bool isUploadStopped(const Message &message)
{
    return std::ranges::any_of(message.files, [](const File &file) {
        return file.transferState == File::TransferState::CanceledByUser || file.transferState == File::TransferState::Failed;
    });
}

void MessageController::sendPendingMessage(Message message)
{
    // A message with files is sent once their metadata has been generated. Later messages of the
    // chat wait for it, so the order of the messages is kept.
    if (const auto held = m_heldMessages.find(message.chatJid); held != m_heldMessages.end()) {
        if (!std::ranges::contains(held->second, message.id, &Message::id)) {
            held->second.append(std::move(message));
        }
        return;
    }

    if (m_connection->state() == Enums::ConnectionState::StateConnected) {
        // The encryption selected when sending is used, also for messages composed while the
        // encryption was different, e.g., while being offline.
        message.encryption = currentEncryption(message);
        message.receiptRequested = !message.isGroupChatMessage();

        auto handleResult =
            [this, accountJid = m_accountSettings->jid(), chatJid = message.chatJid, messageId = message.id, attemptedEncryption = message.encryption](
                QXmpp::Result<QXmpp::Messages::Sent> &&result) {
                handleSendResult(accountJid, chatJid, messageId, attemptedEncryption, std::move(result));
            };

        if (message.files.isEmpty()) {
            m_client->sendMessage(message.createStanza()).then(this, std::move(handleResult));
        } else {
            const auto chatJid = message.chatJid;
            m_heldMessages.try_emplace(chatJid);

            // Failed uploads are handled by the file sharing controller.
            m_fileSharingController->sendMessageWithFiles(message, message.createStanza(), std::move(handleResult)).then(this, [this, chatJid]() {
                sendHeldMessages(chatJid);
            });
        }
    }
}

void MessageController::sendHeldMessages(const QString &chatJid)
{
    const auto held = m_heldMessages.find(chatJid);
    if (held == m_heldMessages.end()) {
        return;
    }

    // Messages held from now on wait until the held ones have been fetched.
    const auto messages = std::exchange(held->second, {});

    // The held messages may have been corrected or canceled in the meantime.
    MessageDb::instance()->fetchPendingMessages(m_accountSettings->jid()).then(this, [this, chatJid, messages](QList<Message> &&pendingMessages) {
        auto held = m_heldMessages.extract(chatJid);
        const auto laterMessages = held.empty() ? QList<Message>{} : std::move(held.mapped());

        for (const auto &message : messages) {
            const auto pendingMessage = std::ranges::find(pendingMessages, message.id, &Message::id);
            if (pendingMessage != pendingMessages.end() && !isUploadStopped(*pendingMessage)) {
                sendPendingMessage(*pendingMessage);
            }
        }

        for (const auto &message : laterMessages) {
            sendPendingMessage(message);
        }

        // They are held again if one of the messages above has files.
        auto heldStanzas = m_heldStanzas.extract(chatJid);
        if (!heldStanzas.empty()) {
            for (auto &stanza : heldStanzas.mapped()) {
                send(std::move(stanza.message)).then(this, [promise = stanza.promise](QXmpp::SendResult &&result) {
                    reportFinishedResult(*promise, result);
                });
            }
        }
    });
}

void MessageController::handleSendResult(const QString &accountJid,
                                         const QString &chatJid,
                                         const QString &messageId,
                                         QXmpp::EncryptionMethod attemptedEncryption,
                                         QXmpp::Result<QXmpp::Messages::Sent> &&result)
{
    if (const auto error = std::get_if<QXmppError>(&result)) {
        qCWarning(KAIDAN_CORE_LOG) << "Could not send message:" << error->description;

        // The message is not sent unencrypted without asking the user, since the
        // server could hide the devices.
        const auto errorText = error->value<QXmpp::SendError>() == QXmpp::SendError::NoEncryptionRecipients
            ? tr("Message could not be encrypted because there are no trusted devices.")
            : tr("Message could not be sent.");

        Q_EMIT MainController::instance()->passiveNotificationRequested(errorText);

        // The stored encryption is updated for indicating that resending the message
        // after disabling the encryption sends it unencrypted.
        MessageDb::instance()->updateMessage(accountJid, chatJid, messageId, [errorText, attemptedEncryption](Message &msg) {
            msg.deliveryState = Enums::DeliveryState::Error;
            msg.errorText = errorText;
            msg.encryption = attemptedEncryption;
        });
    } else {
        // QXmpp reports the OMEMO version used for at least one device.
        const auto encryption = QXmpp::E2ee::toMethod(std::get<QXmpp::Messages::Sent>(result).encryption());

        MessageDb::instance()->updateMessage(accountJid, chatJid, messageId, [encryption](Message &msg) {
            msg.deliveryState = Enums::DeliveryState::Sent;
            msg.errorText.clear();
            msg.encryption = encryption;
        });
    }
}

void MessageController::resendFiles(const QString &chatJid, const QString &messageId)
{
    MessageDb::instance()->fetchMessage(m_accountSettings->jid(), chatJid, messageId).then(this, [this](std::optional<Message> &&message) {
        if (!message) {
            return;
        }

        if (message->isSent()) {
            m_fileSharingController->attachSources(*message);
        } else {
            sendPendingMessage(std::move(*message));
        }
    });
}

void MessageController::handleAllFilesCanceled(const Message &message)
{
    if (!message.isOwn) {
        return;
    }

    // The message has no text. The recipients would wait for files that are never sent otherwise.
    if (message.isSent()) {
        retractMessage(message);
    } else {
        MessageDb::instance()->removeMessage(message);
    }
}

void MessageController::retractMessage(const Message &message)
{
    // The message is kept until the retraction has been sent.
    MessageDb::instance()->updateMessage(message.accountJid, message.chatJid, message.referenceId(), [](Message &message) {
        message.retractionState = Message::RetractionState::Pending;
        message.errorText.clear();
    });

    if (ConnectionState(m_connection->state()) == Enums::ConnectionState::StateConnected) {
        sendMessageRetraction(message);
    }
}

// Retrieves the messages of the chat with jid from the own archive, or from the archive of the group
// chat. If jid is empty, the messages of all chats are retrieved from the own archive.
static QXmppTask<QXmpp::Mam::RetrieveResult>
retrieveFromArchive(QXmppMamManager *manager, const QString &jid, bool isGroupChat, const QXmppResultSetQuery &resultSetQuery = {})
{
    const auto parsedJid = QXmpp::Jid::fromString(jid);

    // Without a JID, QXmpp would retrieve the messages of all chats.
    if (!parsedJid && !jid.isEmpty()) {
        return makeReadyTask<QXmpp::Mam::RetrieveResult>(QXmppError{QStringLiteral("Invalid JID: ") + jid, {}});
    }

    return manager->retrieve(isGroupChat ? QXmpp::Mam::Query{.to = parsedJid, .resultSetQuery = resultSetQuery}
                                         : QXmpp::Mam::Query{.with = parsedJid, .resultSetQuery = resultSetQuery});
}

QFuture<bool> MessageController::retrieveBacklogMessages(const QString &jid, bool isGroupChat, const QString &oldestMessageStanzaId)
{
    auto promise = std::make_shared<QPromise<bool>>();
    promise->start();

    QXmppResultSetQuery queryLimit;
    queryLimit.setMax(MAM_BACKLOG_FETCH_COUNT);
    queryLimit.setBefore(oldestMessageStanzaId);

    // TODO: Find out why sometimes messages are not correctly retrieved (maybe not even correctly parsed, at least with Tigase)
    retrieveFromArchive(m_mamManager, jid, isGroupChat, queryLimit).then(this, [this, promise](QXmpp::Mam::RetrieveResult &&result) mutable {
        if (auto error = std::get_if<QXmppError>(&result)) {
            qCDebug(KAIDAN_CORE_LOG) << "Could not retrieve backlog messages:" << error->description;
            reportFinishedResult(*promise, false);
        } else {
            const auto page = std::get<QXmpp::Mam::Page>(std::move(result));

            for (const auto &context : page.messages) {
                handleMessage(context, MessageOrigin::MamBacklog);
            }

            reportFinishedResult(*promise, page.result.complete);
        }
    });

    return promise->future();
}

void MessageController::markMessageAsRead(const RosterItem &rosterItem, const QString &messageId)
{
    RosterDb::instance()->updateItem(rosterItem.accountJid, rosterItem.jid, [messageId](RosterItem &item) {
        item.lastReadContactMessageId = messageId;
        item.readMarkerPending = true;
    });

    if (rosterItem.readMarkerSendingEnabled && m_connection->state() == Enums::ConnectionState::StateConnected) {
        sendReadMarker(rosterItem, messageId);
    }
}

void MessageController::retrieveMessages()
{
    // TODO: Retrieve initial messages only if MAM is enabled

    // If Kaidan already retrieved initial messages, request all new messages from the server since
    // then.
    // If Kaidan already tried to retrieve the initial messages but there is none, request all
    // messages in order to get the messages since the last request.
    // If it is Kaidan's first login with the account, request one initial message for each roster
    // item.
    if (m_accountSettings->initialMessagesRetrieved()) {
        AccountDb::instance()->fetchLatestMessageStanzaId(m_accountSettings->jid()).then(this, [this](QString &&stanzaId) {
            if (stanzaId.isEmpty()) {
                retrieveAllMessages();
            } else {
                retrieveCatchUpMessages(stanzaId);
            }
        });

        // TODO: Check whether the own server supports archiving group chat messages and skip the retrieval for each group chat in that case
        for (const auto &rosterItem : RosterModel::instance()->items(m_accountSettings->jid())) {
            if (rosterItem.isGroupChat() && !rosterItem.isDeletedGroupChat()) {
                if (rosterItem.latestGroupChatMessageStanzaId.isEmpty()) {
                    retrieveAllMessages(rosterItem.jid);
                } else {
                    retrieveCatchUpMessages(rosterItem.latestGroupChatMessageStanzaId, rosterItem.jid);
                }
            }
        }
    } else {
        retrieveInitialMessages();
    }
}

void MessageController::retrieveInitialMessages()
{
    for (const auto &rosterItem : RosterModel::instance()->items(m_accountSettings->jid())) {
        retrieveInitialMessage(rosterItem.jid, rosterItem.isGroupChat());
    }
}

void MessageController::retrieveInitialMessage(const QString &jid, bool isGroupChat, const QString &offsetMessageId)
{
    QXmppResultSetQuery queryLimit;
    queryLimit.setMax(1);
    queryLimit.setBefore(offsetMessageId);

    retrieveFromArchive(m_mamManager, jid, isGroupChat, queryLimit).then(this, [this, jid, isGroupChat](QXmpp::Mam::RetrieveResult &&result) mutable {
        if (auto error = std::get_if<QXmppError>(&result)) {
            qCDebug(KAIDAN_CORE_LOG) << "Could not retrieve initial message:" << error->description;
        } else {
            const auto page = std::get<QXmpp::Mam::Page>(std::move(result));

            if (!page.messages.empty()) {
                const auto &context = page.messages.front();
                const auto &message = context.message();

                if (message.body().isEmpty() && message.sharedFiles().isEmpty()) {
                    retrieveInitialMessage(jid, isGroupChat, page.result.resultSetReply.first());
                } else {
                    handleMessage(context, MessageOrigin::MamInitial);
                }
            }
        }
    });
}

void MessageController::retrieveAllMessages(const QString &groupChatJid)
{
    retrieveFromArchive(m_mamManager, groupChatJid, true).then(this, [this, groupChatJid](QXmpp::Mam::RetrieveResult &&result) mutable {
        if (auto error = std::get_if<QXmppError>(&result)) {
            qCDebug(KAIDAN_CORE_LOG) << "Could not retrieve all messages:" << error->description;
        } else {
            const auto page = std::get<QXmpp::Mam::Page>(std::move(result));

            for (const auto &context : page.messages) {
                handleMessage(context, MessageOrigin::MamCatchUp);

                // Send delivery receipts for the retrieved message.
                m_messageReceiptManager->handleMessage(context);
            }

            // The following pages are retrieved like the messages received while being offline.
            if (const auto last = page.result.resultSetReply.last(); !page.result.complete && !last.isEmpty()) {
                retrieveCatchUpMessages(last, groupChatJid);
            }
        }
    });
}

void MessageController::retrieveCatchUpMessages(const QString &latestMessageStanzaId, const QString &groupChatJid)
{
    QXmppResultSetQuery queryLimit;
    queryLimit.setAfter(latestMessageStanzaId);

    retrieveFromArchive(m_mamManager, groupChatJid, true, queryLimit).then(this, [this, groupChatJid](QXmpp::Mam::RetrieveResult &&result) mutable {
        if (auto error = std::get_if<QXmppError>(&result)) {
            qCDebug(KAIDAN_CORE_LOG) << "Could not retrieve catch-up messages:" << error->description;
        } else {
            const auto page = std::get<QXmpp::Mam::Page>(std::move(result));

            for (const auto &context : page.messages) {
                handleMessage(context, MessageOrigin::MamCatchUp);

                // Send delivery receipts for the retrieved message.
                m_messageReceiptManager->handleMessage(context);
            }

            if (const auto last = page.result.resultSetReply.last(); !page.result.complete && !last.isEmpty()) {
                retrieveCatchUpMessages(last, groupChatJid);
            }
        }
    });
}

void MessageController::handleMessage(const QXmpp::Messages::Context &context, MessageOrigin origin)
{
    const auto &msg = context.message();
    const auto decryptionState = context.decryptionState();
    const auto accountJid = m_accountSettings->jid();
    const auto senderJid = QXmppUtils::jidToBareJid(msg.from());

    // e.g. received twice or retrieved again via MAM, the message has been handled before
    if (decryptionState == DecryptionState::AlreadyDecrypted) {
        return;
    }

    if (msg.type() == QXmppMessage::Error) {
        MessageDb::instance()->updateMessage(accountJid, senderJid, msg.id(), [errorText{msg.error().text()}](Message &msg) {
            msg.deliveryState = Enums::DeliveryState::Error;
            msg.errorText = errorText;
        });
        return;
    }

    const auto receivedFromGroupChat = msg.type() == QXmppMessage::GroupChat;
    QString ownGroupChatParticipantId;
    bool isOwn;
    const auto groupChatSenderId = msg.mixParticipantId();

    if (receivedFromGroupChat) {
        // Skip messages from group chats that the user is not participating in.
        if (const auto groupChat = RosterModel::instance()->item(m_accountSettings->jid(), senderJid)) {
            ownGroupChatParticipantId = groupChat->groupChatParticipantId;
            isOwn = groupChatSenderId == ownGroupChatParticipantId;
        } else {
            return;
        }

    } else {
        isOwn = senderJid == accountJid;
    }

    // e.g. messages with invalid JIDs
    const auto conversationJid = context.conversationJid();
    if (!conversationJid) {
        return;
    }
    const auto chatJid = conversationJid->toString();
    const auto senderId = isOwn ? accountJid : receivedFromGroupChat ? groupChatSenderId : chatJid;
    const auto recipientJid = QXmppUtils::jidToBareJid(msg.to());

    if (const auto chatState = msg.state(); chatState != QXmppMessage::State::None) {
        Q_EMIT chatStateReceived(senderJid, chatState);
    }

    // XEP-0384 forbids repairing the encryption automatically, so the user is offered to do it.
    // Old messages retrieved via MAM do not tell anything about the current sessions.
    if ((decryptionState == DecryptionState::Failed || decryptionState == DecryptionState::Decrypted)
        && (origin == MessageOrigin::Stream || origin == MessageOrigin::MamCatchUp)) {
        const auto realSenderJid = isOwn ? accountJid : receivedFromGroupChat ? msg.mixUserJid() : senderJid;
        const auto senderName = receivedFromGroupChat && !isOwn ? msg.mixUserNick() : QString();

        // The real JID of group chat participants is needed for repairing the encryption.
        if (!realSenderJid.isEmpty()) {
            m_encryptionController->handleDecryption(chatJid, realSenderJid, senderName, decryptionState == DecryptionState::Decrypted);
        }
    }

    const auto messageId = msg.id();
    const auto stanzaIds = msg.stanzaIds();

    // Retrieve the appropriate stanza ID.
    //
    // Only the stanza ID added by the expected generating entity ("by" attribute) is used. That
    // way, the stored stanza ID can later be referenced reliably (e.g., for catch-up via MAM or for
    // spam/abuse reports). For group chat messages, the generating entity JID is the group chat
    // JID. Otherwise, it is the own account JID (for archived 1:1 messages).
    const auto generatingEntityJid = receivedFromGroupChat ? senderJid : accountJid;
    const auto itr = std::ranges::find(stanzaIds, generatingEntityJid, &QXmppStanzaId::by);

    QString stanzaId;

    if (itr != stanzaIds.cend()) {
        stanzaId = itr->id;
    } else if (receivedFromGroupChat) {
        // Use the message ID as a fallback for the stanza ID in case the group chat server does not
        // provide a stanza ID.
        // That is the case for ejabberd (at least until version 24.10).
        stanzaId = messageId;
    }

    const auto timestamp = msg.stamp().isValid() ? msg.stamp().toUTC() : QDateTime::currentDateTimeUtc();

    // Every message that is stored on the server is a candidate for being the message whose
    // stanza ID is used for retrieving offline (i.e., catch up) messages once connected.
    updateLatestMessage(chatJid, stanzaId, timestamp, receivedFromGroupChat);

    if (handleReadMarker(msg, senderJid, recipientJid, isOwn) || handleReaction(msg, chatJid, senderId)
        || handleRetraction(context, accountJid, chatJid, isOwn, groupChatSenderId)
        || handleFileSourcesAttachments(context, chatJid, isOwn, groupChatSenderId)) {
        return;
    }

    const auto qxmppReply = msg.reply();
    // Files of clients without stateless file sharing and of OMEMO Media Sharing are parsed by
    // QXmpp too.
    const auto receivedFiles = QXmpp::FileSharing::receivedFiles(context);
    // The quote of a reply and the URL of a shared file for clients without stateless file sharing
    // are not part of the body. Fallback markers in the clear next to an encryption of only the
    // body are not authenticated, QXmpp only keeps those of reply quotes.
    QList<QString> fallbackNamespaces;
    if (context.isFullyEncrypted() || context.decryptionState() == DecryptionState::NotEncrypted) {
        fallbackNamespaces.append(namespaceUri(Namespace::StatelessFileSharing0));
    }
    if (qxmppReply) {
        fallbackNamespaces.append(namespaceUri(Namespace::Reply0));
    }
    const auto messageBody = receivedFiles.bodyIsUrl ? QString() : msg.readFallbackRemovedText(QXmppFallback::Element::Body, fallbackNamespaces);
    // A message encrypted by this device and reflected by a group chat or the chat with oneself
    // has no decrypted body, because a sending device does not encrypt for itself.
    // It is needed for marking the sent message as delivered.
    // Other encrypted messages sent by this device (e.g., delivery receipts retrieved via MAM) have
    // no origin ID and are ignored.
    const auto reflectedEncrypted = decryptionState == DecryptionState::SentByThisDevice && !msg.originId().isEmpty();
    // Messages that could not be decrypted only have a fallback body.
    const auto undecrypted =
        decryptionState != DecryptionState::NotEncrypted && decryptionState != DecryptionState::Decrypted && !msg.e2eeFallbackBody().isEmpty();

    if (!reflectedEncrypted && !undecrypted && messageBody.isEmpty() && receivedFiles.files.isEmpty()) {
        return;
    }

    Message message;

    message.accountJid = accountJid;
    message.chatJid = chatJid;
    message.isOwn = isOwn;
    message.groupChatSenderId = groupChatSenderId;

    // Set a generated message ID for local use (removing a message locally etc.) if it is empty.
    // That behavior was detected for server messages.
    message.id = messageId.isEmpty() ? QXmppUtils::generateStanzaUuid() : messageId;

    message.originId = msg.originId();
    message.stanzaId = stanzaId;

    if (qxmppReply) {
        Message::Reply reply;

        if (receivedFromGroupChat) {
            if (const auto groupChatParticipantId = qxmppReply->to; groupChatParticipantId != ownGroupChatParticipantId) {
                reply.toGroupChatParticipantId = qxmppReply->to;
            }
        } else if (const auto toJid = qxmppReply->to; toJid != accountJid) {
            reply.toJid = toJid;
        }

        reply.id = qxmppReply->id;
        reply.quote = msg.readReplyQuoteFromBody();

        message.reply = reply;
    }

    message.isSpoiler = msg.isSpoiler();
    message.spoilerHint = msg.spoilerHint();

    // file sharing messages for backwards-compatibility are ignored
    if (std::ranges::contains(msg.fallbackMarkers(), namespaceUri(Namespace::StatelessFileSharing0), &QXmppFallback::forNamespace)
        && msg.sharedFiles().empty()) {
        return;
    }

    if (const auto &e2eeMetadata = context.e2eeMetadata()) {
        message.encryption = e2eeMetadata->encryption();
        message.senderKey = e2eeMetadata->senderKey();
    }

    parseSharedFiles(receivedFiles.files, message);

    if (decryptionState != DecryptionState::NotEncrypted && decryptionState != DecryptionState::Decrypted) {
        // The encryption is not announced by the message itself (e.g., via Explicit Message
        // Encryption) for all encryption protocols.
        const auto &encryptionNamespace = context.encryptionNamespace();
        const auto encryption = encryptionNamespace.isEmpty() ? msg.encryptionMethod() : QXmpp::E2ee::toMethod(encryptionNamespace);

        QString encryptionName = msg.encryptionName();

        // OMEMO 0 is called "legacy OMEMO" as in the rest of the user interface.
        if (encryption == QXmpp::Omemo0) {
            encryptionName = tr("legacy OMEMO");
        } else if (encryptionName.isEmpty() && !encryptionNamespace.isEmpty()) {
            encryptionName = QXmpp::E2ee::name(encryptionNamespace);
        }

        message.undecryptable = true;
        message.setPreparedBody(
            tr("This message is encrypted with %1 but could not be decrypted", "%1 is the name of an encryption method").arg(encryptionName));
    } else {
        message.setUnpreparedBody(messageBody);
        message.isFallback = isUnsupportedFallbackOnly(msg);
    }

    if (const auto mixInvitation = msg.mixInvitation()) {
        message.groupChatInvitation = {
            .inviterJid = mixInvitation->inviterJid(),
            .inviteeJid = mixInvitation->inviteeJid(),
            .groupChatJid = mixInvitation->channelJid(),
            .token = mixInvitation->token(),
        };
    }

    // Ignore messages without any displayable content.
    if (message.body().isEmpty() && !message.groupChatInvitation && message.files.isEmpty()) {
        return;
    }

    message.timestamp = timestamp;

    // If the message is a correction, correct a stored message.
    if (handleCorrection(message, accountJid, chatJid, msg.replaceId(), origin)) {
        return;
    }

    // Add a new group chat user if none is stored for the received message.
    // "groupChatSenderId" is checked because it can be empty if the server uses an unsupported
    // format for participants.
    if (receivedFromGroupChat && !groupChatSenderId.isEmpty() && !isOwn) {
        GroupChatUser sender;

        sender.accountJid = accountJid;
        sender.chatJid = chatJid;
        sender.id = groupChatSenderId;
        sender.jid = msg.mixUserJid();
        sender.name = msg.mixUserNick();

        GroupChatUserDb::instance()->handleMessageSender(sender);
    }

    auto storeMessage = [origin, message, stanzaId, reflectedEncrypted]() {
        // A message encrypted by this device has no content that could be stored.
        // There is no stored message for some of them (e.g., those attaching file sources).
        if (reflectedEncrypted) {
            MessageDb::instance()->updateMessage(message.accountJid, message.chatJid, message.originId, [stanzaId](Message &storedMessage) {
                updateReflectedMessage(storedMessage, stanzaId);
            });
            return;
        }

        // If the message is fetched via the initial MAM fetching, store the message directly
        // because it is ensured that the message is not already stored.
        // If the message is reflected, update it.
        // If the message is not reflected but new, store it.
        if (origin == MessageOrigin::MamInitial) {
            MessageDb::instance()->addMessage(message, origin);
        } else {
            MessageDb::instance()->addOrUpdateMessage(message, origin, [stanzaId](Message &storedMessage) {
                updateReflectedMessage(storedMessage, stanzaId);
            });
        }
    };

    // Add the chat partner to the roster if not already done and only for direct
    // messages.
    // Otherwise, the chat could only be opened via the message's notification and could not
    // be opened again later.
    if (!receivedFromGroupChat && !RosterModel::instance()->hasItem(m_accountSettings->jid(), chatJid)) {
        QObject *context = new QObject(this);
        connect(RosterModel::instance(), &RosterModel::itemAdded, context, [this, chatJid, context, storeMessage](const RosterItem &item) {
            if (item.accountJid == m_accountSettings->jid() && item.jid == chatJid) {
                context->deleteLater();
                storeMessage();
            }
        });

        m_rosterController->addContact(chatJid, {}, true);
    } else {
        storeMessage();
    }
}

void MessageController::updateLatestMessage(const QString &chatJid, const QString &stanzaId, const QDateTime &timestamp, bool receivedFromGroupChat)
{
    if (stanzaId.isEmpty()) {
        return;
    }

    // TODO: Check whether the own server supports archiving group chat messages and do not store stanza IDs for each group chat in that case
    if (receivedFromGroupChat) {
        RosterDb::instance()->updateItem(m_accountSettings->jid(), chatJid, [stanzaId, timestamp](RosterItem &item) {
            // Check "<=" instead of "<" to update the ID in the rare case that the timestamps are
            // equal (e.g., because the timestamps are not precise enough).
            if (item.latestGroupChatMessageStanzaTimestamp <= timestamp) {
                item.latestGroupChatMessageStanzaId = stanzaId;
                item.latestGroupChatMessageStanzaTimestamp = timestamp;
            }
        });
    } else {
        AccountDb::instance()->updateAccount(m_accountSettings->jid(), [stanzaId, timestamp](AccountSettings::Data &account) {
            // Check "<=" instead of "<" to update the ID in the rare case that the timestamps are
            // equal (e.g., because the timestamps are not precise enough).
            if (account.latestMessageStanzaTimestamp <= timestamp) {
                account.latestMessageStanzaId = stanzaId;
                account.latestMessageStanzaTimestamp = timestamp;
            }
        });
    }
}

bool MessageController::handleReadMarker(const QXmppMessage &message, const QString &senderJid, const QString &recipientJid, bool isOwnMessage)
{
    if (message.marker() == QXmppMessage::Displayed) {
        const auto markedId = message.markedId();
        if (isOwnMessage) {
            Q_EMIT contactMessageRead(senderJid, recipientJid);

            RosterDb::instance()->updateItem(m_accountSettings->jid(), recipientJid, [=](RosterItem &item) {
                item.lastReadContactMessageId = markedId;
                item.readMarkerPending = false;
            });
        } else {
            RosterDb::instance()->updateItem(m_accountSettings->jid(), senderJid, [markedId](RosterItem &item) {
                item.lastReadOwnMessageId = markedId;
            });
        }

        return true;
    }

    return false;
}

bool MessageController::handleReaction(const QXmppMessage &message, const QString &chatJid, const QString &senderId)
{
    if (const auto receivedReaction = message.reaction()) {
        MessageDb::instance()->updateMessage(m_accountSettings->jid(),
                                             chatJid,
                                             message.reaction()->messageId(),
                                             [senderId, receivedEmojis = receivedReaction->emojis(), receivedTimestamp = message.stamp()](Message &m) {
                                                 auto &reactionSenders = m.reactionSenders;
                                                 auto &reactionSender = reactionSenders[senderId];

                                                 // Process only newer reactions.
                                                 if (reactionSender.latestTimestamp.isNull() || reactionSender.latestTimestamp < receivedTimestamp) {
                                                     reactionSender.latestTimestamp = receivedTimestamp;
                                                     auto &reactions = reactionSender.reactions;

                                                     // Add new reactions.
                                                     for (const auto &receivedEmoji : std::as_const(receivedEmojis)) {
                                                         const auto reactionNew = std::ranges::none_of(reactions, [&](const MessageReaction &reaction) {
                                                             return reaction.emoji == receivedEmoji;
                                                         });

                                                         if (reactionNew) {
                                                             MessageReaction reaction;
                                                             reaction.emoji = receivedEmoji;

                                                             reactions.append(reaction);
                                                         }
                                                     }

                                                     // Remove existing reactions.
                                                     reactions.erase(std::ranges::remove_if(reactions,
                                                                                            [receivedEmojis](MessageReaction &reaction) {
                                                                                                return !receivedEmojis.contains(reaction.emoji);
                                                                                            })
                                                                         .begin(),
                                                                     reactions.end());

                                                     // Remove the reaction sender if it has no reactions anymore.
                                                     if (reactions.isEmpty()) {
                                                         reactionSenders.remove(senderId);
                                                     }
                                                 }
                                             });

        return true;
    }

    return false;
}

bool MessageController::handleFileSourcesAttachments(const QXmpp::Messages::Context &context,
                                                     const QString &chatJid,
                                                     bool isOwn,
                                                     const QString &groupChatSenderId)
{
    const auto &message = context.message();

    if (message.attachId().isEmpty()) {
        return false;
    }

    std::optional<QXmpp::E2ee::ContentEncryption> encryption;
    if (const auto &e2eeMetadata = context.e2eeMetadata(); e2eeMetadata && context.decryptionState() == DecryptionState::Decrypted) {
        encryption = e2eeMetadata->contentEncryption();
    }

    // Messages that could not be decrypted have no sources, since those in the clear next to the
    // encrypted content may have been added by a server.
    const auto attachments = QXmpp::FileSharing::receivedFiles(context).attachedSources;
    const auto senderId = !groupChatSenderId.isEmpty() ? groupChatSenderId : (isOwn ? m_accountSettings->jid() : chatJid);
    // The message is retracted together with the one containing the files (XEP-0424), in group
    // chats via the stanza ID assigned by the group chat.
    const bool groupChat = message.type() == QXmppMessage::GroupChat;
    QString sourcesMessageId = message.originId().isEmpty() ? message.id() : message.originId();
    if (groupChat) {
        const auto stanzaIds = message.stanzaIds();
        const auto stanzaId = std::ranges::find(stanzaIds, chatJid, &QXmppStanzaId::by);
        sourcesMessageId = stanzaId == stanzaIds.end() ? QString() : stanzaId->id;
    }
    for (const auto &attachment : attachments) {
        auto acceptSources = [attachment, isOwn, groupChatSenderId, encryption](const Message &message, const File &file) {
            const bool sameSender = message.isOwn == isOwn && message.groupChatSenderId == groupChatSenderId;
            return QXmpp::FileSharing::acceptedSources(attachment, encryption, {file.metadata().hashes(), sameSender, message.isEncrypted()});
        };

        MessageDb::instance()
            ->attachFileSources(m_accountSettings->jid(), chatJid, message.attachId(), groupChat, attachment.id(), senderId, acceptSources, sourcesMessageId);
    }
    return !message.fileSourcesAttachments().empty();
}

// A correction contains all files of the message, so files can be removed, added or replaced by it.
// Files kept by it keep their local state, e.g., a downloaded file or sources attached in the
// meantime. A correction without files, e.g., by a client correcting only the text, keeps them.
static void applyCorrectedFiles(Message &storedMessage, const Message &correction)
{
    if (correction.files.isEmpty()) {
        return;
    }

    if (!storedMessage.fileGroupId) {
        storedMessage.fileGroupId = correction.fileGroupId;
    }

    storedMessage.files = transform(correction.files, [&](File file) {
        const auto stored = std::ranges::find_if(storedMessage.files, [&](const File &storedFile) {
            return !file.externalId().isEmpty() && storedFile.externalId() == file.externalId();
        });

        if (stored == storedMessage.files.cend()) {
            file.fileGroupId = *storedMessage.fileGroupId;
            return file;
        }

        auto keptFile = *stored;

        QXmpp::FileSharing::AcceptedSources sources;
        sources.sources.setHttpSources(file.fileShare().httpSources());
        sources.sources.setEncryptedSources(file.fileShare().encryptedSources());
        keptFile.stored.addSources(sources, {}, {});

        return keptFile;
    });
}

bool MessageController::handleCorrection(const Message &message,
                                         const QString &accountJid,
                                         const QString &chatJid,
                                         const QString &replaceId,
                                         MessageOrigin origin)
{
    // The message must be a correction.
    if (replaceId.isEmpty()) {
        return false;
    }

    MessageDb::instance()->updateMessage(accountJid, chatJid, replaceId, [message, replaceId, origin](Message &storedMessage) {
        if (updateReflectedMessage(storedMessage, message.stanzaId)) {
            return;
        }

        if (storedMessage.isOwn != message.isOwn || storedMessage.groupChatSenderId != message.groupChatSenderId) {
            return;
        }

        // An encrypted message is only replaced by an encrypted correction, since a server could
        // inject an unencrypted one. The correction may come from another device of the sender.
        // A message encrypted with OMEMO 2 is only replaced by a correction encrypted with OMEMO 2,
        // since the marker of a correction is in the clear with OMEMO 0, so a server could make it
        // reference another message. Other corrections are kept as new messages.
        // A message that could not be decrypted is encrypted as well.
        const auto isDowngrade = storedMessage.encryption == QXmpp::Omemo2
            ? message.encryption != QXmpp::Omemo2
            : (storedMessage.isEncrypted() || storedMessage.undecryptable) && !message.isEncrypted();

        // Kaidan's own limits must not cause the message to be lost.
        if (isDowngrade || !MessageDb::instance()->_isMessageModifiable(storedMessage, message.isOwn, message.timestamp)) {
            MessageDb::instance()->_addMessage(message, origin);
            return;
        }

        storedMessage.id = message.id;
        storedMessage.originId = message.originId;
        // A group chat assigns the stanza ID that all participants see, so the one of the original
        // message is kept for referencing it, e.g., when attaching file sources (XEP-0367).
        // TODO: Store the IDs of the original message separately from the ones of the correction.
        if (!storedMessage.isGroupChatMessage() || storedMessage.stanzaId.isEmpty()) {
            storedMessage.stanzaId = message.stanzaId;
        }
        storedMessage.replaceId = replaceId;
        storedMessage.reply = message.reply;
        storedMessage.setPreparedBody(message.body());
        storedMessage.encryption = message.encryption;
        storedMessage.senderKey = message.senderKey;
        storedMessage.undecryptable = message.undecryptable;
        storedMessage.isSpoiler = message.isSpoiler;
        storedMessage.spoilerHint = message.spoilerHint;
        storedMessage.isFallback = message.isFallback;
        storedMessage.groupChatInvitation = message.groupChatInvitation;
        applyCorrectedFiles(storedMessage, message);
    });

    return true;
}

bool MessageController::handleRetraction(const QXmpp::Messages::Context &context,
                                         const QString &accountJid,
                                         const QString &chatJid,
                                         bool isOwnMessage,
                                         const QString &groupChatSenderId)
{
    const auto &msg = context.message();

    // Retracted messages are removed, so there is nothing to display for a tombstone.
    if (msg.retracted()) {
        return true;
    }

    const auto retraction = msg.retraction();

    if (!retraction) {
        return false;
    }

    // Moderated retractions (XEP-0425) are not supported yet.
    if (retraction->moderation()) {
        return true;
    }

    const auto timestamp = msg.stamp().isValid() ? msg.stamp().toUTC() : QDateTime::currentDateTimeUtc();
    // A retraction received next to a body encrypted with OMEMO 0 is in the clear.
    const auto isEncrypted = context.isFullyEncrypted();

    MessageDb::instance()->applyMessageRetraction(accountJid,
                                                  chatJid,
                                                  retraction->retractedId(),
                                                  [isOwnMessage, groupChatSenderId, timestamp, isEncrypted](const Message &message) {
                                                      // A message encrypted with OMEMO 2 is only removed by an encrypted
                                                      // retraction, since a server could inject one in the clear. The
                                                      // retraction may come from another device of the sender.
                                                      // Retractions of other messages are accepted in the clear, since OMEMO 0
                                                      // clients (e.g., Dino) send them unencrypted and OMEMO 0 does not
                                                      // protect them anyway: A server could add a retraction in the clear to
                                                      // a message encrypted with OMEMO 0.
                                                      if (message.encryption == QXmpp::Omemo2 && !isEncrypted) {
                                                          return false;
                                                      }

                                                      return message.groupChatSenderId == groupChatSenderId
                                                          && MessageDb::instance()->_isMessageModifiable(message, isOwnMessage, timestamp);
                                                  });

    return true;
}

bool MessageController::updateReflectedMessage(Message &message, const QString &stanzaId)
{
    if (message.isOwn && message.deliveryState == Enums::DeliveryState::Sent && (message.isGroupChatMessage() || message.accountJid == message.chatJid)) {
        message.deliveryState = Enums::DeliveryState::Delivered;
        message.errorText.clear();

        // The stanza ID of the original message is kept when a correction is reflected (see
        // handleCorrection()).
        if (!message.isGroupChatMessage() || message.stanzaId.isEmpty()) {
            message.stanzaId = stanzaId;
        }

        return true;
    }

    return false;
}

bool MessageController::isUnsupportedFallbackOnly(const QXmppMessage &message)
{
    using enum QXmpp::Namespace;

    static const QList<QString> supportedNamespaces = {
        QXmpp::namespaceUri(Reply0),
        QXmpp::namespaceUri(MessageRetract1),
        QXmpp::namespaceUri(StatelessFileSharing0),
    };

    auto fallbackNamespaces = supportedNamespaces;
    bool unsupportedFallbackFound = false;

    for (const auto &marker : message.fallbackMarkers()) {
        if (supportedNamespaces.contains(marker.forNamespace())) {
            continue;
        }

        // XEP-0428 section 2.2: Without child elements, the fallback covers the whole body.
        if (marker.references().isEmpty()) {
            return true;
        }

        if (std::ranges::contains(marker.references(), QXmppFallback::Body, &QXmppFallback::Reference::element)) {
            fallbackNamespaces.append(marker.forNamespace());
            unsupportedFallbackFound = true;
        }
    }

    return unsupportedFallbackFound && message.readFallbackRemovedText(QXmppFallback::Body, fallbackNamespaces).trimmed().isEmpty();
}

void MessageController::parseSharedFiles(const QList<QXmpp::FileSharing::StoredFile> &sharedFiles, Message &messageToEdit)
{
    if (!sharedFiles.empty()) {
        messageToEdit.fileGroupId = MessageDb::instance()->newFileGroupId();
        messageToEdit.files = transform(sharedFiles, [fgid = messageToEdit.fileGroupId](const QXmpp::FileSharing::StoredFile &stored) {
            auto fileId = MessageDb::instance()->newFileId();
            const auto &[fileShare, dataBlobs] = stored.file;

            File file;

            file.id = fileId;
            file.fileGroupId = fgid.value();
            file.stored = stored;
            if (!fileShare.metadata().mediaType()) {
                file.updateMetadata([](QXmppFileMetadata &metadata) {
                    metadata.setMediaType(MediaUtils::mimeDatabase().mimeTypeForName(QStringLiteral("application/octet-stream")));
                });
            }
            file.setThumbnail(fileShare.thumbnailData(dataBlobs).value_or(QByteArray()));

            return file;
        });
    }
}

void MessageController::sendPendingMessages()
{
    MessageDb::instance()->fetchPendingMessages(m_accountSettings->jid()).then(this, [this](QList<Message> &&messages) {
        for (Message message : messages) {
            if (!isUploadStopped(message)) {
                sendPendingMessage(std::move(message));
            }
        }
    });
    m_fileSharingController->attachPendingFiles();
}

void MessageController::sendPendingMessageReactions()
{
    MessageDb::instance()->fetchPendingReactions(m_accountSettings->jid()).then(this, [=, this](QMap<QString, QMap<QString, MessageReactionSender>> reactions) {
        for (auto reactionItr = reactions.cbegin(); reactionItr != reactions.cend(); ++reactionItr) {
            const auto &reactionSenders = reactionItr.value();

            for (auto reactionSenderItr = reactionSenders.cbegin(); reactionSenderItr != reactionSenders.cend(); ++reactionSenderItr) {
                const auto messageId = reactionSenderItr.key();
                QList<QString> emojis;

                for (const auto &reaction : reactionSenderItr->reactions) {
                    if (const auto deliveryState = reaction.deliveryState; deliveryState != MessageReactionDeliveryState::PendingRemovalAfterSent
                        && deliveryState != MessageReactionDeliveryState::PendingRemovalAfterDelivered
                        && deliveryState != MessageReactionDeliveryState::ErrorOnRemovalAfterSent
                        && deliveryState != MessageReactionDeliveryState::ErrorOnRemovalAfterDelivered) {
                        emojis.append(reaction.emoji);
                    }
                }

                const auto chatJid = reactionItr.key();
                const auto rosterItem = RosterModel::instance()->item(m_accountSettings->jid(), chatJid);

                sendMessageReaction(chatJid, messageId, rosterItem->isGroupChat(), emojis)
                    .then([this, chatJid, messageId, accountJid = m_accountSettings->jid()](QXmpp::SendResult &&result) {
                        if (const auto error = std::get_if<QXmppError>(&result)) {
                            Q_EMIT MainController::instance()->passiveNotificationRequested(
                                tr("Reaction could not be sent: %1", "%1 is an error message").arg(error->description));

                            MessageDb::instance()->updateMessage(m_accountSettings->jid(), chatJid, messageId, [accountJid](Message &message) {
                                auto &reactionSender = message.reactionSenders[accountJid];
                                reactionSender.latestTimestamp = QDateTime::currentDateTimeUtc();

                                for (auto &reaction : reactionSender.reactions) {
                                    switch (auto &deliveryState = reaction.deliveryState) {
                                    case MessageReactionDeliveryState::PendingAddition:
                                        deliveryState = MessageReactionDeliveryState::ErrorOnAddition;
                                        break;
                                    case MessageReactionDeliveryState::PendingRemovalAfterSent:
                                        deliveryState = MessageReactionDeliveryState::ErrorOnRemovalAfterSent;
                                        break;
                                    case MessageReactionDeliveryState::PendingRemovalAfterDelivered:
                                        deliveryState = MessageReactionDeliveryState::ErrorOnRemovalAfterDelivered;
                                        break;
                                    default:
                                        break;
                                    }
                                }
                            });
                        } else {
                            updateMessageReactionsAfterSending(chatJid, messageId, accountJid);
                        }
                    });
            }
        }
    });
}

void MessageController::sendPendingMessageRetractions()
{
    MessageDb::instance()->fetchPendingMessageRetractions(m_accountSettings->jid()).then(this, [this](QList<Message> &&messages) {
        for (const auto &message : messages) {
            sendMessageRetraction(message);
        }
    });
}

void MessageController::sendPendingReadMarkers()
{
    const auto rosterItems = RosterModel::instance()->items(m_accountSettings->jid());

    for (const auto &rosterItem : rosterItems) {
        if (const auto messageId = rosterItem.lastReadContactMessageId;
            rosterItem.readMarkerPending && !messageId.isEmpty() && rosterItem.readMarkerSendingEnabled) {
            sendReadMarker(rosterItem, messageId);
        }
    }
}

void MessageController::sendReadMarker(const RosterItem &rosterItem, const QString &messageId)
{
    const auto chatJid = rosterItem.jid;

    QXmppMessage message;

    if (rosterItem.isGroupChat()) {
        message.setType(QXmppMessage::GroupChat);
    }

    message.setTo(chatJid);
    message.setMarker(QXmppMessage::Displayed);
    message.setMarkerId(messageId);
    message.addHint(QXmppMessage::Store);

    send(std::move(message)).then([accountJid = rosterItem.accountJid, chatJid, messageId](QXmpp::SendResult &&result) {
        if (std::holds_alternative<QXmpp::SendSuccess>(result)) {
            RosterDb::instance()->updateItem(accountJid, chatJid, [messageId](RosterItem &item) {
                item.readMarkerPending = false;
            });
        }
    });
}

void MessageController::sendMessageRetraction(const Message &message)
{
    // The limits may have been exceeded in the meantime, e.g., while the retraction was pending.
    // The other chat participants would ignore the retraction in that case.
    MessageDb::instance()->isMessageModifiable(message, true, QDateTime::currentDateTimeUtc()).then(this, [this, message](bool modifiable) {
        if (modifiable) {
            sendMessageRetractionWithinLimits(message);
        } else {
            handleMessageRetractionError(message, tr("Too old to be removed for everyone"));
        }
    });
}

void MessageController::sendMessageRetractionWithinLimits(const Message &message)
{
    auto createRetraction = [this, &message](const QString &retractedId) {
        QXmppMessage retraction;

        if (message.isGroupChatMessage()) {
            retraction.setType(QXmppMessage::GroupChat);
        }

        retraction.setId(QXmppUtils::generateStanzaUuid());
        retraction.setTo(message.chatJid);
        retraction.setStamp(QDateTime::currentDateTimeUtc());
        retraction.setRetraction(QXmppMessageRetraction{retractedId});

        // Add a fallback body for clients without retraction support.
        retraction.setBody(tr("This person attempted to retract a message. But it is not supported by your app."));
        retraction.setFallbackMarkers({QXmppFallback{namespaceUri(Namespace::MessageRetract1), {QXmppFallback::Reference{QXmppFallback::Body, {}}}}});
        return retraction;
    };

    // The messages attaching sources to the files are retracted as well, since their fallback
    // bodies contain the URLs of the files.
    for (const auto &file : message.files) {
        for (const auto &sourcesMessageId : file.stored.sourcesMessageIds) {
            send(createRetraction(sourcesMessageId));
        }
    }

    // The message itself is updated or removed instead of any message with the same ID.
    send(createRetraction(message.referenceId())).then(this, [this, message](QXmpp::SendResult &&result) {
        if (const auto error = std::get_if<QXmppError>(&result)) {
            handleMessageRetractionError(message, error->description);
        } else {
            MessageDb::instance()->removeMessage(message);
        }
    });
}

void MessageController::handleMessageRetractionError(const Message &message, const QString &errorText)
{
    MessageDb::instance()->updateMessage(message, [errorText](Message &storedMessage) {
        if (storedMessage.retractionState != Message::RetractionState::None) {
            storedMessage.retractionState = Message::RetractionState::Error;
            storedMessage.errorText = errorText;
        }
    });

    Q_EMIT MainController::instance()->passiveNotificationRequested(tr("Message could not be removed: %1", "%1 is an error message").arg(errorText));
}

void MessageController::selectEncryption(QXmpp::Messages::EncryptionSelection &selection)
{
    const auto accountJid = m_accountSettings->jid();
    const QString jid = selection.to().bare();
    auto rosterItem = RosterModel::instance()->item(accountJid, jid);

    // Without a chat, e.g., for a delivery receipt to a stranger whose chat is not yet added, the
    // account rule is used.
    if (!rosterItem) {
        rosterItem.emplace();
        rosterItem->accountJid = accountJid;
        rosterItem->jid = jid;
    }

    selection.setEncryption(EncryptionController::encryption(rosterItem->effectiveEncryptionRule()));
}

QXmpp::HookResult MessageController::handleReceivedMessage(QXmpp::Messages::Context &context)
{
    // Messages from MAM are only returned to the retrieving functions.
    handleMessage(context, MessageOrigin::Stream);
    return QXmpp::HookResult::Continue;
}

#include "moc_MessageController.cpp"
