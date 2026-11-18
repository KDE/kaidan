// SPDX-FileCopyrightText: 2023 Melvin Keskin <melvo@olomono.de>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Qt
#include <QObject>
#include <QProperty>
#include <QtQml/qqmlregistration.h>
// QXmpp
#include <QXmppOmemoManager.h>

class EncryptionController;

class EncryptionWatcher : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(EncryptionController *encryptionController MEMBER m_encryptionController WRITE setEncryptionController)
    Q_PROPERTY(QList<QString> jids READ jids WRITE setJids NOTIFY jidsChanged)

    Q_PROPERTY(bool isLoading READ isLoading NOTIFY isLoadingChanged)
    Q_PROPERTY(bool hasDevices READ hasDevices NOTIFY hasDevicesChanged)
    Q_PROPERTY(bool hasDistrustedDevices READ hasDistrustedDevices NOTIFY hasDistrustedDevicesChanged)
    Q_PROPERTY(bool hasUsableDevices READ hasUsableDevices NOTIFY hasUsableDevicesChanged)
    Q_PROPERTY(bool hasUsableOmemo2Devices READ hasUsableOmemo2Devices NOTIFY hasUsableOmemo2DevicesChanged)
    Q_PROPERTY(bool hasAuthenticatableDevices READ hasAuthenticatableDevices NOTIFY hasAuthenticatableDevicesChanged)
    Q_PROPERTY(bool hasAuthenticatableDistrustedDevices READ hasAuthenticatableDistrustedDevices NOTIFY hasAuthenticatableDistrustedDevicesChanged)

public:
    explicit EncryptionWatcher(QObject *parent = nullptr);

    void setEncryptionController(EncryptionController *encryptionController);

    const QList<QString> &jids() const;
    void setJids(const QList<QString> &newJids);
    Q_SIGNAL void jidsChanged();

    // whether the devices are being loaded, e.g., the first time for a JID
    bool isLoading() const;
    Q_SIGNAL void isLoadingChanged();

    // whether there are devices of any OMEMO version, also ones that messages are not encrypted for
    bool hasDevices() const;
    Q_SIGNAL void hasDevicesChanged();

    bool hasDistrustedDevices() const;
    Q_SIGNAL void hasDistrustedDevicesChanged();

    // whether there are devices of any OMEMO version that messages are encrypted for
    bool hasUsableDevices() const;
    Q_SIGNAL void hasUsableDevicesChanged();

    // whether there are devices supporting OMEMO 2 that messages are encrypted for
    bool hasUsableOmemo2Devices() const;
    Q_SIGNAL void hasUsableOmemo2DevicesChanged();

    bool hasAuthenticatableDevices() const;
    Q_SIGNAL void hasAuthenticatableDevicesChanged();

    bool hasAuthenticatableDistrustedDevices() const;
    Q_SIGNAL void hasAuthenticatableDistrustedDevicesChanged();

private:
    void setUp();
    void reset();

    // devices of all watches, a device using both OMEMO versions once
    QList<QXmpp::Omemo::Device> devices() const;

    EncryptionController *m_encryptionController = nullptr;
    QList<QString> m_jids;
    // keep the devices of m_jids up to date while this watcher exists
    QProperty<QList<QXmpp::Omemo::DeviceWatch>> m_deviceWatches;

    // bound to the properties of the watches
    Q_OBJECT_BINDABLE_PROPERTY(EncryptionWatcher, bool, m_isLoading, &EncryptionWatcher::isLoadingChanged)
    Q_OBJECT_BINDABLE_PROPERTY(EncryptionWatcher, bool, m_hasDevices, &EncryptionWatcher::hasDevicesChanged)
    Q_OBJECT_BINDABLE_PROPERTY(EncryptionWatcher, bool, m_hasDistrustedDevices, &EncryptionWatcher::hasDistrustedDevicesChanged)
    Q_OBJECT_BINDABLE_PROPERTY(EncryptionWatcher, bool, m_hasUsableDevices, &EncryptionWatcher::hasUsableDevicesChanged)
    Q_OBJECT_BINDABLE_PROPERTY(EncryptionWatcher, bool, m_hasUsableOmemo2Devices, &EncryptionWatcher::hasUsableOmemo2DevicesChanged)
    Q_OBJECT_BINDABLE_PROPERTY(EncryptionWatcher, bool, m_hasAuthenticatableDevices, &EncryptionWatcher::hasAuthenticatableDevicesChanged)
    Q_OBJECT_BINDABLE_PROPERTY(EncryptionWatcher, bool, m_hasAuthenticatableDistrustedDevices, &EncryptionWatcher::hasAuthenticatableDistrustedDevicesChanged)
};
