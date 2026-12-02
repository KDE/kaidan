// SPDX-FileCopyrightText: 2023 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "ChatHintModel.h"

// Qt
#include <QGuiApplication>
#include <QLocale>
// Kaidan
#include "Account.h"
#include "ChatController.h"
#include "EncryptionController.h"
#include "GroupChatController.h"
#include "KaidanCoreLog.h"
#include "MainController.h"
#include "NotificationController.h"
#include "RosterController.h"
#include "RosterModel.h"

ChatHintModel::ChatHintModel(Account *account, ChatController *chatController, QObject *parent)
    : QAbstractListModel(parent)
    , m_account(account)
    , m_accountSettings(account->settings())
    , m_connection(account->connection())
    , m_encryptionController(account->encryptionController())
    , m_groupChatController(account->groupChatController())
    , m_notificationController(account->notificationController())
    , m_rosterController(account->rosterController())
    , m_chatController(chatController)
{
    connect(m_accountSettings, &AccountSettings::enabledChanged, this, &ChatHintModel::handleAccountEnabledChanged);
    connect(m_connection, &Connection::stateChanged, this, &ChatHintModel::handleConnectionStateChanged);
    connect(m_connection, &Connection::errorChanged, this, &ChatHintModel::handleConnectionErrorChanged);

    connect(m_rosterController, &RosterController::presenceSubscriptionRequestReceived, this, &ChatHintModel::handlePresenceSubscriptionRequestReceived);
    connect(m_chatController, &ChatController::groupChatUserJidsChanged, this, &ChatHintModel::handleNoGroupChatUsers);
    connect(m_chatController, &ChatController::isEncryptionEnabledChanged, this, &ChatHintModel::handleEncryptionUsable);
    connect(m_chatController, &ChatController::isEncryptionUsableChanged, this, &ChatHintModel::handleEncryptionUsable);
    connect(m_encryptionController, &EncryptionController::undecryptableMessageSendersChanged, this, [this](const QString &chatJid) {
        if (chatJid == m_chatController->jid()) {
            handleUndecryptableMessageSenders();
        }
    });

    if (m_groupChatController) {
        connect(m_groupChatController, &GroupChatController::groupChatDeleted, this, &ChatHintModel::handleGroupChatDeleted);
    }

    connect(m_chatController, &ChatController::chatChanged, this, [this]() {
        handleAccountEnabledChanged();
        handleConnectionStateChanged();
        handleConnectionErrorChanged();
        handleUnrespondedPresenceSubscriptionRequests();
        handleEncryptionUsable();
        handleUndecryptableMessageSenders();
        handleNoGroupChatUsers();
        checkGroupChatDeleted();
    });
}

int ChatHintModel::rowCount(const QModelIndex &) const
{
    return m_chatHints.size();
}

QHash<int, QByteArray> ChatHintModel::roleNames() const
{
    return {
        {static_cast<int>(Role::Text), QByteArrayLiteral("text")},
        {static_cast<int>(Role::Buttons), QByteArrayLiteral("buttons")},
        {static_cast<int>(Role::Loading), QByteArrayLiteral("loading")},
        {static_cast<int>(Role::LoadingDescription), QByteArrayLiteral("loadingDescription")},
    };
}

QVariant ChatHintModel::data(const QModelIndex &index, int role) const
{
    if (!hasIndex(index.row(), index.column(), index.parent())) {
        qCWarning(KAIDAN_CORE_LOG) << "Could not get data from ChatHintModel:" << index << role;
        return {};
    }

    const auto &chatHint = m_chatHints.at(index.row());
    switch (static_cast<Role>(role)) {
    case Role::Text:
        return chatHint.text;
    case Role::Buttons:
        return QVariant::fromValue(chatHint.buttons);
    case Role::Loading:
        return chatHint.loading;
    case Role::LoadingDescription:
        return chatHint.loadingDescription;
    }

    qCWarning(KAIDAN_CORE_LOG, "Invalid role requested!");
    return {};
}

void ChatHintModel::handleButtonClicked(int i, ChatHintButton::Type type)
{
    switch (type) {
    case ChatHintButton::Dismiss:
        if (i == chatHintIndex(ChatHintButton::AllowPresenceSubscription)) {
            if (m_rosterController->refuseSubscriptionToPresence(m_chatController->jid())) {
                removeChatHint(i);
            } else {
                setLoading(i, false);
            }
        } else if (i == chatHintIndex(ChatHintButton::RepairEncryption)) {
            // The chat hint is removed once the senders are removed.
            m_encryptionController->removeUndecryptableMessageSenders(m_chatController->jid());
        } else {
            removeChatHint(i);
        }

        return;
    case ChatHintButton::EnableAccount:
        setLoading(i, true);
        m_account->enable();
        return;
    case ChatHintButton::ShowConnectionError:
        Q_EMIT MainController::instance()->openGlobalDrawerRequested();
        return;
    case ChatHintButton::AllowPresenceSubscription: {
        setLoading(i, true);

        if (m_rosterController->acceptSubscriptionToPresence(m_chatController->jid())) {
            removeChatHint(i);
        } else {
            setLoading(i, false);
        }

        return;
    }
    case ChatHintButton::InviteContacts:
        setLoading(i, true);
        Q_EMIT m_groupChatController->groupChatInviteeSelectionNeeded();
        removeChatHint(i);
        return;
    case ChatHintButton::Leave:
        setLoading(i, true);
        Q_EMIT m_groupChatController->leaveGroupChat(m_chatController->jid());
        removeChatHint(i);
        return;
    case ChatHintButton::DisableEncryption:
        // Removed once the encryption is disabled.
        setLoading(i, true);
        m_rosterController->setEncryptionRule(m_chatController->jid(), RosterItem::EncryptionRule::NoEncryption);
        return;
    case ChatHintButton::AllowOmemo0:
        // Removed once messages can be encrypted.
        setLoading(i, true);
        m_rosterController->setEncryptionRule(m_chatController->jid(), RosterItem::EncryptionRule::Omemo2AndOmemo0);
        return;
    case ChatHintButton::RepairEncryption:
        // Sessions can only be replaced while connected.
        if (m_connection->state() == Enums::ConnectionState::StateConnected) {
            // The chat hint is removed once the senders are removed.
            setLoading(i, true);
            m_encryptionController->repairEncryption(m_chatController->jid());
        } else {
            Q_EMIT MainController::instance()->passiveNotificationRequested(tr("The encryption can be repaired once you are connected"));
        }

        return;
    default:
        return;
    }
}

void ChatHintModel::handleAccountEnabledChanged()
{
    if (m_accountSettings->enabled()) {
        removeChatHint(ChatHintButton::EnableAccount);
    } else {
        addEnableAccountChatHint();
    }
}

void ChatHintModel::handleConnectionStateChanged()
{
    if (m_connection->state() == Enums::ConnectionState::StateConnecting) {
        if (const auto i = chatHintIndex(ChatHintButton::ShowConnectionError); i != -1) {
            setLoading(i, true);
        }
    } else {
        if (const auto i = chatHintIndex(ChatHintButton::ShowConnectionError); i != -1) {
            setLoading(i, false);
        }
    }
}

void ChatHintModel::handleConnectionErrorChanged()
{
    const auto chatHintShouldBeShown = m_connection->error() != ClientController::NoError;

    if (const auto i = chatHintIndex(ChatHintButton::ShowConnectionError); i == -1) {
        if (chatHintShouldBeShown) {
            addShowConnectionErrorChatHint();
        }
    } else if (!chatHintShouldBeShown) {
        removeChatHint(i);
    }
}

void ChatHintModel::handleUnrespondedPresenceSubscriptionRequests()
{
    const auto chatJid = m_chatController->jid();

    const auto unrespondedPresenceSubscriptionRequests = m_rosterController->unrespondedPresenceSubscriptionRequests();
    const auto i = chatHintIndex(ChatHintButton::AllowPresenceSubscription);

    if (unrespondedPresenceSubscriptionRequests.contains(chatJid)) {
        if (i == -1) {
            const auto request = unrespondedPresenceSubscriptionRequests.value(chatJid);
            addAllowPresenceSubscriptionChatHint(request);
        }
    } else if (i != -1) {
        removeChatHint(i);
        m_notificationController->closePresenceSubscriptionRequestNotification(chatJid);
    }
}

void ChatHintModel::handlePresenceSubscriptionRequestReceived(const QXmppPresence &request)
{
    if (request.from() == m_chatController->jid()) {
        addAllowPresenceSubscriptionChatHint(request);
    }
}

void ChatHintModel::handleEncryptionUsable()
{
    // The hint is only needed if messages would fail because they cannot be encrypted.
    const auto issue = m_chatController->isEncryptionEnabled() ? m_chatController->encryptionIssue() : ChatController::EncryptionIssue::None;
    const auto i = chatHintIndex(ChatHintButton::DisableEncryption);

    if (issue == ChatController::EncryptionIssue::None) {
        if (i != -1) {
            removeChatHint(i);
        }
    } else if (const auto chatHint = encryptionChatHint(issue); i == -1) {
        // Ensure that the chat hint for enabling the account is always on top.
        if (const auto j = chatHintIndex(ChatHintButton::EnableAccount); j == -1) {
            addChatHint(chatHint);
        } else {
            insertChatHint(j, chatHint);
        }
    } else if (m_chatHints.at(i).text != chatHint.text) {
        updateChatHint(i, [&chatHint](ChatHint &hint) {
            hint = chatHint;
        });
    }
}

void ChatHintModel::handleUndecryptableMessageSenders()
{
    const auto undecryptableMessageSenders = m_encryptionController->undecryptableMessageSenders(m_chatController->jid());
    const auto i = chatHintIndex(ChatHintButton::RepairEncryption);

    if (undecryptableMessageSenders.isEmpty()) {
        if (i != -1) {
            removeChatHint(i);
        }
    } else if (const auto chatHint = repairEncryptionChatHint(undecryptableMessageSenders); i == -1) {
        // Ensure that the chat hint for enabling the account is always on top.
        if (const auto j = chatHintIndex(ChatHintButton::EnableAccount); j == -1) {
            addChatHint(chatHint);
        } else {
            insertChatHint(j, chatHint);
        }
    } else {
        updateChatHint(i, [&chatHint](ChatHint &hint) {
            hint = chatHint;
        });
    }
}

void ChatHintModel::handleNoGroupChatUsers()
{
    const auto groupChatUserJids = m_chatController->groupChatUserJids();
    const auto groupChatHasOtherUsers = groupChatUserJids.size() > 1;
    const auto chatHintShouldBeShown = m_chatController->rosterItem().isGroupChat() && !groupChatHasOtherUsers;

    if (const auto i = chatHintIndex(ChatHintButton::InviteContacts); i == -1) {
        if (chatHintShouldBeShown) {
            addInviteContactsChatHint();
        }
    } else if (!chatHintShouldBeShown) {
        removeChatHint(i);
    }
}

void ChatHintModel::checkGroupChatDeleted()
{
    if (m_chatController->rosterItem().isDeletedGroupChat()) {
        addLeaveChatHint();
    } else {
        removeChatHint(ChatHintButton::Type::Leave);
    }
}

void ChatHintModel::handleGroupChatDeleted(const QString &groupChatJid)
{
    auto chatController = m_chatController;

    if (chatController->jid() == groupChatJid) {
        addLeaveChatHint();
    }
}

int ChatHintModel::addEnableAccountChatHint()
{
    return addChatHint({
        tr("Your account is disabled - Messages are exchanged once connected"),
        {ChatHintButton{ChatHintButton::Dismiss, tr("Dismiss")}, ChatHintButton{ChatHintButton::EnableAccount, tr("Enable")}},
        false,
        tr("Enabling…"),
    });
}

void ChatHintModel::addShowConnectionErrorChatHint()
{
    addChatHint({
        tr("Could not connect"),
        {ChatHintButton{ChatHintButton::Dismiss, tr("Dismiss")}, ChatHintButton{ChatHintButton::ShowConnectionError, tr("Show error")}},
        false,
        tr("Connecting…"),
    });
}

void ChatHintModel::addAllowPresenceSubscriptionChatHint(const QXmppPresence &request)
{
    const QString text = [this, &request]() {
        const auto jid = m_chatController->jid();
        const auto displayName = m_chatController->rosterItem().displayName();
        const auto appendedText = request.statusText().isEmpty() ? QString() : QStringLiteral(": %1").arg(request.statusText());
        const auto oldJid = request.oldJid();

        if (oldJid.isEmpty()) {
            return tr("%1 would like to receive your personal data such as availability, devices and other personal information%2",
                      "%1 is an account display name, %2 is appended text that begins with ': ' and is shown if the request has a status message, otherwise it "
                      "is empty")
                .arg(displayName, appendedText);
        }

        const auto oldDisplayName = RosterModel::instance()->item(m_accountSettings->jid(), oldJid)->displayName();
        return tr("Your contact %1 (%2) is %3 (%4) now and would like to receive your personal data such as availability, devices and other personal "
                  "information again%5",
                  "%1 and %3 are account display names, %2 and %4 are account JIDs, %5 is appended text that begins with ': ' and is shown if the "
                  "request has a status message, otherwise it is empty")
            .arg(oldDisplayName, oldJid, displayName, jid, appendedText);
    }();

    const ChatHint chatHint = {
        text,
        {ChatHintButton{ChatHintButton::Dismiss, tr("Refuse")}, ChatHintButton{ChatHintButton::AllowPresenceSubscription, tr("Allow")}},
        false,
        tr("Allowing…"),
    };

    // Ensure that the chat hint for enabling the account is always on top.
    if (const auto i = chatHintIndex(ChatHintButton::EnableAccount); i == -1) {
        addChatHint(chatHint);
    } else {
        insertChatHint(i, chatHint);
    }
}

ChatHintModel::ChatHint ChatHintModel::encryptionChatHint(ChatController::EncryptionIssue issue) const
{
    using Issue = ChatController::EncryptionIssue;

    const auto isGroupChat = m_chatController->rosterItem().isGroupChat();
    const auto name = m_chatController->rosterItem().displayName();
    const ChatHintButton dismissButton{ChatHintButton::Dismiss, tr("Dismiss")};
    const ChatHintButton disableButton{ChatHintButton::DisableEncryption, tr("Disable encryption")};

    // The message is not sent unencrypted without asking the user, since the server could hide the
    // devices.
    const auto disableText = tr("They are only sent if you disable the encryption for this chat");

    switch (issue) {
    case Issue::OnlyOmemo0:
        return {
            isGroupChat ? tr("Messages cannot be encrypted because the group members only use legacy OMEMO - They are sent if you allow it for this chat")
                        : tr("Messages cannot be encrypted because %1 only uses legacy OMEMO - They are sent if you allow it for this chat").arg(name),
            {dismissButton, ChatHintButton{ChatHintButton::AllowOmemo0, tr("Allow legacy OMEMO")}, disableButton},
            false,
            tr("Changing encryption…"),
        };
    case Issue::NoOtherOwnDevices:
        return {
            tr("Messages cannot be encrypted because you have no other devices supporting encryption - %1").arg(disableText),
            {dismissButton, disableButton},
            false,
            tr("Disabling encryption…"),
        };
    case Issue::NoDevices:
        return {
            isGroupChat ? tr("Messages cannot be encrypted because the group members have no devices supporting encryption - %1").arg(disableText)
                        : tr("Messages cannot be encrypted because %1 has no devices supporting encryption - %2").arg(name, disableText),
            {dismissButton, disableButton},
            false,
            tr("Disabling encryption…"),
        };
    case Issue::None:
    case Issue::NoTrustedDevices:
        break;
    }

    return {
        tr("Messages cannot be encrypted because there are no trusted devices - %1").arg(disableText),
        {dismissButton, disableButton},
        false,
        tr("Disabling encryption…"),
    };
}

ChatHintModel::ChatHint ChatHintModel::repairEncryptionChatHint(const QMap<QString, QString> &undecryptableMessageSenders) const
{
    QStringList names;
    bool ownMessagesUndecryptable = false;

    for (const auto &[jid, name] : undecryptableMessageSenders.asKeyValueRange()) {
        if (jid == m_accountSettings->jid()) {
            ownMessagesUndecryptable = true;
        } else if (!name.isEmpty()) {
            names.append(name);
        } else if (m_chatController->rosterItem().isGroupChat()) {
            names.append(jid);
        } else {
            names.append(m_chatController->rosterItem().displayName());
        }
    }

    QString text;

    if (names.isEmpty()) {
        text = tr("Messages from your other devices could not be decrypted");
    } else if (const auto nameList = QLocale().createSeparatedList(names); ownMessagesUndecryptable) {
        text = tr("Messages from %1 and your other devices could not be decrypted", "%1 is a list of names").arg(nameList);
    } else {
        text = tr("Messages from %1 could not be decrypted", "%1 is a list of names").arg(nameList);
    }

    return {
        text,
        {ChatHintButton{ChatHintButton::Dismiss, tr("Dismiss")}, ChatHintButton{ChatHintButton::RepairEncryption, tr("Repair encryption")}},
        false,
        tr("Repairing encryption…"),
    };
}

int ChatHintModel::addInviteContactsChatHint()
{
    const ChatHint chatHint = {
        tr("This group has no users"),
        {ChatHintButton{ChatHintButton::Dismiss, tr("Dismiss")}, ChatHintButton{ChatHintButton::InviteContacts, tr("Invite contacts")}},
        false,
        tr("Opening invitation area"),
    };

    auto i = chatHintIndex(ChatHintButton::EnableAccount);

    if (i == -1) {
        return addChatHint(chatHint);
    }

    // Ensure that the chat hint for enabling the account is always on top.
    insertChatHint(i, chatHint);

    return i;
}

void ChatHintModel::addLeaveChatHint()
{
    const ChatHint chatHint = {
        tr("This group is deleted"),
        {ChatHintButton{ChatHintButton::Dismiss, tr("Dismiss")}, ChatHintButton{ChatHintButton::Leave, tr("Leave")}},
        false,
        tr("Leaving group chat"),
    };

    // Ensure that the chat hint for enabling the account is always on top.
    if (const auto i = chatHintIndex(ChatHintButton::EnableAccount); i == -1) {
        addChatHint(chatHint);
    } else {
        insertChatHint(i, chatHint);
    }
}

void ChatHintModel::setLoading(int i, bool loading)
{
    updateChatHint(i, [loading](ChatHint &chatHint) {
        chatHint.loading = loading;
    });
}

int ChatHintModel::addChatHint(const ChatHint &chatHint)
{
    const int i = m_chatHints.size();
    insertChatHint(i, chatHint);
    return i;
}

void ChatHintModel::insertChatHint(int i, const ChatHint &chatHint)
{
    beginInsertRows(QModelIndex(), i, i);
    m_chatHints.insert(i, chatHint);
    endInsertRows();
}

void ChatHintModel::updateChatHint(ChatHintButton::Type buttonType, const std::function<void(ChatHint &)> &update)
{
    if (const auto i = chatHintIndex(buttonType); i != -1) {
        this->updateChatHint(i, update);
    }
}

void ChatHintModel::updateChatHint(int i, const std::function<void(ChatHint &)> &update)
{
    auto chatHint = m_chatHints.at(i);
    update(chatHint);

    // Skip further processing in case of no changes.
    if (m_chatHints.at(i) == chatHint) {
        return;
    }

    m_chatHints.replace(i, chatHint);
    const auto modelIndex = index(i);
    Q_EMIT dataChanged(modelIndex, modelIndex);
}

void ChatHintModel::removeChatHint(ChatHintButton::Type buttonType)
{
    if (const auto i = chatHintIndex(buttonType); i != -1) {
        removeChatHint(i);
    }
}

void ChatHintModel::removeChatHint(int i)
{
    beginRemoveRows(QModelIndex(), i, i);
    m_chatHints.remove(i);
    endRemoveRows();
}

int ChatHintModel::chatHintIndex(ChatHintButton::Type buttonType) const
{
    for (int i = 0; i < m_chatHints.size(); ++i) {
        if (hasButton(i, buttonType)) {
            return i;
        }
    }

    return -1;
}

bool ChatHintModel::hasButton(int i, ChatHintButton::Type buttonType) const
{
    const auto buttons = m_chatHints.at(i).buttons;

    return std::ranges::any_of(buttons, [buttonType](const ChatHintButton &button) {
        return button.type == buttonType;
    });
}

#include "moc_ChatHintModel.cpp"
