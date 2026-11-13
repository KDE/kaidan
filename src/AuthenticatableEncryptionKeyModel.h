// SPDX-FileCopyrightText: 2024 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Qt
#include <QtQml/qqmlregistration.h>

// Kaidan
#include "EncryptionKeyModel.h"

class AuthenticatableEncryptionKeyModel : public EncryptionKeyModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString chatJid READ chatJid WRITE setChatJid NOTIFY chatJidChanged)

public:
    explicit AuthenticatableEncryptionKeyModel(QObject *parent = nullptr);
    ~AuthenticatableEncryptionKeyModel() override;

    const QString &chatJid() const;
    void setChatJid(const QString &newChatJid);
    Q_SIGNAL void chatJidChanged();

protected:
    void setUp() override;
    void updateKeys() override;

private:
    QString m_chatJid;
};
