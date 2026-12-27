#pragma once

#include <QString>
#include <QStringList>
#include <QList>
#include <atomic>
#include <functional>

namespace DirectoryReader {
struct Entry {
    QString name, path, sizeText, modified, icon;
    qint64 sizeBytes = 0, modifiedMs = 0;
    QString mimeType;
    bool isDir = false;
    bool hidden = false;
    bool sizeKnown = false;
    bool thumbnailCandidate = false;

    bool operator==(const Entry &other) const {
        return path == other.path && name == other.name && isDir == other.isDir
            && hidden == other.hidden && sizeText == other.sizeText
            && modified == other.modified && icon == other.icon
            && sizeBytes == other.sizeBytes && modifiedMs == other.modifiedMs && mimeType == other.mimeType
            && sizeKnown == other.sizeKnown && thumbnailCandidate == other.thumbnailCandidate;
    }
};
using Entries = QList<Entry>;
enum SortKey { Name, Size, Type, Date };
struct Sort { int key = Name; bool descending = false; };
bool less(const Entry &a, const Entry &b, Sort sort = {});
struct Result {
    QStringList directories;
    bool disappeared = false;
    bool cancelled = false;
};
using Batch = std::function<bool(Entries &&)>;
// Only the worker accesses the filesystem. Batches are globally sorted,
// and the caller may stop the scan while enumerating or publishing.
Result read(const QString &path, const std::atomic_bool &cancel, const Batch &batch, Sort sort = {});
}
