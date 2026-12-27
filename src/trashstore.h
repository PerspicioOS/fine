#pragma once
#include <QString>
#include <QStringList>
#include "safefiles.h"

namespace TrashStore {
QString homeRoot();
bool initializeHome();
QStringList mountPoints(bool onlyDiskFs);
QString volumeOf(const QStringList &mounts, const QString &path);
QStringList roots();
bool contains(const QString &path);
QString memberRoot(const QString &path, bool topOnly);
QString restoreOrigin(const QString &root, const QString &name);
QString infoPath(const QString &root, const QString &name);
void put(const QString &source, const SafeFiles::Cancel &cancel);
void removeRecord(const QString &root, const QString &name);
bool validRoot(const QString &root);
} // namespace TrashStore
