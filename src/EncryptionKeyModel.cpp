// SPDX-FileCopyrightText: 2023 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EncryptionKeyModel.h"

EncryptionKeyModel::EncryptionKeyModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

EncryptionKeyModel::~EncryptionKeyModel()
{
}

QHash<int, QByteArray> EncryptionKeyModel::roleNames() const
{
    static const QHash<int, QByteArray> roles = {
        {static_cast<int>(Role::Label), QByteArrayLiteral("label")},
        {static_cast<int>(Role::KeyId), QByteArrayLiteral("keyId")},
    };

    return roles;
}

int EncryptionKeyModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) {
        return 0;
    }

    return m_keys.size();
}

QVariant EncryptionKeyModel::data(const QModelIndex &index, int role) const
{
    if (!hasIndex(index.row(), index.column(), index.parent())) {
        return {};
    }

    const auto &key = m_keys.at(index.row());

    switch (static_cast<Role>(role)) {
    case Role::Label:
        return key.deviceLabel;
    case Role::KeyId:
        return key.id;
    }

    return {};
}

EncryptionController *EncryptionKeyModel::encryptionController() const
{
    return m_encryptionController;
}

void EncryptionKeyModel::setEncryptionController(EncryptionController *newEncryptionController)
{
    if (m_encryptionController != newEncryptionController) {
        m_encryptionController = newEncryptionController;

        if (!m_accountJid.isEmpty()) {
            setUp();
        }
    }
}

const QString &EncryptionKeyModel::accountJid() const
{
    return m_accountJid;
}

void EncryptionKeyModel::setAccountJid(const QString &newAccountJid)
{
    if (m_accountJid != newAccountJid) {
        m_accountJid = newAccountJid;
        Q_EMIT accountJidChanged();

        if (m_encryptionController) {
            setUp();
        }
    }
}

void EncryptionKeyModel::watchDevices(const QString &jid)
{
    m_devicesNotifier = {};
    m_deviceWatch = m_encryptionController->watchDevices({jid}).constFirst();
    m_devicesNotifier = m_deviceWatch->devices().addNotifier([this] {
        updateKeys();
    });
    updateKeys();
}

QList<QXmpp::Omemo::Device> EncryptionKeyModel::devices() const
{
    return m_deviceWatch ? m_deviceWatch->devices().value() : QList<QXmpp::Omemo::Device>();
}

EncryptionKeyModel::Key EncryptionKeyModel::key(const QXmpp::Omemo::Device &device) const
{
    // Only devices using OMEMO 2 have labels.
    const auto label = device.label.isEmpty() && device.version == QXmpp::Omemo::Version::Omemo0 ? tr("Device with legacy OMEMO") : device.label;
    return {label, QString::fromLatin1(device.fingerprint().toHex())};
}

void EncryptionKeyModel::setKeys(const QList<Key> &keys)
{
    beginResetModel();
    m_keys = keys;
    endResetModel();
}

#include "moc_EncryptionKeyModel.cpp"
