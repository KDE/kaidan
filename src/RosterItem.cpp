// SPDX-FileCopyrightText: 2019 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2022 Bhavy Airi <airiragahv@gmail.com>
// SPDX-FileCopyrightText: 2022 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "RosterItem.h"

// QXmpp
#include <QXmppUtils.h>
// Kaidan
#include "AccountController.h"

RosterItem::RosterItem(const QString &accountJid, const QXmppRosterIq::Item &item)
    : accountJid(accountJid)
    , jid(item.bareJid())
    , subscription(item.subscriptionType())
    , subscriptionStatus(item.subscriptionStatus())
    , subscriptionApproved(item.isApproved())
    , groupChatParticipantId(item.mixParticipantId())
{
    if (!item.isMixChannel()) {
        name = item.name();
    }

    const auto rosterGroups = item.groups();
    groups = {rosterGroups.cbegin(), rosterGroups.cend()};
}

QString RosterItem::displayName() const
{
    if (isProviderChat()) {
        return QObject::tr("Provider");
    }

    // Consider the roster item as a chat with oneself if its JID matches the own JID.
    if (jid == accountJid) {
        return QObject::tr("Notes");
    }

    if (name.isEmpty()) {
        if (!groupChatName.isEmpty()) {
            return groupChatName;
        }

        const auto username = QXmppUtils::jidToUser(jid);

        // Return the domain in case of a server as a roster item.
        if (username.isEmpty()) {
            return jid;
        }

        return username;
    }

    return name;
}

bool RosterItem::isSendingPresence() const
{
    return subscription == QXmppRosterIq::Item::To || subscription == QXmppRosterIq::Item::Both;
}

bool RosterItem::isReceivingPresence() const
{
    return subscription == QXmppRosterIq::Item::From || subscription == QXmppRosterIq::Item::Both;
}

bool RosterItem::isNotesChat() const
{
    return accountJid == jid;
}

bool RosterItem::isProviderChat() const
{
    return QXmppUtils::jidToUser(jid).isEmpty() && QXmppUtils::jidToDomain(jid) == QXmppUtils::jidToDomain(accountJid);
}

bool RosterItem::isGroupChat() const
{
    return origin == Origin::Bookmarks || !groupChatParticipantId.isEmpty();
}

bool RosterItem::isPublicGroupChat() const
{
    return groupChatFlags.testFlag(GroupChatFlag::Public);
}

bool RosterItem::isDeletedGroupChat() const
{
    return groupChatFlags.testFlag(GroupChatFlag::Deleted);
}

RosterItem::EffectiveNotificationRule RosterItem::effectiveNotificationRule() const
{
    switch (notificationRule) {
    case NotificationRule::Account: {
        const auto *accountSettings = AccountController::instance()->account(accountJid)->settings();

        if (isGroupChat()) {
            switch (accountSettings->groupChatNotificationRule()) {
            case AccountSettings::GroupChatNotificationRule::Never:
                return EffectiveNotificationRule::Never;
            case AccountSettings::GroupChatNotificationRule::Mentioned:
                return EffectiveNotificationRule::Mentioned;
            case AccountSettings::GroupChatNotificationRule::Always:
                return EffectiveNotificationRule::Always;
            }
        }

        switch (accountSettings->contactNotificationRule()) {
        case AccountSettings::ContactNotificationRule::Never:
            return EffectiveNotificationRule::Never;
        case AccountSettings::ContactNotificationRule::PresenceOnly:
            if (isReceivingPresence()) {
                return EffectiveNotificationRule::Always;
            }

            return EffectiveNotificationRule::Never;
        case AccountSettings::ContactNotificationRule::Always:
            return EffectiveNotificationRule::Always;
        }

        Q_UNREACHABLE();
    }
    case NotificationRule::Never:
        return EffectiveNotificationRule::Never;
    case NotificationRule::Mentioned:
        return EffectiveNotificationRule::Mentioned;
    case NotificationRule::Always:
        return EffectiveNotificationRule::Always;
    }

    Q_UNREACHABLE();
}

bool RosterItem::automaticDownloadsEnabled() const
{
    switch (automaticMediaDownloadsRule) {
    case RosterItem::AutomaticMediaDownloadsRule::Account:
        switch (AccountController::instance()->account(accountJid)->settings()->automaticMediaDownloadsRule()) {
        case AccountSettings::AutomaticMediaDownloadsRule::Never:
            return false;
        case AccountSettings::AutomaticMediaDownloadsRule::PresenceOnly:
            return isReceivingPresence() || isNotesChat();
        case AccountSettings::AutomaticMediaDownloadsRule::Always:
            return true;
        }
        Q_UNREACHABLE();
    case RosterItem::AutomaticMediaDownloadsRule::Never:
        return false;
    case RosterItem::AutomaticMediaDownloadsRule::Always:
        return true;
    }

    Q_UNREACHABLE();
}

RosterItem::EncryptionRule RosterItem::effectiveEncryptionRule() const
{
    if (encryptionRule != EncryptionRule::Account) {
        return encryptionRule;
    }

    // The item is empty until it is loaded, e.g., by a RosterItemWatcher.
    if (accountJid.isEmpty()) {
        return EncryptionRule::NoEncryption;
    }

    switch (AccountController::instance()->account(accountJid)->settings()->encryptionRule()) {
    case AccountSettings::EncryptionRule::NoEncryption:
        return EncryptionRule::NoEncryption;
    case AccountSettings::EncryptionRule::Omemo2:
        return EncryptionRule::Omemo2;
    case AccountSettings::EncryptionRule::Omemo2AndOmemo0:
        return EncryptionRule::Omemo2AndOmemo0;
    }

    Q_UNREACHABLE();
}

std::strong_ordering RosterItem::operator<=>(const RosterItem &other) const
{
    // If both items are un-/pinned and one of them has a draft message, the one with the draft message is above the other one.
    if (((pinningPosition != -1) == (other.pinningPosition != -1))
        && ((lastMessageDeliveryState == Enums::DeliveryState::Draft) != (other.lastMessageDeliveryState == Enums::DeliveryState::Draft))) {
        return lastMessageDeliveryState == Enums::DeliveryState::Draft ? std::strong_ordering::less : std::strong_ordering::greater;
    }

    // If either item is pinned (pinningPosition != -1), compare based on that.
    // An item with a higher pinningPosition is above an item with a lower one.
    if (pinningPosition != -1 || other.pinningPosition != -1) {
        return other.pinningPosition <=> pinningPosition;
    }

    // If neither item is pinned, compare based on the last message date/time.
    // An item with a more recent last message date/time is above an item with an older one.
    if (lastMessageDateTime != other.lastMessageDateTime) {
        return (lastMessageDateTime < other.lastMessageDateTime) ? std::strong_ordering::greater : std::strong_ordering::less;
    }

    if (displayName() != other.displayName()) {
        return (displayName() < other.displayName()) ? std::strong_ordering::less : std::strong_ordering::greater;
    }

    if (accountJid != other.accountJid) {
        return (accountJid < other.accountJid) ? std::strong_ordering::less : std::strong_ordering::greater;
    }

    return std::strong_ordering::equal;
}

#include "moc_RosterItem.cpp"
