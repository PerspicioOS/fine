#include "filemodel.h"

#include <QDesktopServices>
#include <algorithm>
#include <QDir>
#include <QLocale>
#include <QMimeDatabase>
#include <QStandardPaths>
#include <QUrl>
#include "fileoperations.h"

FileModel::FileModel(QObject *parent)
    : QAbstractListModel(parent)
{
    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(250);
    connect(&m_refreshTimer, &QTimer::timeout, this, &FileModel::load);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged,
            &m_refreshTimer, qOverload<>(&QTimer::start));

    navigate(QStandardPaths::writableLocation(QStandardPaths::HomeLocation), true);
}

int FileModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_entries.size();
}

QVariant FileModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_entries.size())
        return {};

    const Entry &e = m_entries.at(index.row());
    switch (role) {
    case NameRole:     return e.name;
    case PathRole:     return e.path;
    case IsDirRole:    return e.isDir;
    case SizeTextRole: return e.sizeText;
    case ModifiedRole: return e.modified;
    case IconRole:     return e.icon;
    }
    return {};
}

QHash<int, QByteArray> FileModel::roleNames() const
{
    return {
        {NameRole, "name"},
        {PathRole, "filePath"},
        {IsDirRole, "isDir"},
        {SizeTextRole, "sizeText"},
        {ModifiedRole, "modified"},
        {IconRole, "iconName"},
    };
}

QString FileModel::folderName() const
{
    if (m_path == QDir::rootPath())
        return tr("Computador");
    if (m_path == FileOperations::trashFilesDir())
        return tr("Lixeira");
    if (m_path == QStandardPaths::writableLocation(QStandardPaths::HomeLocation))
        return tr("Início");
    return QFileInfo(m_path).fileName();
}

bool FileModel::canGoUp() const
{
    return !m_path.isEmpty() && m_path != QDir::rootPath();
}

void FileModel::setPath(const QString &path)
{
    navigate(path, true);
}

void FileModel::setFilter(const QString &filter)
{
    if (m_filter == filter)
        return;
    m_filter = filter;
    emit filterChanged();
    load();
}

void FileModel::setShowHidden(bool show)
{
    if (m_showHidden == show)
        return;
    m_showHidden = show;
    emit showHiddenChanged();
    load();
}

void FileModel::navigate(const QString &path, bool addToHistory)
{
    const QString clean = QDir::cleanPath(path);
    if (clean.isEmpty() || !QDir(clean).exists() || clean == m_path)
        return;

    if (!m_path.isEmpty())
        m_watcher.removePath(m_path);
    if (!m_extraWatched.isEmpty()) {
        m_watcher.removePaths(m_extraWatched);
        m_extraWatched.clear();
    }
    m_path = clean;
    m_watcher.addPath(m_path);

    if (addToHistory) {
        m_history = m_history.mid(0, m_historyPos + 1);
        m_history.append(m_path);
        m_historyPos = m_history.size() - 1;
    }

    m_filter.clear();
    emit filterChanged();
    load();
    emit pathChanged();
    emit historyChanged();
}

void FileModel::load()
{
    if (!QDir(m_path).exists()) {
        // A pasta desapareceu (ex.: pendrive removido): volta para o Início.
        navigate(QStandardPaths::writableLocation(QStandardPaths::HomeLocation), true);
        return;
    }
    QDir dir(m_path);
    QDir::Filters filters = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System;
    if (m_showHidden)
        filters |= QDir::Hidden;

    QFileInfoList list = dir.entryInfoList(
        filters, QDir::DirsFirst | QDir::IgnoreCase | QDir::Name);

    // A Lixeira também mostra o que foi apagado de pendrives e discos externos
    if (m_path == FileOperations::trashFilesDir()) {
        bool merged = false;
        for (const QString &extra : FileOperations::trashFilesDirs()) {
            if (extra == m_path)
                continue;
            list += QDir(extra).entryInfoList(filters);
            if (!m_extraWatched.contains(extra) && m_watcher.addPath(extra))
                m_extraWatched << extra;
            merged = true;
        }
        if (merged) {
            std::sort(list.begin(), list.end(), [](const QFileInfo &a, const QFileInfo &b) {
                if (a.isDir() != b.isDir())
                    return a.isDir();
                return a.fileName().compare(b.fileName(), Qt::CaseInsensitive) < 0;
            });
        }
    }

    static QMimeDatabase mimeDb;
    const QLocale locale;

    QList<Entry> entries;
    entries.reserve(list.size());
    for (const QFileInfo &fi : list) {
        if (!m_filter.isEmpty() && !fi.fileName().contains(m_filter, Qt::CaseInsensitive))
            continue;

        Entry e;
        e.name = fi.fileName();
        e.path = fi.absoluteFilePath();
        e.isDir = fi.isDir();
        e.sizeText = e.isDir ? QString() : locale.formattedDataSize(fi.size());
        e.modified = locale.toString(fi.lastModified(), QLocale::ShortFormat);
        e.icon = e.isDir
                     ? QStringLiteral("folder")
                     : mimeDb.mimeTypeForFile(fi, QMimeDatabase::MatchExtension).iconName();
        entries.append(e);
    }

    beginResetModel();
    m_entries = std::move(entries);
    endResetModel();
    emit countChanged();
}

void FileModel::open(int row)
{
    if (row < 0 || row >= m_entries.size())
        return;
    const Entry &e = m_entries.at(row);
    if (e.isDir)
        navigate(e.path, true);
    else
        QDesktopServices::openUrl(QUrl::fromLocalFile(e.path));
}

void FileModel::goBack()
{
    if (!canGoBack())
        return;
    --m_historyPos;
    navigate(m_history.at(m_historyPos), false);
}

void FileModel::goForward()
{
    if (!canGoForward())
        return;
    ++m_historyPos;
    navigate(m_history.at(m_historyPos), false);
}

void FileModel::goUp()
{
    if (canGoUp())
        navigate(QFileInfo(m_path).absolutePath(), true);
}

void FileModel::refresh()
{
    load();
}

QStringList FileModel::pathsAt(const QVariantList &rows) const
{
    QStringList out;
    for (const QVariant &v : rows) {
        const int row = v.toInt();
        if (row >= 0 && row < m_entries.size())
            out << m_entries.at(row).path;
    }
    return out;
}

QString FileModel::nameAt(int row) const
{
    return (row >= 0 && row < m_entries.size()) ? m_entries.at(row).name : QString();
}

bool FileModel::isDirAt(int row) const
{
    return row >= 0 && row < m_entries.size() && m_entries.at(row).isDir;
}

int FileModel::indexOfPath(const QString &path) const
{
    const QString clean = QDir::cleanPath(path);
    for (int i = 0; i < m_entries.size(); ++i)
        if (m_entries.at(i).path == clean)
            return i;
    return -1;
}

QStringList FileModel::urlsAt(const QVariantList &rows) const
{
    QStringList urls;
    for (const QString &path : pathsAt(rows))
        urls << QString::fromLatin1(QUrl::fromLocalFile(path).toEncoded());
    return urls;
}
