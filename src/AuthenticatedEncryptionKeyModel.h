// SPDX-FileCopyrightText: 2024 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Qt
#include <QtQml/qqmlregistration.h>

// Kaidan
#include "EncryptionKeyModel.h"

class AuthenticatedEncryptionKeyModel : public EncryptionKeyModel
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit AuthenticatedEncryptionKeyModel(QObject *parent = nullptr);
    ~AuthenticatedEncryptionKeyModel() override;

protected:
    void setUp() override;
    void updateKeys() override;
};
