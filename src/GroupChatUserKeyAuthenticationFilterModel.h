// SPDX-FileCopyrightText: 2024 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// std
#include <vector>
// Qt
#include <QProperty>
#include <QSortFilterProxyModel>
#include <QtQml/qqmlregistration.h>
// QXmpp
#include <QXmppOmemoManager.h>

class EncryptionController;

class GroupChatUserKeyAuthenticationFilterModel : public QSortFilterProxyModel
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit GroupChatUserKeyAuthenticationFilterModel(QObject *parent = nullptr);

    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    void setUp();
    void watchDevices();
    void updateJids();

    // JIDs of the users with keys that can be authenticated
    QList<QString> m_jids;
    EncryptionController *m_encryptionController = nullptr;
    QList<QXmpp::Omemo::DeviceWatch> m_deviceWatches;
    std::vector<QPropertyNotifier> m_deviceWatchNotifiers;
};
