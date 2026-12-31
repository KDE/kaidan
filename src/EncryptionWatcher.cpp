// SPDX-FileCopyrightText: 2023 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "EncryptionWatcher.h"

// Kaidan
#include "EncryptionController.h"

EncryptionWatcher::EncryptionWatcher(QObject *parent)
    : QObject(parent)
{
    using QXmpp::Omemo::Device;
    using QXmpp::Omemo::DeviceWatch;
    using QXmpp::Omemo::Version;

    // QXmpp decides which devices are used for encryption.
    const auto isUsable = [this](Version version) {
        return std::ranges::any_of(m_deviceWatches.value(), [version](const DeviceWatch &watch) {
            return watch.usableVersions().value().contains(version);
        });
    };

    m_isLoading.setBinding([this] {
        return std::ranges::any_of(m_deviceWatches.value(), [](const DeviceWatch &watch) {
            return watch.state().value() == DeviceWatch::State::Loading;
        });
    });
    m_hasDevices.setBinding([this] {
        return std::ranges::any_of(m_deviceWatches.value(), [](const DeviceWatch &watch) {
            return !watch.supportedVersions().value().isEmpty();
        });
    });
    m_hasUsableDevices.setBinding([isUsable] {
        return isUsable(Version::Omemo2) || isUsable(Version::Omemo0);
    });
    m_hasUsableOmemo2Devices.setBinding([isUsable] {
        return isUsable(Version::Omemo2);
    });
    m_hasDistrustedDevices.setBinding([this] {
        return std::ranges::any_of(devices(), &Device::isDistrusted);
    });
    // Devices using only OMEMO 0 are included: Their keys cannot be authenticated via trust
    // messages, which exist only for OMEMO 2, but via QR codes (e.g., of Conversations) and by
    // entering their key IDs.
    m_hasAuthenticatableDevices.setBinding([this] {
        return std::ranges::any_of(devices(), &Device::isAuthenticatable);
    });
    m_hasAuthenticatableDistrustedDevices.setBinding([this] {
        return std::ranges::all_of(devices(), [](const Device &device) {
            return !device.isAuthenticatable() || device.isDistrusted();
        });
    });
}

void EncryptionWatcher::setEncryptionController(EncryptionController *encryptionController)
{
    if (m_encryptionController != encryptionController) {
        m_encryptionController = encryptionController;

        if (!m_encryptionController) {
            reset();
        } else if (!m_jids.isEmpty()) {
            setUp();
        }
    }
}

const QList<QString> &EncryptionWatcher::jids() const
{
    return m_jids;
}

void EncryptionWatcher::setJids(const QList<QString> &newJids)
{
    if (m_jids != newJids) {
        m_jids = newJids;
        Q_EMIT jidsChanged();

        if (m_jids.isEmpty()) {
            reset();
        } else if (m_encryptionController) {
            setUp();
        }
    }
}

QBindable<bool> EncryptionWatcher::isLoading() const
{
    return &m_isLoading;
}

QBindable<bool> EncryptionWatcher::hasDevices() const
{
    return &m_hasDevices;
}

QBindable<bool> EncryptionWatcher::hasDistrustedDevices() const
{
    return &m_hasDistrustedDevices;
}

QBindable<bool> EncryptionWatcher::hasUsableDevices() const
{
    return &m_hasUsableDevices;
}

QBindable<bool> EncryptionWatcher::hasUsableOmemo2Devices() const
{
    return &m_hasUsableOmemo2Devices;
}

QBindable<bool> EncryptionWatcher::hasAuthenticatableDevices() const
{
    return &m_hasAuthenticatableDevices;
}

QBindable<bool> EncryptionWatcher::hasAuthenticatableDistrustedDevices() const
{
    return &m_hasAuthenticatableDistrustedDevices;
}

void EncryptionWatcher::setUp()
{
    m_deviceWatches = m_encryptionController->watchDevices(m_jids);
}

void EncryptionWatcher::reset()
{
    m_deviceWatches = QList<QXmpp::Omemo::DeviceWatch>();
}

QList<QXmpp::Omemo::Device> EncryptionWatcher::devices() const
{
    QList<QXmpp::Omemo::Device> devices;
    for (const auto &watch : m_deviceWatches.value()) {
        devices.append(watch.devices().value());
    }
    return devices;
}

#include "moc_EncryptionWatcher.cpp"
