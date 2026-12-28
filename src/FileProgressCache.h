// SPDX-FileCopyrightText: 2022 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2022 Jonah Brüchert <jbb@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Qt
#include <QObject>
#include <QProperty>
#include <QtQml/qqmlregistration.h>
// Kaidan
#include "AbstractNotifier.h"

// Progress of a running file transfer. The bindables are provided by the transfer's handle, which
// must be kept alive until the progress is removed from the cache.
struct FileProgress {
    QBindable<quint64> bytesTransferred;
    QBindable<quint64> bytesTotal;
};

using FileProgressNotifier = AbstractNotifier<qint64, std::optional<FileProgress>>;

class FileProgressWatcher : public QObject, public AbstractWatcher<qint64, std::optional<FileProgress>>
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString fileId READ fileId WRITE setFileId NOTIFY fileIdChanged)
    Q_PROPERTY(float progress READ default BINDABLE progress)

public:
    explicit FileProgressWatcher(QObject *parent = nullptr);

    // This is a QString because QML can't handle qint64 (converted to double)
    [[nodiscard]] QString fileId() const;
    void setFileId(const QString &fileId);
    Q_SIGNAL void fileIdChanged();

    [[nodiscard]] QBindable<float> progress()
    {
        return &m_progress;
    }

private:
    void notify(const std::optional<FileProgress> &value) override;

    QProperty<float> m_progress;
};

// Provides the progress of running file transfers to QML. The transfers are controlled by the
// FileSharingController.
class FileProgressCache
{
public:
    static FileProgressCache &instance();

    std::optional<FileProgress> progress(qint64 fileId) const;
    void add(qint64 fileId, const FileProgress &progress);
    void remove(qint64 fileId);

private:
    FileProgressCache() = default;

    std::unordered_map<qint64, FileProgress> m_files;
};
