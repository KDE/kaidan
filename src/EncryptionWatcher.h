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

    Q_PROPERTY(bool isLoading READ default BINDABLE isLoading)
    Q_PROPERTY(bool hasDevices READ default BINDABLE hasDevices)
    Q_PROPERTY(bool hasDistrustedDevices READ default BINDABLE hasDistrustedDevices)
    Q_PROPERTY(bool hasUsableDevices READ default BINDABLE hasUsableDevices)
    Q_PROPERTY(bool hasUsableOmemo2Devices READ default BINDABLE hasUsableOmemo2Devices)
    Q_PROPERTY(bool hasAuthenticatableDevices READ default BINDABLE hasAuthenticatableDevices)
    Q_PROPERTY(bool hasAuthenticatableDistrustedDevices READ default BINDABLE hasAuthenticatableDistrustedDevices)

public:
    explicit EncryptionWatcher(QObject *parent = nullptr);

    void setEncryptionController(EncryptionController *encryptionController);

    const QList<QString> &jids() const;
    void setJids(const QList<QString> &newJids);
    Q_SIGNAL void jidsChanged();

    // whether the devices are being loaded, e.g., the first time for a JID
    [[nodiscard]] QBindable<bool> isLoading() const;

    // whether there are devices of any OMEMO version, also ones that messages are not encrypted for
    [[nodiscard]] QBindable<bool> hasDevices() const;

    [[nodiscard]] QBindable<bool> hasDistrustedDevices() const;

    // whether there are devices of any OMEMO version that messages are encrypted for
    [[nodiscard]] QBindable<bool> hasUsableDevices() const;

    // whether there are devices supporting OMEMO 2 that messages are encrypted for
    [[nodiscard]] QBindable<bool> hasUsableOmemo2Devices() const;

    [[nodiscard]] QBindable<bool> hasAuthenticatableDevices() const;

    [[nodiscard]] QBindable<bool> hasAuthenticatableDistrustedDevices() const;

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
    QProperty<bool> m_isLoading;
    QProperty<bool> m_hasDevices;
    QProperty<bool> m_hasDistrustedDevices;
    QProperty<bool> m_hasUsableDevices;
    QProperty<bool> m_hasUsableOmemo2Devices;
    QProperty<bool> m_hasAuthenticatableDevices;
    QProperty<bool> m_hasAuthenticatableDistrustedDevices;
};
