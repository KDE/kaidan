// SPDX-FileCopyrightText: 2024 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "GroupChatUserKeyAuthenticationFilterModel.h"

// Kaidan
#include "AccountController.h"
#include "Algorithms.h"
#include "EncryptionController.h"
#include "GroupChatUserModel.h"

GroupChatUserKeyAuthenticationFilterModel::GroupChatUserKeyAuthenticationFilterModel(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    connect(this, &GroupChatUserKeyAuthenticationFilterModel::sourceModelChanged, this, &GroupChatUserKeyAuthenticationFilterModel::setUp);
}

bool GroupChatUserKeyAuthenticationFilterModel::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    const auto model = static_cast<GroupChatUserModel *>(sourceModel());
    QModelIndex index = model->index(sourceRow, 0, sourceParent);

    const auto jid = model->data(index, GroupChatUserModel::Role::Jid).toString();

    if (!m_jids.contains(jid)) {
        return false;
    }

    return model->data(index, GroupChatUserModel::Role::Name).toString().toLower().contains(filterRegularExpression())
        || jid.toLower().contains(filterRegularExpression());
}

void GroupChatUserKeyAuthenticationFilterModel::setUp()
{
    const auto model = static_cast<GroupChatUserModel *>(sourceModel());

    connect(model, &GroupChatUserModel::accountJidChanged, this, [this, model]() {
        const auto accountJid = model->accountJid();

        if (accountJid.isEmpty()) {
            return;
        }

        m_encryptionController = AccountController::instance()->account(accountJid)->encryptionController();

        connect(model, &GroupChatUserModel::userJidsChanged, this, &GroupChatUserKeyAuthenticationFilterModel::watchDevices, Qt::UniqueConnection);
        watchDevices();
    });
}

void GroupChatUserKeyAuthenticationFilterModel::watchDevices()
{
    const auto *model = static_cast<const GroupChatUserModel *>(sourceModel());

    m_deviceWatchNotifiers.clear();
    m_deviceWatches = m_encryptionController->watchDevices(model->userJids());

    for (const auto &watch : std::as_const(m_deviceWatches)) {
        m_deviceWatchNotifiers.push_back(watch.devices().addNotifier([this] {
            updateJids();
        }));
    }

    updateJids();
}

void GroupChatUserKeyAuthenticationFilterModel::updateJids()
{
    // The keys of both OMEMO versions can be authenticated via QR codes.
    const auto jids = transformFilter<QList<QString>>(std::as_const(m_deviceWatches), [](const QXmpp::Omemo::DeviceWatch &watch) -> std::optional<QString> {
        if (std::ranges::any_of(watch.devices().value(), &QXmpp::Omemo::Device::isAuthenticatable)) {
            return watch.jid();
        }

        return {};
    });

    if (m_jids != jids) {
        m_jids = jids;
        invalidateFilter();
    }
}

#include "moc_GroupChatUserKeyAuthenticationFilterModel.cpp"
