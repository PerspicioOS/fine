#include "places.h"

#include <QDir>
#include <QFile>
#include "fileoperations.h"
#include <QStandardPaths>
#include <QVariantMap>

Places::Places(QObject *parent)
    : QObject(parent)
{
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
    const QString trashRoot = QFileInfo(trashFiles).absolutePath();
    const bool existed = QDir(trashRoot).exists();
    QDir().mkpath(trashFiles);
    QDir().mkpath(FileOperations::trashInfoDir());
    if (!existed)
        QFile::setPermissions(trashRoot, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);

    QVariantMap trash;
    trash["name"] = tr("Lixeira");
    trash["icon"] = "user-trash";
    trash["path"] = trashFiles;
    m_items.append(trash);
}
