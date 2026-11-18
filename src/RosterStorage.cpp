// SPDX-FileCopyrightText: 2026 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "RosterStorage.h"

// Kaidan
#include "Account.h"
#include "RosterDb.h"
#include "RosterItem.h"

RosterStorage::RosterStorage(AccountSettings *accountSettings)
    : m_accountSettings(accountSettings)
{
}

QXmppTask<QXmppRosterStorage::RosterCache> RosterStorage::load()
{
    return RosterDb::instance()->fetchRosterCache(m_accountSettings->jid());
}

QXmppTask<void> RosterStorage::replaceAll(const QString &version, const std::vector<QXmppRosterIq::Item> &items)
{
    const auto accountJid = m_accountSettings->jid();

    QList<RosterItem> rosterItems;
    rosterItems.reserve(items.size());

    for (const auto &item : items) {
        rosterItems.append(RosterItem{accountJid, item});
    }

    return RosterDb::instance()->replaceItems(accountJid, version, rosterItems);
}

QXmppTask<void> RosterStorage::upsertItem(const QString &version, const QXmppRosterIq::Item &item)
{
    const auto accountJid = m_accountSettings->jid();

    return RosterDb::instance()->updateOrAddItem(accountJid, version, RosterItem{accountJid, item});
}

QXmppTask<void> RosterStorage::removeItem(const QString &version, const QString &bareJid)
{
    return RosterDb::instance()->removeItem(m_accountSettings->jid(), version, bareJid);
}

QXmppTask<void> RosterStorage::clear()
{
    // The removal of all roster items of an account from the database is triggered after removing an account.
    // Thus, the removal is not triggered here.
    QXmppPromise<void> promise;
    promise.finish();
    return promise.task();
}
