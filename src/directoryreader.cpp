#include "directoryreader.h"
#include "trashstore.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QLocale>
#include <QMimeDatabase>
#include <QHash>
#include <algorithm>

namespace DirectoryReader {
bool less(const Entry &a, const Entry &b, Sort sort)
{
    if (a.isDir != b.isDir) return a.isDir;
    int cmp = 0;
    switch (sort.key) {
    case Size: cmp = (a.sizeBytes > b.sizeBytes) - (a.sizeBytes < b.sizeBytes); break;
    case Type: cmp = a.mimeType.compare(b.mimeType, Qt::CaseInsensitive); break;
    case Date: cmp = (a.modifiedMs > b.modifiedMs) - (a.modifiedMs < b.modifiedMs); break;
    default: break;
    }
    if (!cmp) cmp = a.name.compare(b.name, Qt::CaseInsensitive);
    if (cmp != 0) return sort.descending ? cmp > 0 : cmp < 0;
    return a.path < b.path; // deterministic even for case variants / merged trash
}

Result read(const QString &path, const std::atomic_bool &cancel, const Batch &batch, Sort sort)
{
    Result result;
    if (cancel.load()) { result.cancelled = true; return result; }
    const QString homeTrash = TrashStore::homeRoot();
    const bool trashView = !homeTrash.isEmpty() && path == homeTrash + QStringLiteral("/files");
    if (!QDir(path).exists()) {
        result.disappeared = true;
        return result;
    }
    if (trashView) {
        // The security checks and migration are the same as in teste2.
        for (const QString &root : TrashStore::roots())
            if (TrashStore::validRoot(root)) result.directories << root + QStringLiteral("/files");
    } else {
        if (TrashStore::contains(path)) {
            if (QFileInfo(path).isSymLink()) return result;
            bool isFilesRoot = false;
            for (const auto &root : TrashStore::roots())
                if (path == root + QStringLiteral("/files")) { isFilesRoot = true; break; }
            if (!isFilesRoot && TrashStore::memberRoot(path, false).isEmpty()) return result;
        }
        result.directories << path;
    }
    result.directories.removeDuplicates();

    // Keep the enumeration compact. Formatting and absolute paths are
    // produced only when a sorted batch is ready to be published.
    struct Candidate { QString name; QFileInfo info; bool isDir; };
    QList<Candidate> candidates;
    const auto filters = QDir::AllEntries | QDir::NoDotAndDotDot | QDir::System | QDir::Hidden;
    for (const auto &dir : std::as_const(result.directories)) {
        QDirIterator it(dir, filters);
        while (!cancel.load() && it.hasNext()) {
            QFileInfo fi = it.nextFileInfo();
            const auto name = fi.fileName();
            const bool isDir = fi.isDir();
            candidates.append({name, std::move(fi), isDir});
        }
        if (cancel.load()) { result.cancelled = true; return result; }
    }
    struct Obsolete {};
    try {
        if (sort.key == Name) std::sort(candidates.begin(), candidates.end(), [&](const Candidate &a, const Candidate &b) {
            if (cancel.load(std::memory_order_relaxed)) throw Obsolete{};
            if (a.isDir != b.isDir) return a.isDir;
            const int cmp = a.name.compare(b.name, Qt::CaseInsensitive);
            return cmp ? (sort.descending ? cmp > 0 : cmp < 0) : a.info.absoluteFilePath() < b.info.absoluteFilePath();
        });
    } catch (const Obsolete &) {
        result.cancelled = true;
        return result;
    }
    const QMimeDatabase mimeDb;
    const QLocale locale;
    // Share repeated strings for files with identical sizes/dates/icons.
    // These are per-snapshot bounded tables; no stale metadata survives refresh.
    QHash<qint64, QString> sizeStrings, dateStrings;
    QHash<QString, QString> iconStrings, mimeStrings;
    const auto formatted = [](auto &cache, const auto &key, auto make, qsizetype limit) {
        const auto it = cache.constFind(key);
        if (it != cache.cend()) return it.value();
        const QString value = make();
        if (cache.size() < limit) cache.insert(key, value);
        return value;
    };
    constexpr qsizetype batchSize = 256;
    Entries entries;
    entries.reserve(sort.key == Name ? batchSize : candidates.size());
    for (auto &candidate : candidates) {
        if (cancel.load()) { result.cancelled = true; return result; }
        Entry e;
        e.name = std::move(candidate.name);
        const auto &fi = candidate.info;
        e.path = fi.absoluteFilePath();
        e.isDir = candidate.isDir;
        e.hidden = fi.isHidden();
        if (!e.isDir) {
            const auto size = fi.size();
            e.sizeBytes = size;
            e.sizeKnown = fi.isFile() && !fi.isSymLink();
            e.sizeText = formatted(sizeStrings, size, [&]{ return locale.formattedDataSize(size); }, 1024);
        }
        const auto modified = fi.lastModified();
        if (modified.isValid()) {
            e.modifiedMs = modified.toMSecsSinceEpoch();
            e.modified = formatted(dateStrings, modified.toMSecsSinceEpoch(),
                [&]{ return locale.toString(modified, QLocale::ShortFormat); }, 2048);
        }
        const auto mime = e.isDir ? QMimeType() : mimeDb.mimeTypeForFile(fi, QMimeDatabase::MatchExtension);
        const QString type = e.isDir ? QStringLiteral("inode/directory") : mime.name();
        e.mimeType = formatted(mimeStrings, type, [&]{ return type; }, 256);
        e.thumbnailCandidate = e.sizeKnown && type.startsWith(QLatin1String("image/"))
            && type != QLatin1String("image/svg+xml") && type != QLatin1String("image/svg+xml-compressed");
        const QString icon = e.isDir ? QStringLiteral("folder") : mime.iconName();
        e.icon = formatted(iconStrings, icon, [&]{ return icon; }, 256);
        candidate.info = QFileInfo(); // release the metadata as soon as it is converted
        entries.append(std::move(e));
        if (sort.key == Name && entries.size() == batchSize) {
            if (!batch(std::move(entries))) { result.cancelled = true; return result; }
            entries = Entries();
            entries.reserve(batchSize);
        }
    }
    if (sort.key != Name) {
        try {
            std::sort(entries.begin(), entries.end(), [&](const Entry &a, const Entry &b) {
                if (cancel.load(std::memory_order_relaxed)) throw Obsolete{};
                return less(a, b, sort);
            });
        } catch (const Obsolete &) { result.cancelled = true; return result; }
        for (qsizetype i = 0; i < entries.size(); i += batchSize) {
            if (cancel.load() || !batch(entries.mid(i, batchSize))) { result.cancelled = true; return result; }
        }
    } else if (!entries.isEmpty() && !batch(std::move(entries))) result.cancelled = true;
    if (cancel.load()) result.cancelled = true;
    return result;
}
}
