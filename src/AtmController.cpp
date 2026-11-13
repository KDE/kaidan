// SPDX-FileCopyrightText: 2022 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2023 Linus Jahn <lnj@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "AtmController.h"

// QXmpp
#include <QXmppOmemoManager.h>
#include <QXmppUri.h>
// Kaidan
#include "Globals.h"
#include "InputValidator.h"

AtmController::AtmController(QXmpp::OmemoManager *omemoManager, QObject *parent)
    : QObject(parent)
    , m_omemoManager(omemoManager)
{
}

AtmController::~AtmController() = default;

AtmController::TrustDecisionWithUriResult AtmController::makeTrustDecisionsWithUri(const QString &uriString, const QString &expectedJid)
{
    const auto uriParsingResult = QXmppUri::fromString(uriString);
    if (!std::holds_alternative<QXmppUri>(uriParsingResult)) {
        return TrustDecisionWithUriResult::InvalidUri;
    }

    const auto &uri = std::get<QXmppUri>(uriParsingResult);
    const auto jid = uri.jid();

    if (!QXmpp::OmemoManager::isAuthenticationUri(uri) || !InputValidator::isValid(jid, InputValidator::Pattern::Jid)) {
        return TrustDecisionWithUriResult::InvalidUri;
    }

    if (!expectedJid.isEmpty() && jid != expectedJid) {
        return TrustDecisionWithUriResult::JidUnexpected;
    }

    m_omemoManager->authenticate(uri);
    return TrustDecisionWithUriResult::MakingTrustDecisions;
}

void AtmController::authenticateKey(const QString &jid, const QString &fingerprint)
{
    m_omemoManager->authenticate(QXmpp::Jid::fromString(jid).value_or(QXmpp::Jid()), {QByteArray::fromHex(fingerprint.toLatin1())});
}

#include "moc_AtmController.cpp"
