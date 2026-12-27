#include "filemodel.h"

#include <QDesktopServices>
#include <algorithm>
#include <limits>
#include <QDir>
#include <QLocale>
#include <QSemaphore>
#include <QThread>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include "fileoperations.h"
#include "trashstore.h"

FileModel::FileModel(QObject *parent)
    : QAbstractListModel(parent)
{
    m_pool.setMaxThreadCount(1);
    m_pool.setExpiryTimeout(1500);
    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(250);
    connect(&m_refreshTimer, &QTimer::timeout, this, &FileModel::refresh);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &FileModel::scheduleRefresh);
    navigate(QStandardPaths::writableLocation(QStandardPaths::HomeLocation), true);
}

FileModel::~FileModel()
{
    if (m_cancel) m_cancel->store(true);
    m_pool.clear();
    m_pool.waitForDone();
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
    case ThumbnailCandidateRole: return e.thumbnailCandidate;
    case ThumbnailStampRole: return e.thumbnailCandidate ? QString::number(e.modifiedMs) + QLatin1Char(':') + QString::number(e.sizeBytes) : QString();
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
        {ThumbnailCandidateRole, "thumbnailCandidate"},
        {ThumbnailStampRole, "thumbnailStamp"},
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
    rebuildVisible();
}

void FileModel::setShowHidden(bool show)
{
    if (m_showHidden == show)
        return;
    m_showHidden = show;
    emit showHiddenChanged();
    rebuildVisible();
}

bool FileModel::navigate(const QString &path, bool addToHistory)
{
    const QString clean = QDir::cleanPath(path);
    if (path.isEmpty() || !QDir::isAbsolutePath(clean) || !QDir(clean).exists() || !QFileInfo(clean).isReadable()) {
        emit navigationError(tr("Não foi possível acessar a pasta: %1").arg(path));
        return false;
    }
    if (clean == m_path) return true;
    if (TrashStore::contains(clean)) {
        if (QFileInfo(clean).isSymLink()) return false;
        if (!FileOperations::trashFilesDirs().contains(clean) && clean != FileOperations::trashFilesDir()
            && TrashStore::memberRoot(clean, false).isEmpty()) return false;
    }

    m_refreshTimer.stop();
    m_refreshPending = false;
    if (!m_watcher.directories().isEmpty())
        m_watcher.removePaths(m_watcher.directories());
    if (m_cancel) m_cancel->store(true);
    ++m_generation; // invalidate queued deliveries before changing path
    m_path = clean;
    m_watcher.addPath(m_path);

    if (addToHistory) {
        m_history = m_history.mid(0, m_historyPos + 1);
        m_history.append(m_path);
        m_historyPos = m_history.size() - 1;
    }

    m_filter.clear();
    beginResetModel();
    m_entries.clear();
    m_all.clear();
    m_pending.clear();
    m_summary = {};
    endResetModel();
    emit summaryChanged();
    emit countChanged();
    emit filterChanged();
    beginLoad(true);
    emit pathChanged();
    emit historyChanged();
    return true;
}

void FileModel::setLoading(bool value)
{
    if (m_loading == value) return;
    m_loading = value;
    emit loadingChanged();
}

void FileModel::scheduleRefresh()
{
    // A change during enumeration requires a new snapshot. Debounce bursts,
    // but never repeatedly cancel the current directory merely because it changes.
    if (!m_active) { m_dirty = true; return; }
    if (m_loading) m_refreshPending = true;
    else m_refreshTimer.start();
}

void FileModel::beginLoad(bool progressive)
{
    if (!m_active) { m_dirty = true; return; }
    if (m_cancel) m_cancel->store(true);
    m_pool.clear(); // at most one running job and the latest requested job
    const auto cancel = std::make_shared<std::atomic_bool>(false);
    m_cancel = cancel;
    const quint64 generation = ++m_generation;
    const QString path = m_path;
    const auto sort = m_sort;
    m_pending.clear();
    setLoading(true);

    // Backpressure prevents an unbounded number of queued batches if the GUI is busy.
    const auto permits = std::make_shared<QSemaphore>(2);
    m_pool.start([this, cancel, generation, path, progressive, permits, sort] {
        const auto result = DirectoryReader::read(path, *cancel, [&](Entries &&entries) {
            while (!cancel->load() && !permits->tryAcquire(1, 20)) {}
            if (cancel->load()) return false;
            QMetaObject::invokeMethod(this,
                [this, generation, progressive, permits, entries = std::move(entries)]() mutable {
                    permits->release();
                    acceptBatch(generation, std::move(entries), progressive);
                }, Qt::QueuedConnection);
            return true;
        }, sort);
        QMetaObject::invokeMethod(this, [this, generation, result, progressive] {
            finishLoad(generation, result, progressive);
        }, Qt::QueuedConnection);
    });
}

bool FileModel::matches(const Entry &entry) const
{
    return (m_showHidden || !entry.hidden)
        && (m_filter.isEmpty() || entry.name.contains(m_filter, Qt::CaseInsensitive));
}

void FileModel::acceptBatch(quint64 generation, Entries &&entries, bool progressive)
{
    if (generation != m_generation) return;
    if (!progressive) {
        m_pending.append(std::move(entries));
        return;
    }
    // The worker emits sorted batches. Appending is cheaper than diffing the
    // entire prefix every time, and does not disturb existing rows or selection.
    Entries visible;
    visible.reserve(entries.size());
    for (const auto &entry : std::as_const(entries))
        if (matches(entry)) visible.append(entry);
    m_all.append(std::move(entries));
    if (visible.isEmpty()) return;
    const int first = rowCount();
    beginInsertRows({}, first, first + int(visible.size()) - 1);
    for (const auto &entry : std::as_const(visible)) m_summary.include(entry);
    m_entries.append(std::move(visible));
    endInsertRows();
    emit countChanged();
    emit summaryChanged();
}

void FileModel::finishLoad(quint64 generation, const DirectoryReader::Result &result, bool progressive)
{
    if (generation != m_generation || result.cancelled) return;
    if (result.disappeared) {
        m_refreshPending = false;
        m_pending.clear();
        m_all.clear();
        rebuildVisible();
        setLoading(false);
        const auto home = QStandardPaths::writableLocation(QStandardPaths::HomeLocation);
        if (home != m_path) navigate(home, true);
        else emit loadFinished();
        return;
    }
    // Reconcile the watches too: mounts may have been removed while scanning.
    QStringList wanted = result.directories;
    if (!wanted.contains(m_path)) wanted << m_path;
    const auto current = m_watcher.directories();
    for (const auto &p : current)
        if (!wanted.contains(p)) m_watcher.removePath(p);
    bool newWatch = false;
    for (const auto &p : wanted)
        if (!current.contains(p) && m_watcher.addPath(p)) newWatch = true;

    if (!progressive) {
        m_all = std::move(m_pending);
        rebuildVisible();
    } else if (m_entries.size() == m_all.size()) {
        m_entries = m_all; // same sorted rows, share storage without a signal
    }
    if (m_refreshPending || newWatch) {
        m_refreshPending = false;
        beginLoad(false);
        return;
    }
    setLoading(false);
    emit loadFinished();
}

void FileModel::rebuildVisible()
{
    // In the common unfiltered view the two lists can share their backing
    // allocation. No second full copy survives at rest.
    if (std::all_of(m_all.cbegin(), m_all.cend(), [this](const Entry &e) { return matches(e); })) {
        applyVisible(m_all);
        m_entries = m_all;
        return;
    }
    Entries desired;
    desired.reserve(m_all.size());
    for (const auto &entry : std::as_const(m_all))
        if (matches(entry)) desired.append(entry);
    applyVisible(desired);
}
// Both lists have the same stable sort order. Coalesce adjacent insertions and
// removals; metadata-only changes emit dataChanged, never a model reset.
void FileModel::applyVisible(const Entries &desired)
{
    if (m_entries == desired) return;
    emit contentsAboutToChange();
    const auto oldCount = rowCount();
    int i = 0, j = 0;
    while (i < rowCount() || j < desired.size()) {
        if (i < rowCount() && (j == desired.size() || lessEntry(m_entries.at(i), desired.at(j)))) {
            int end = i + 1;
            while (end < rowCount() && (j == desired.size()
                   || lessEntry(m_entries.at(end), desired.at(j)))) ++end;
            beginRemoveRows({}, i, end - 1);
            m_entries.remove(i, end - i);
            endRemoveRows();
        } else if (j < desired.size() && (i == rowCount() || lessEntry(desired.at(j), m_entries.at(i)))) {
            int end = j + 1;
            while (end < desired.size() && (i == rowCount()
                   || lessEntry(desired.at(end), m_entries.at(i)))) ++end;
            beginInsertRows({}, i, i + end - j - 1);
            // A bulk splice instead of one insert per row.
            if (i == rowCount()) m_entries.append(desired.mid(j, end - j));
            else {
                m_entries.insert(i, end - j, Entry{});
                std::copy(desired.cbegin() + j, desired.cbegin() + end, m_entries.begin() + i);
            }
            endInsertRows();
            i += end - j;
            j = end;
        } else {
            if (m_entries.at(i) == desired.at(j)) { ++i; ++j; continue; }
            const int start = i;
            do {
                m_entries[i] = desired.at(j);
                ++i; ++j;
            } while (i < rowCount() && j < desired.size()
                && !lessEntry(m_entries.at(i), desired.at(j))
                && !lessEntry(desired.at(j), m_entries.at(i))
                && !(m_entries.at(i) == desired.at(j)));
            emit dataChanged(index(start), index(i - 1));
        }
    }
    m_summary = {};
    for (const auto &e : desired) m_summary.include(e);
    if (rowCount() != oldCount) emit countChanged();
    emit contentsChanged();
    emit summaryChanged();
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
    if (!navigate(m_history.at(m_historyPos), false)) ++m_historyPos;
}

void FileModel::goForward()
{
    if (!canGoForward())
        return;
    ++m_historyPos;
    if (!navigate(m_history.at(m_historyPos), false)) --m_historyPos;
}

void FileModel::goUp()
{
    if (canGoUp())
        navigate(QFileInfo(m_path).absolutePath(), true);
}

void FileModel::refresh()
{
    m_refreshTimer.stop();
    if (!m_active) { m_dirty = true; return; }
    if (m_loading) { m_refreshPending = true; return; }
    beginLoad(false);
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
    // The rows are sorted by directory flag, name and path. Binary search
    // avoids maintaining a second hash of every path in a large directory.
    if (m_sort.key != DirectoryReader::Name) {
        for (int i = 0; i < rowCount(); ++i) if (m_entries.at(i).path == path) return i;
        return -1;
    }
    Entry probe;
    probe.path = QDir::cleanPath(path);
    probe.name = QFileInfo(probe.path).fileName();
    for (const bool dir : {true, false}) {
        probe.isDir = dir;
        const auto it = std::lower_bound(m_entries.cbegin(), m_entries.cend(), probe, [this](const Entry &a, const Entry &b) { return lessEntry(a,b); });
        if (it != m_entries.cend() && it->path == probe.path) return int(it - m_entries.cbegin());
    }
    return -1;
}

QVariantList FileModel::rowsForPaths(const QStringList &paths) const
{
    QVariantList rows;
    rows.reserve(paths.size());
    QHash<QString, int> indices;
    if (m_sort.key != DirectoryReader::Name && paths.size() > 8)
        for (int i = 0; i < rowCount(); ++i) indices.insert(m_entries.at(i).path, i);
    for (const auto &path : paths) {
        const int row = indices.isEmpty() ? indexOfPath(path) : indices.value(path, -1);
        if (row >= 0) rows.append(row);
    }
    return rows;
}

QString FileModel::pathAt(int row) const
{
    return row >= 0 && row < rowCount() ? m_entries.at(row).path : QString();
}

QStringList FileModel::urlsAt(const QVariantList &rows) const
{
    QStringList urls;
    for (const QString &path : pathsAt(rows))
        urls << QString::fromLatin1(QUrl::fromLocalFile(path).toEncoded());
    return urls;
}

bool FileModel::navigateAddress(const QString &address)
{
    QString p = address;
    if (p.startsWith("file:")) {
        const QUrl url(p);
        if (!url.isLocalFile()) return false;
        p = url.toLocalFile();
    }
    if (p == "~") p = QDir::homePath();
    else if (p.startsWith("~/")) p = QDir::home().filePath(p.mid(2));
    if (p.isEmpty()) return false;
    if (!QDir::isAbsolutePath(p)) p = QDir(m_path).absoluteFilePath(p);
    return navigate(p, true);
}

void FileModel::setActive(bool active)
{
    if (m_active == active) return;
    m_active = active;
    if (!active) {
        m_dirty = m_dirty || m_loading || m_refreshPending || m_refreshTimer.isActive();
        m_refreshTimer.stop();
        if (m_cancel) m_cancel->store(true);
        ++m_generation;
        m_pool.clear();
        m_pending.clear();
        m_refreshPending = false;
        setLoading(false);
    } else {
        // Refresh even if a watch was invalidated while inactive.
        m_dirty = false;
        beginLoad(false);
    }
}

void FileModel::setSort(int key, bool descending)
{
    if (key < DirectoryReader::Name || key > DirectoryReader::Date ||
        (m_sort.key == key && m_sort.descending == descending)) return;
    const bool reload = m_loading;
    if (reload) {
        if (m_cancel) m_cancel->store(true);
        ++m_generation;
    }
    emit contentsAboutToChange();
    const auto persistent = persistentIndexList();
    QStringList paths;
    for (const auto &idx : persistent) paths << pathAt(idx.row());
    emit layoutAboutToBeChanged();
    m_sort = {key, descending};
    auto cmp = [this](const Entry &a, const Entry &b) { return lessEntry(a,b); };
    std::sort(m_all.begin(), m_all.end(), cmp);
    std::sort(m_entries.begin(), m_entries.end(), cmp);
    QModelIndexList changed;
    for (const auto &p : paths) changed << index(indexOfPath(p));
    changePersistentIndexList(persistent, changed);
    emit layoutChanged();
    emit sortChanged();
    emit contentsChanged();
    emit summaryChanged();
    if (reload) beginLoad(false);
}

void FileModel::Summary::include(const Entry &entry)
{
    if (entry.isDir) { ++folders; return; }
    ++files;
    if (!entry.sizeKnown || entry.sizeBytes < 0) return;
    ++known;
    const auto n = quint64(entry.sizeBytes);
    if (n > std::numeric_limits<quint64>::max() - bytes) overflow = true;
    else if (!overflow) bytes += n;
}
QVariantMap FileModel::Summary::map() const
{
    QString size;
    if (known && !overflow) {
        if (bytes <= quint64(std::numeric_limits<qint64>::max()))
            size = QLocale().formattedDataSize(qint64(bytes));
        else size = QLocale().toString(bytes) + QStringLiteral(" B");
    }
    return {{"files",files},{"folders",folders},{"known",known},
            {"count",files+folders},{"bytes",QVariant::fromValue(bytes)},{"size",size}};
}
QVariantMap FileModel::directorySummary() const { return m_summary.map(); }
QVariantMap FileModel::selectionSummary(const QVariantList &rows) const
{
    Summary total;
    QSet<int> seen;
    for (const auto &value : rows) {
        bool ok = false;
        const int row = value.toInt(&ok);
        if (ok && row >= 0 && row < m_entries.size() && !seen.contains(row)) {
            seen.insert(row);
            total.include(m_entries.at(row));
        }
    }
    return total.map();
}
