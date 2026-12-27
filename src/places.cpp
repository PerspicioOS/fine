#include "places.h"

#include <QDir>
#include <QSettings>
#include <QFileInfo>
#include <QFile>
#include "fileoperations.h"
#include "trashstore.h"
#include <QStandardPaths>
#include <QVariantMap>

Places::Places(QObject *parent)
    : QObject(parent)
{
    m_favorites = QSettings().value("favorites/paths").toStringList();
    m_favorites.removeDuplicates();
    struct Entry {
        QString name;
        QString icon;
        QStandardPaths::StandardLocation location;
    };

    const QList<Entry> entries = {
        {tr("Início"),           "user-home",        QStandardPaths::HomeLocation},
        {tr("Área de trabalho"), "user-desktop",     QStandardPaths::DesktopLocation},
        {tr("Documentos"),       "folder-documents", QStandardPaths::DocumentsLocation},
        {tr("Downloads"),        "folder-download",  QStandardPaths::DownloadLocation},
        {tr("Imagens"),          "folder-pictures",  QStandardPaths::PicturesLocation},
        {tr("Músicas"),          "folder-music",     QStandardPaths::MusicLocation},
        {tr("Vídeos"),           "folder-videos",    QStandardPaths::MoviesLocation},
    };

    for (const Entry &e : entries) {
        const QString path = QStandardPaths::writableLocation(e.location);
        if (path.isEmpty() || !QDir(path).exists())
            continue;
        QVariantMap item;
        item["name"] = e.name;
        item["icon"] = e.icon;
        item["path"] = path;
        m_items.append(item);
    }

    // Lixeira (cria a estrutura padrão se ainda não existir)
    const QString trashFiles = FileOperations::trashFilesDir();
    TrashStore::initializeHome();

    QVariantMap trash;
    trash["name"] = tr("Lixeira");
    trash["icon"] = "user-trash";
    trash["path"] = trashFiles;
    m_items.append(trash);
}

QVariantList Places::favorites() const {
    QVariantList result;
    for (const auto &path : m_favorites) {
        const auto name = QFileInfo(path).fileName();
        result << QVariantMap{{"name", name.isEmpty() ? path : name}, {"icon", "folder"}, {"path", path}};
    }
    return result;
}
bool Places::isFavorite(const QString &path) const { return m_favorites.contains(QDir::cleanPath(path)); }
void Places::saveFavorites() { QSettings().setValue("favorites/paths", m_favorites); emit favoritesChanged(); }
void Places::removeFavorite(const QString &path) { if (m_favorites.removeAll(QDir::cleanPath(path))) saveFavorites(); }
bool Places::toggleFavorite(const QString &path) {
    const auto clean = QDir::cleanPath(path);
    if (isFavorite(clean)) { removeFavorite(clean); return true; }
    if (!QDir::isAbsolutePath(clean) || !QFileInfo(clean).isDir() || !QFileInfo(clean).isReadable()
        || TrashStore::contains(clean)) return false;
    m_favorites << clean;
    saveFavorites(); return true;
}
