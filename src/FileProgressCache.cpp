// SPDX-FileCopyrightText: 2022 Linus Jahn <lnj@kaidan.im>
// SPDX-FileCopyrightText: 2022 Jonah Brüchert <jbb@kaidan.im>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#include "FileProgressCache.h"

FileProgressWatcher::FileProgressWatcher(QObject *parent)
    : QObject(parent)
{
}

QString FileProgressWatcher::fileId() const
{
    return QString::number(m_key.value_or(0));
}

void FileProgressWatcher::setFileId(const QString &fileId)
{
    const auto id = fileId.toLongLong();
    if (!m_key || *m_key != id) {
        setKey(qint64(id));
        Q_EMIT fileIdChanged();
        notify(FileProgressCache::instance().progress(id));
    }
}

void FileProgressWatcher::notify(const std::optional<FileProgress> &value)
{
    // The progress is bound to the one of the transfer while it is running.
    if (value) {
        m_progress.setBinding([transferred = value->bytesTransferred, total = value->bytesTotal]() {
            return total.value() > 0 ? float(transferred.value()) / float(total.value()) : 0.0F;
        });
    } else {
        m_progress = 0.0F;
    }
}

FileProgressCache &FileProgressCache::instance()
{
    static FileProgressCache cache;
    return cache;
}

std::optional<FileProgress> FileProgressCache::progress(qint64 fileId) const
{
    if (const auto itr = m_files.find(fileId); itr != m_files.end()) {
        return itr->second;
    }
    return {};
}

void FileProgressCache::add(qint64 fileId, const FileProgress &progress)
{
    m_files.insert_or_assign(fileId, progress);
    FileProgressNotifier::instance().notifyWatchers(fileId, progress);
}

void FileProgressCache::remove(qint64 fileId)
{
    if (m_files.erase(fileId)) {
        FileProgressNotifier::instance().notifyWatchers(fileId, {});
    }
}

#include "moc_FileProgressCache.cpp"
