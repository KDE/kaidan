// SPDX-FileCopyrightText: 2023 Filipe Azevedo <pasnox@gmail.com>
//
// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

// Qt
#include <QSet>
#include <QSortFilterProxyModel>
#include <QtQml/qqmlregistration.h>

struct File;

class FileProxyModel : public QSortFilterProxyModel
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(FileProxyModel::Mode mode READ mode WRITE setMode NOTIFY modeChanged)
    Q_PROPERTY(int checkedCount READ checkedCount NOTIFY checkedCountChanged)
    Q_PROPERTY(int rowCount READ rowCount NOTIFY rowCountChanged)
    Q_PROPERTY(bool locallyAvailableOnly READ locallyAvailableOnly WRITE setLocallyAvailableOnly NOTIFY locallyAvailableOnlyChanged)
    Q_PROPERTY(bool attachmentAudioOnly READ attachmentAudioOnly WRITE setAttachmentAudioOnly NOTIFY attachmentAudioOnlyChanged)

public:
    enum class Mode {
        All,
        Images,
        Videos,
        Other,
        Media, ///< images and videos not shared as attachments
    };
    Q_ENUM(Mode)

    explicit FileProxyModel(QObject *parent = nullptr);

    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex &index, const QVariant &value, int role = Qt::EditRole) override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE QModelIndex fileIndex(const QString &fileId) const;

    Mode mode() const;
    void setMode(Mode newMode);
    Q_SIGNAL void modeChanged();

    bool locallyAvailableOnly() const;
    void setLocallyAvailableOnly(bool newLocallyAvailableOnly);
    Q_SIGNAL void locallyAvailableOnlyChanged();

    bool attachmentAudioOnly() const;
    void setAttachmentAudioOnly(bool newAttachmentAudioOnly);
    Q_SIGNAL void attachmentAudioOnlyChanged();

    int checkedCount() const;
    Q_SIGNAL void checkedCountChanged();

    Q_SLOT void checkAll();
    Q_SLOT void clearChecked();

    Q_SLOT void deleteChecked();
    Q_SIGNAL void filesDeleted(const QStringList &files, const QStringList &errors);

    Q_SIGNAL void rowCountChanged();

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    bool isAudio(const File &file) const;
    bool filterAcceptsImage(const File &file) const;
    bool filterAcceptsVideo(const File &file) const;
    bool filterAcceptsOther(const File &file) const;
    void _filesDeleted(const QStringList &files, const QStringList &errors);

private:
    Mode m_mode = Mode::All;
    bool m_locallyAvailableOnly = true;
    bool m_attachmentAudioOnly = true;
    QSet<qint64> m_checkedIds;
};
