// SPDX-FileCopyrightText: 2023 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// std
#include <optional>
// Qt
#include <QAbstractListModel>
#include <QProperty>
// Kaidan
#include "EncryptionController.h"

class EncryptionKeyModel : public QAbstractListModel
{
    Q_OBJECT

    Q_PROPERTY(EncryptionController *encryptionController MEMBER m_encryptionController WRITE setEncryptionController)
    Q_PROPERTY(QString accountJid READ accountJid WRITE setAccountJid NOTIFY accountJidChanged)

public:
    enum class Role {
        Label = Qt::DisplayRole,
        KeyId,
    };

    struct Key {
        QString deviceLabel;
        QString id;
    };

    explicit EncryptionKeyModel(QObject *parent = nullptr);
    ~EncryptionKeyModel() override;

    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;
    [[nodiscard]] int rowCount(const QModelIndex &parent = {}) const override;
    [[nodiscard]] QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    EncryptionController *encryptionController() const;
    void setEncryptionController(EncryptionController *newEncryptionController);

    const QString &accountJid() const;
    void setAccountJid(const QString &newAccountJid);
    Q_SIGNAL void accountJidChanged();

protected:
    virtual void setUp() = 0;

    /**
     * Keeps the devices of jid up to date and calls updateKeys() when they or the trust levels
     * of their keys change.
     */
    void watchDevices(const QString &jid);

    /**
     * Returns the devices of the watched JID, a device using both OMEMO versions once.
     */
    QList<QXmpp::Omemo::Device> devices() const;

    /**
     * Sets m_keys, e.g., from devices().
     */
    virtual void updateKeys() = 0;

    /**
     * Returns the key of device with its key ID as shown to users.
     */
    Key key(const QXmpp::Omemo::Device &device) const;

    void setKeys(const QList<Key> &keys);

private:
    EncryptionController *m_encryptionController = nullptr;
    QString m_accountJid;
    QList<Key> m_keys;
    std::optional<QXmpp::Omemo::DeviceWatch> m_deviceWatch;
    QPropertyNotifier m_devicesNotifier;
};
