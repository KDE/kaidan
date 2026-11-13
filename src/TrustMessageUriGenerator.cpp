// SPDX-FileCopyrightText: 2024 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "TrustMessageUriGenerator.h"

// Kaidan
#include "EncryptionController.h"

TrustMessageUriGenerator::TrustMessageUriGenerator(QObject *parent)
    : QObject(parent)
{
}

void TrustMessageUriGenerator::setEncryptionController(EncryptionController *newEncryptionController)
{
    if (m_encryptionController != newEncryptionController) {
        m_encryptionController = newEncryptionController;
        setUp();
    }
}

void TrustMessageUriGenerator::setJid(const QString &newJid)
{
    if (m_jid != newJid) {
        m_jid = newJid;
        setUp();
    }
}

QString TrustMessageUriGenerator::uri() const
{
    return m_deviceWatch ? m_deviceWatch->authenticationUri().value() : QString();
}

void TrustMessageUriGenerator::setUp()
{
    m_uriNotifier = {};
    m_deviceWatch.reset();

    if (m_encryptionController && !m_jid.isEmpty()) {
        m_deviceWatch = m_encryptionController->watchDevices({m_jid}).constFirst();
        m_uriNotifier = m_deviceWatch->authenticationUri().addNotifier([this] {
            Q_EMIT uriChanged();
        });
    }

    Q_EMIT uriChanged();
}

#include "moc_TrustMessageUriGenerator.cpp"
