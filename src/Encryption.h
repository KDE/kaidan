// SPDX-FileCopyrightText: 2022 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2023 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Qt
#include <QObject>
#include <QtQml/qqmlregistration.h>
// QXmpp
#include <QXmppGlobal.h>

class Encryption
{
    Q_GADGET

public:
    enum Enum {
        NoEncryption = QXmpp::NoEncryption, ///< No encryption
        Omemo2 = QXmpp::Omemo2 ///< XEP-0384 OMEMO Encryption since version 0.8
    };
    Q_ENUM(Enum)

    /**
     * Returns the encryption with the namespace used by QXmpp's end-to-end encryption providers.
     */
    static Enum fromNamespace(QStringView encryption)
    {
        if (encryption == QXmpp::E2ee::Omemo2) {
            return Omemo2;
        }
        return NoEncryption;
    }
};

namespace EncryptionQmlEnums
{
Q_NAMESPACE
QML_FOREIGN_NAMESPACE(Encryption)
QML_NAMED_ELEMENT(Encryption)
}
