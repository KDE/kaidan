// SPDX-FileCopyrightText: 2017 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2019 Jonah Brüchert <jbb@kaidan.im>
// SPDX-FileCopyrightText: 2019 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2019 Yury Gubich <blue@macaw.me>
// SPDX-FileCopyrightText: 2022 Bhavy Airi <airiragahv@gmail.com>
// SPDX-FileCopyrightText: 2022 Tibor Csötönyi <dev@taibsu.de>
// SPDX-FileCopyrightText: 2023 Filipe Azevedo <pasnox@gmail.com>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ChatController.h"

// QXmpp
#include <QXmppUtils.h>
// Kaidan
#include "Account.h"
#include "ChatHintModel.h"
#include "ChatStateCache.h"
#include "ChatStateController.h"
#include "EncryptionWatcher.h"
#include "GroupChatController.h"
#include "GroupChatUserDb.h"
#include "MessageController.h"
#include "MessageModel.h"
#include "NotificationController.h"
#include "RosterController.h"
#include "RosterModel.h"

ChatController::ChatController(QObject *parent)
    : QObject(parent)
    , m_accountEncryptionWatcher(new EncryptionWatcher(this))
    , m_chatEncryptionWatcher(new EncryptionWatcher(this))
{
    connect(&m_rosterItemWatcher, &RosterItemWatcher::itemChanged, this, &ChatController::rosterItemChanged);
    connect(&m_rosterItemWatcher, &RosterItemWatcher::itemChanged, this, &ChatController::isEncryptionEnabledChanged);

    connect(&m_rosterItemWatcher, &RosterItemWatcher::itemChanged, this, &ChatController::encryptionRuleChanged);

    connect(this, &ChatController::isEncryptionEnabledChanged, this, &ChatController::isEncryptionUsableChanged);
    connect(m_chatEncryptionWatcher, &EncryptionWatcher::jidsChanged, this, &ChatController::isEncryptionUsableChanged);

    for (auto *watcher : {m_accountEncryptionWatcher, m_chatEncryptionWatcher}) {
        connect(watcher, &EncryptionWatcher::isLoadingChanged, this, &ChatController::isEncryptionUsableChanged);
        connect(watcher, &EncryptionWatcher::hasDevicesChanged, this, &ChatController::isEncryptionUsableChanged);
        connect(watcher, &EncryptionWatcher::hasUsableDevicesChanged, this, &ChatController::isEncryptionUsableChanged);
        connect(watcher, &EncryptionWatcher::hasUsableOmemo2DevicesChanged, this, &ChatController::isEncryptionUsableChanged);
    }
    connect(this, &ChatController::groupChatUserJidsChanged, this, &ChatController::isEncryptionUsableChanged);

    connect(GroupChatUserDb::instance(), &GroupChatUserDb::userJidsChanged, this, &ChatController::handleGroupChatUserJidsChanged);
}

ChatController::~ChatController()
{
    m_notificationController->setChatController(nullptr);
    m_chatStateController->resetPreviousChat();
}

void ChatController::initialize(Account *newAccount, const QString &newJid)
{
    Q_ASSERT(newAccount);
    Q_ASSERT(!newJid.isEmpty());
    Q_ASSERT(m_account != newAccount || m_jid != newJid);

    Q_EMIT aboutToChangeChat();

    if (m_account) {
        resetPreviousChat();
    }

    if (m_account != newAccount) {
        m_account = newAccount;
        Q_EMIT accountChanged();

        m_rosterItemWatcher.setAccountJid(newAccount->settings()->jid());

        m_messageController = newAccount->messageController();

        if (m_notificationController) {
            m_notificationController->setChatController(nullptr);
        }

        m_notificationController = newAccount->notificationController();
        m_notificationController->setChatController(this);
    }

    if (m_jid != newJid) {
        m_jid = newJid;
        Q_EMIT jidChanged();

        m_rosterItemWatcher.setJid(newJid);
    }

    initializeEncryption();
    initializeGroupChat();

    m_chatHintModel = new ChatHintModel(newAccount, this, this);
    Q_EMIT chatHintModelChanged();

    m_messageModel =
        new MessageModel(newAccount->settings(), newAccount->connection(), this, m_encryptionController, m_messageController, m_notificationController, this);
    Q_EMIT messageModelChanged();

    initializeChatStateHandling();

    Q_EMIT chatChanged();
}

Account *ChatController::account() const
{
    return m_account;
}

const QString &ChatController::jid()
{
    return m_jid;
}

const RosterItem &ChatController::rosterItem() const
{
    return m_rosterItemWatcher.item();
}

ChatStateController *ChatController::chatStateController() const
{
    return m_chatStateController;
}

EncryptionWatcher *ChatController::accountEncryptionWatcher() const
{
    return m_accountEncryptionWatcher;
}

EncryptionWatcher *ChatController::chatEncryptionWatcher() const
{
    return m_chatEncryptionWatcher;
}

ChatHintModel *ChatController::chatHintModel() const
{
    return m_chatHintModel;
}

MessageModel *ChatController::messageModel() const
{
    return m_messageModel;
}

Encryption::Enum ChatController::activeEncryption() const
{
    if (!isEncryptionEnabled()) {
        return Encryption::NoEncryption;
    }

    // With both versions, a message is encrypted with OMEMO 2 if any device of the chat uses it,
    // otherwise with OMEMO 0. The version actually used is stored after sending.
    if (rosterItem().effectiveEncryptionRule() == RosterItem::EncryptionRule::Omemo2AndOmemo0 && !m_chatEncryptionWatcher->jids().isEmpty()
        && !m_chatEncryptionWatcher->isLoading() && !m_chatEncryptionWatcher->hasUsableOmemo2Devices()) {
        return Encryption::Omemo0;
    }

    return Encryption::Omemo2;
}

bool ChatController::isEncryptionEnabled() const
{
    return m_account && rosterItem().effectiveEncryptionRule() != RosterItem::EncryptionRule::NoEncryption;
}

bool ChatController::isEncryptionUsable() const
{
    // Without an account, nothing can be encrypted.
    return m_account && encryptionIssue() == EncryptionIssue::None;
}

ChatController::EncryptionIssue ChatController::encryptionIssue() const
{
    if (!m_account) {
        return EncryptionIssue::None;
    }

    const auto isGroupChat = rosterItem().isGroupChat();

    // The users of a group chat are not loaded yet.
    if (isGroupChat && m_groupChatUserJids.isEmpty()) {
        return EncryptionIssue::None;
    }

    // Messages to oneself or to group chats without other users are only encrypted for the other
    // own devices.
    const auto isNotesOrEmptyGroupChat = isGroupChat ? m_chatEncryptionWatcher->jids().isEmpty() : m_account->settings()->jid() == m_jid;
    const auto *watcher = isNotesOrEmptyGroupChat ? m_accountEncryptionWatcher : m_chatEncryptionWatcher;

    if (watcher->isLoading()) {
        return EncryptionIssue::None;
    }

    // Devices supporting only OMEMO 0 are only encrypted for if the rule includes it.
    const auto isOmemo2Only = rosterItem().effectiveEncryptionRule() == RosterItem::EncryptionRule::Omemo2;

    if (isOmemo2Only ? watcher->hasUsableOmemo2Devices() : watcher->hasUsableDevices()) {
        return EncryptionIssue::None;
    }

    if (isOmemo2Only && watcher->hasUsableDevices()) {
        return EncryptionIssue::OnlyOmemo0;
    }

    if (!watcher->hasDevices()) {
        return isNotesOrEmptyGroupChat ? EncryptionIssue::NoOtherOwnDevices : EncryptionIssue::NoDevices;
    }

    return EncryptionIssue::NoTrustedDevices;
}

RosterItem::EncryptionRule ChatController::encryptionRule() const
{
    return rosterItem().encryptionRule;
}

void ChatController::setEncryptionRule(RosterItem::EncryptionRule newEncryptionRule)
{
    m_account->rosterController()->setEncryptionRule(m_jid, newEncryptionRule);
}

const QList<QString> &ChatController::groupChatUserJids() const
{
    return m_groupChatUserJids;
}

QString ChatController::chatStateText() const
{
    if (!m_account) {
        return {};
    }

    switch (m_account->chatStateCache()->chatState(m_jid)) {
    case QXmppMessage::State::Composing:
        return tr("%1 is typing…", "%1 is a username").arg(rosterItem().displayName());
    case QXmppMessage::State::Paused:
        return tr("%1 paused typing", "%1 is a username").arg(rosterItem().displayName());
    case QXmppMessage::State::Active:
    case QXmppMessage::State::Inactive:
    case QXmppMessage::State::Gone:
    case QXmppMessage::State::None:
        break;
    };

    return {};
}

const QString &ChatController::messageBodyToForward() const
{
    return m_messageBodyToForward;
}

void ChatController::setMessageBodyToForward(const QString &newMessageBodyToForward)
{
    if (m_messageBodyToForward != newMessageBodyToForward) {
        m_messageBodyToForward = newMessageBodyToForward;
        Q_EMIT messageBodyToForwardChanged();
    }
}

void ChatController::initializeEncryption()
{
    m_encryptionController = m_account->encryptionController();

    // The account rule applies to chats using it.
    addConnection(connect(m_account->settings(), &AccountSettings::encryptionRuleChanged, this, &ChatController::isEncryptionEnabledChanged));

    m_accountEncryptionWatcher->setEncryptionController(m_encryptionController);
    m_accountEncryptionWatcher->setJids({m_account->settings()->jid()});

    m_chatEncryptionWatcher->setEncryptionController(m_encryptionController);

    // The JIDs for group chats are set by initializeGroupChat().
    if (rosterItem().isGroupChat()) {
        // Reset the JIDs for group chats here to reset the encryption until the group chat users
        // are loaded/fetched by initializeGroupChat().
        m_chatEncryptionWatcher->setJids({});
    } else {
        m_chatEncryptionWatcher->setJids({m_jid});
    }
}

void ChatController::initializeGroupChat()
{
    if (rosterItem().isGroupChat()) {
        m_groupChatController = m_account->groupChatController();

        const auto accountJid = m_account->settings()->jid();
        const auto chatJid = m_jid;

        GroupChatUserDb::instance()->userJids(accountJid, chatJid).then(this, [this, accountJid, chatJid](QList<QString> &&userJids) {
            // Ensure that the chat is still the open one after fetching the user JIDs.
            if (m_account->settings()->jid() == accountJid && m_jid == chatJid) {
                setGroupChatUserJids(userJids);

                // Handle the case when the database does not contain users for the current group chat.
                // That happens, for example, after joining a channel or when the database was manually
                // deleted.
                //
                // The encryption for group chats is initialized once all group chat user JIDs are
                // fetched.
                if (m_groupChatUserJids.contains(accountJid)) {
                    updateGroupChatEncryption();
                } else {
                    m_groupChatController->requestGroupChatUsers(chatJid);
                }
            }
        });
    } else {
        m_groupChatController = nullptr;
        setGroupChatUserJids({});
    }
}

void ChatController::handleGroupChatUserJidsChanged(const QString &accountJid, const QString &groupChatJid)
{
    if (accountJid == m_account->settings()->jid() && groupChatJid == m_jid) {
        GroupChatUserDb::instance()->userJids(accountJid, groupChatJid).then(this, [this, accountJid, groupChatJid](QList<QString> &&userJids) {
            // Ensure that the chat is still the open one after fetching the user JIDs.
            if (m_account->settings()->jid() == accountJid && m_jid == groupChatJid) {
                setGroupChatUserJids(userJids);
                updateGroupChatEncryption();
            }
        });
    }
}

void ChatController::updateGroupChatEncryption()
{
    auto jids = m_groupChatUserJids;
    jids.removeOne(m_account->settings()->jid());
    m_chatEncryptionWatcher->setJids(jids);
}

void ChatController::setGroupChatUserJids(const QList<QString> &newGroupChatUserJids)
{
    if (m_groupChatUserJids != newGroupChatUserJids) {
        m_groupChatUserJids = newGroupChatUserJids;
        Q_EMIT groupChatUserJidsChanged();
    }
}

void ChatController::initializeChatStateHandling()
{
    m_chatStateController = new ChatStateController(m_account->connection(), m_account->presenceCache(), this, m_messageController, this);
    Q_EMIT chatStateControllerChanged();

    addConnection(connect(m_account->chatStateCache(), &ChatStateCache::chatStateChanged, this, &ChatController::handleChatStateChanged));
    addConnection(connect(m_account->chatStateCache(), &ChatStateCache::chatStatesChanged, this, &ChatController::chatStateTextChanged));
    Q_EMIT chatStateTextChanged();
}

void ChatController::handleChatStateChanged(const QString &changedJid)
{
    if (changedJid == m_jid) {
        Q_EMIT chatStateTextChanged();
    }
}

void ChatController::addConnection(const QMetaObject::Connection &connection)
{
    m_connections.append(connection);
}

void ChatController::removeConnections()
{
    std::ranges::for_each(m_connections, [](const QMetaObject::Connection &connection) {
        QObject::disconnect(connection);
    });
    m_connections.clear();
}

void ChatController::resetPreviousChat()
{
    removeConnections();

    m_chatHintModel->deleteLater();

    m_messageModel->removeAllMessages();
    m_messageModel->deleteLater();

    m_chatStateController->resetPreviousChat();
    m_chatStateController->deleteLater();
}

#include "moc_ChatController.cpp"
