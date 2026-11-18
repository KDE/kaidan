// SPDX-FileCopyrightText: 2022 Melvin Keskin <melvo@olomono.de>
// SPDX-FileCopyrightText: 2022 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2023 Jonah Brüchert <jbb@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "OmemoController.h"

// Kaidan
#include "Algorithms.h"

OmemoController::OmemoController(EncryptionController *encryptionController, QXmpp::OmemoManager *manager, QObject *parent)
    : QObject(parent)
    , m_encryptionController(encryptionController)
    , m_manager(manager)
    , m_ownKeyNotifier(m_manager->ownKey().addNotifier([encryptionController] {
        Q_EMIT encryptionController->ownDeviceChanged();
    }))
{
    connect(m_manager, &QXmpp::OmemoManager::errorOccurred, this, [](const QXmppError &error) {
        qWarning() << "OMEMO error:" << error.description;
    });
}

QList<QXmpp::Omemo::DeviceWatch> OmemoController::watchDevices(const QList<QString> &jids)
{
    return transform(jids, [this](const QString &jid) {
        return m_manager->watchDevices(QXmpp::Jid::fromString(jid).value_or(QXmpp::Jid()));
    });
}

EncryptionController::OwnDevice OmemoController::ownDevice()
{
    return {m_manager->effectiveDeviceLabel(), QString::fromUtf8(m_manager->ownKey().value().toHex())};
}

QXmppTask<bool> OmemoController::hasUsableDevices(const QList<QString> &jids, bool omemo0Used)
{
    using QXmpp::Omemo::Device;
    using QXmpp::Omemo::DeviceWatch;
    using QXmpp::Omemo::Version;

    const auto watches = watchDevices(jids);

    // The devices of new watches are known after loading them.
    for (const auto &watch : watches) {
        if (watch.state().value() != DeviceWatch::State::Loading) {
            continue;
        }

        struct Loading {
            QXmppPromise<void> promise;
            bool isFinished = false;
        };
        auto loading = std::make_shared<Loading>();
        auto loaded = loading->promise.task();
        const auto notifier = watch.state().addNotifier([this, loading, state = watch.state()] {
            if (state.value() != DeviceWatch::State::Loading && !std::exchange(loading->isFinished, true)) {
                // finished later, so that the notifier is not destroyed while being called
                QMetaObject::invokeMethod(
                    this,
                    [loading] {
                        loading->promise.finish();
                    },
                    Qt::QueuedConnection);
            }
        });
        co_await loaded.withContext(this);
    }

    co_return std::ranges::any_of(watches, [omemo0Used](const DeviceWatch &watch) {
        return std::ranges::any_of(watch.devices().value(), [omemo0Used](const Device &device) {
            return (omemo0Used || device.version == Version::Omemo2) && TRUST_LEVEL_USABLE.testFlag(device.trustLevel);
        });
    });
}

void OmemoController::removeContactDevices(const QString &jid)
{
    m_manager->removeContactDevices(QXmpp::Jid::fromString(jid).value_or(QXmpp::Jid()));
}

QFuture<void> OmemoController::reset()
{
    return m_manager->resetOwnDevice().toFuture(this);
}

QFuture<void> OmemoController::resetLocally()
{
    return m_manager->resetOwnDeviceLocally().toFuture(this);
}

#include "moc_OmemoController.cpp"
