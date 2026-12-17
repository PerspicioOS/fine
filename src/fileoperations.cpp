#include "fileoperations.h"

#include <QClipboard>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMimeData>
#include <QStandardPaths>
#include <QUrl>
#include <functional>

namespace {

bool taken(const QString &path)
{
    const QFileInfo fi(path);
    return fi.exists() || fi.isSymLink();
}

// "foto.jpg" -> "foto (2).jpg" se já existir
QString uniquePath(const QString &dir, const QString &name, bool isDir)
{
    const QDir d(dir);
    QString candidate = d.filePath(name);
    if (!taken(candidate))
        return candidate;

    QString base = name;
    QString suffix;
    if (!isDir) {
        const QFileInfo fi(name);
        if (!fi.completeBaseName().isEmpty()) {
            base = fi.completeBaseName();
            suffix = fi.suffix();
        }
    }
    for (int i = 2; i < 10000; ++i) {
        QString n = base + QStringLiteral(" (%1)").arg(i);
        if (!suffix.isEmpty())
            n += QLatin1Char('.') + suffix;
        candidate = d.filePath(n);
        if (!taken(candidate))
            return candidate;
    }
    return d.filePath(name);
}

qint64 totalSize(const QString &path)
{
    const QFileInfo fi(path);
    if (fi.isSymLink())
        return 0;
    if (!fi.isDir())
        return fi.isFile() ? fi.size() : 0;

    qint64 sum = 0;
    QDirIterator it(path, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
                    QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        const QFileInfo f = it.fileInfo();
        if (f.isFile() && !f.isSymLink())
            sum += f.size();
    }
    return sum;
}

struct Progress {
    std::atomic<bool> *cancel = nullptr;
    bool cancelled = false;
    qint64 total = 0;
    qint64 done = 0;
    QElapsedTimer timer;
    std::function<void(double)> report;

    void flush() { report(total > 0 ? double(done) / double(total) : 1.0); }
    void add(qint64 n)
    {
        done += n;
        if (timer.elapsed() > 80) {
            timer.restart();
            flush();
        }
    }
};

bool copyFile(const QString &src, const QString &dst, Progress &p, QString *err)
{
    QFile in(src);
    if (!in.open(QIODevice::ReadOnly)) {
        *err = in.errorString();
        return false;
    }
    QFile out(dst);
    if (!out.open(QIODevice::WriteOnly)) {
        *err = out.errorString();
        return false;
    }

    QByteArray buf(1 << 20, Qt::Uninitialized);
    while (true) {
        if (p.cancel->load()) {
            p.cancelled = true;
            out.close();
            QFile::remove(dst);
            return false;
        }
        const qint64 n = in.read(buf.data(), buf.size());
        if (n < 0) {
            *err = in.errorString();
            out.close();
            QFile::remove(dst);
            return false;
        }
        if (n == 0)
            break;
        if (out.write(buf.constData(), n) != n) {
            *err = out.errorString();
            out.close();
            QFile::remove(dst);
            return false;
        }
        p.add(n);
    }
    out.close();
    out.setPermissions(in.permissions());
    return true;
}

bool copyTree(const QString &src, const QString &dst, Progress &p, QString *err)
{
    const QFileInfo fi(src);

    if (fi.isSymLink())
        return QFile::link(fi.symLinkTarget(), dst) || (*err = QStringLiteral("link"), false);

    if (fi.isDir()) {
        if (!QDir().mkpath(dst)) {
            *err = QStringLiteral("mkdir");
            return false;
        }
        const QFileInfoList entries = QDir(src).entryInfoList(
            QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
        for (const QFileInfo &e : entries) {
            if (!copyTree(e.absoluteFilePath(), QDir(dst).filePath(e.fileName()), p, err))
                return false;
        }
        QFile::setPermissions(dst, fi.permissions());
        return true;
    }

    if (fi.isFile())
        return copyFile(src, dst, p, err);

    return true; // arquivos especiais (sockets, dispositivos...) são ignorados
}

void removeAny(const QString &path)
{
    const QFileInfo fi(path);
    if (fi.isDir() && !fi.isSymLink())
        QDir(path).removeRecursively();
    else
        QFile::remove(path);
}

// Lê "Path=" de um arquivo .trashinfo (caminho original do item apagado)
QString readTrashOrigin(const QString &infoFile)
{
    QFile f(infoFile);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.startsWith(QLatin1String("Path="))) {
            const QString p = QUrl::fromPercentEncoding(line.mid(5).toUtf8());
            return p.startsWith(QLatin1Char('/')) ? p : QString();
        }
    }
    return {};
}

// Remove de vez; se falhar por pasta somente leitura, libera permissões e tenta de novo.
void removeTreeForce(const QString &path)
{
    removeAny(path);
    if (!taken(path))
        return;

    const QFileInfo fi(path);
    if (fi.isDir() && !fi.isSymLink()) {
        constexpr auto rwx = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner;
        QFile::setPermissions(path, fi.permissions() | rwx);
        QDirIterator it(path, QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            it.next();
            if (!it.fileInfo().isSymLink())
                QFile::setPermissions(it.filePath(), it.fileInfo().permissions() | rwx);
        }
        removeAny(path);
    }
}

} // namespace

// ---------------------------------------------------------------------------

FileOperations::FileOperations(QObject *parent)
    : QObject(parent)
{
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged,
            this, &FileOperations::clipboardChanged);
}

FileOperations::~FileOperations()
{
    if (m_thread) {
        m_cancel = true;
        m_thread->wait();
        delete m_thread;
    }
}

bool FileOperations::canPaste() const
{
    const QMimeData *md = QGuiApplication::clipboard()->mimeData();
    return md && md->hasUrls();
}

void FileOperations::setClipboard(const QStringList &paths, bool cut)
{
    if (paths.isEmpty())
        return;
    QList<QUrl> urls;
    for (const QString &p : paths)
        urls << QUrl::fromLocalFile(p);

    auto *md = new QMimeData;
    md->setUrls(urls);
    md->setData(QStringLiteral("application/x-kde-cutselection"), cut ? "1" : "0");
    QGuiApplication::clipboard()->setMimeData(md);
}

void FileOperations::copy(const QStringList &paths) { setClipboard(paths, false); }
void FileOperations::cut(const QStringList &paths) { setClipboard(paths, true); }

void FileOperations::paste(const QString &destDir)
{
    const QMimeData *md = QGuiApplication::clipboard()->mimeData();
    if (!md || !md->hasUrls())
        return;

    QStringList paths;
    for (const QUrl &u : md->urls())
        if (u.isLocalFile())
            paths << u.toLocalFile();
    if (paths.isEmpty())
        return;

    const bool isCut = md->data(QStringLiteral("application/x-kde-cutselection")).startsWith('1');
    m_clearClipboardAfter = isCut;
    startJob(isCut ? Kind::Move : Kind::Copy, paths, destDir);
}

void FileOperations::trash(const QStringList &paths)
{
    if (!paths.isEmpty())
        startJob(Kind::Trash, paths, QString());
}

QString FileOperations::trashFilesDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
           + QStringLiteral("/Trash/files");
}

QString FileOperations::trashInfoDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)
           + QStringLiteral("/Trash/info");
}

bool FileOperations::isInTrash(const QString &path) const
{
    const QString clean = QDir::cleanPath(path);
    const QString root = trashFilesDir();
    return clean == root || clean.startsWith(root + QLatin1Char('/'));
}

void FileOperations::restore(const QStringList &paths)
{
    if (!paths.isEmpty())
        startJob(Kind::Restore, paths, QString());
}

void FileOperations::deletePermanently(const QStringList &paths)
{
    if (!paths.isEmpty())
        startJob(Kind::Delete, paths, QString());
}

void FileOperations::emptyTrash()
{
    const QFileInfoList list = QDir(trashFilesDir()).entryInfoList(
        QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    if (list.isEmpty()) {
        emit errorOccurred(tr("A lixeira já está vazia."));
        return;
    }
    QStringList paths;
    for (const QFileInfo &fi : list)
        paths << fi.absoluteFilePath();
    startJob(Kind::EmptyTrash, paths, QString());
}

void FileOperations::cancel()
{
    m_cancel = true;
}

void FileOperations::startJob(Kind kind, const QStringList &sources, const QString &destDir)
{
    if (m_busy) {
        emit errorOccurred(tr("Aguarde a operação atual terminar."));
        return;
    }

    const QString what = sources.size() == 1 ? QFileInfo(sources.first()).fileName()
                                             : tr("%1 itens").arg(sources.size());
    switch (kind) {
    case Kind::Copy:  setStatusText(tr("Copiando %1…").arg(what)); break;
    case Kind::Move:  setStatusText(tr("Movendo %1…").arg(what)); break;
    case Kind::Trash: setStatusText(tr("Enviando %1 para a lixeira…").arg(what)); break;
    case Kind::Restore: setStatusText(tr("Restaurando %1…").arg(what)); break;
    case Kind::Delete: setStatusText(tr("Excluindo %1…").arg(what)); break;
    case Kind::EmptyTrash: setStatusText(tr("Esvaziando a lixeira…")); break;
    }
    m_kind = kind;

    m_cancel = false;
    m_busy = true;
    setProgress(0.0);
    emit busyChanged();

    m_thread = QThread::create([this, kind, sources, destDir] { runJob(kind, sources, destDir); });
    m_thread->start();
}

void FileOperations::runJob(Kind kind, QStringList sources, QString destDir)
{
    Progress p;
    p.cancel = &m_cancel;
    p.timer.start();
    p.report = [this](double v) {
        QMetaObject::invokeMethod(this, [this, v] { setProgress(v); }, Qt::QueuedConnection);
    };

    QList<qint64> sizes;
    if (kind == Kind::Copy || kind == Kind::Move || kind == Kind::Restore) {
        for (const QString &s : std::as_const(sources)) {
            sizes << totalSize(s);
            p.total += sizes.last();
        }
    } else {
        p.total = sources.size();   // progresso por item
    }

    QStringList errors;
    QStringList created;
    const QString dstDir = QDir::cleanPath(destDir);

    for (int i = 0; i < sources.size(); ++i) {
        if (m_cancel)
            break;

        const QString &src = sources.at(i);
        const QFileInfo fi(src);
        const QString name = fi.fileName();

        if (!fi.exists() && !fi.isSymLink()) {
            errors << tr("«%1» não existe mais.").arg(name);
            continue;
        }

        if (kind == Kind::Trash) {
            if (!QFile::moveToTrash(src))
                errors << tr("Não foi possível enviar «%1» para a lixeira.").arg(name);
            p.done = i + 1;
            p.flush();
            continue;
        }

        if (kind == Kind::Delete || kind == Kind::EmptyTrash) {
            // Trava de segurança: só apaga de vez o que está DENTRO da lixeira.
            const QString root = trashFilesDir();
            const QString clean = QDir::cleanPath(src);
            if (!clean.startsWith(root + QLatin1Char('/'))) {
                errors << tr("«%1» não está na lixeira.").arg(name);
                continue;
            }
            removeTreeForce(src);
            if (taken(src))
                errors << tr("Não foi possível excluir «%1».").arg(name);
            else if (fi.absolutePath() == root)
                QFile::remove(trashInfoDir() + QLatin1Char('/') + name + QStringLiteral(".trashinfo"));
            p.done = i + 1;
            p.flush();
            continue;
        }

        if (kind == Kind::Restore) {
            const QString infoFile = trashInfoDir() + QLatin1Char('/') + name + QStringLiteral(".trashinfo");
            if (fi.absolutePath() != trashFilesDir()) {
                errors << tr("«%1» só pode ser restaurado a partir da raiz da lixeira.").arg(name);
                continue;
            }
            QString origin = readTrashOrigin(infoFile);
            if (origin.isEmpty())
                origin = QDir::home().filePath(name);   // sem registro: devolve para o Início

            const QFileInfo of(origin);
            if (!QDir().mkpath(of.absolutePath())) {
                errors << tr("Não foi possível restaurar «%1».").arg(name);
                continue;
            }
            const bool isDirItem = fi.isDir() && !fi.isSymLink();
            const QString target = uniquePath(of.absolutePath(), of.fileName(), isDirItem);

            bool ok = QDir().rename(src, target);
            if (!ok) {
                QString err;
                ok = copyTree(src, target, p, &err);
                if (ok)
                    removeAny(src);
                else
                    removeAny(target);
            }
            if (!ok) {
                if (p.cancelled)
                    break;
                errors << tr("Não foi possível restaurar «%1».").arg(name);
                continue;
            }
            QFile::remove(infoFile);
            created << target;
            p.done += sizes.at(i);
            p.flush();
            continue;
        }

        const bool isDir = fi.isDir() && !fi.isSymLink();
        const QString absSrc = fi.absoluteFilePath();

        if (isDir && (dstDir == absSrc || dstDir.startsWith(absSrc + QLatin1Char('/')))) {
            errors << tr("Não é possível colocar a pasta «%1» dentro dela mesma.").arg(name);
            continue;
        }
        if (kind == Kind::Move && fi.absolutePath() == dstDir)
            continue; // já está nesta pasta

        const QString target = uniquePath(destDir, name, isDir);

        if (kind == Kind::Move && QDir().rename(src, target)) {
            p.done += sizes.at(i);
            p.flush();
            created << target;
            continue;
        }

        QString err;
        if (!copyTree(src, target, p, &err)) {
            removeAny(target);
            if (!p.cancelled)
                errors << tr("Não foi possível copiar «%1».").arg(name);
            if (p.cancelled)
                break;
            continue;
        }

        if (kind == Kind::Move) {
            removeAny(src);
            if (QFileInfo(src).exists() || QFileInfo(src).isSymLink())
                errors << tr("«%1» foi copiado, mas o original não pôde ser removido.").arg(name);
        }
        created << target;
    }

    if (kind == Kind::EmptyTrash && errors.isEmpty() && !m_cancel.load()) {
        // Sobras de registros e cache de tamanhos
        const QStringList leftovers = QDir(trashInfoDir()).entryList(QDir::Files | QDir::Hidden);
        for (const QString &f : leftovers)
            QFile::remove(trashInfoDir() + QLatin1Char('/') + f);
        QFile::remove(QFileInfo(trashFilesDir()).absolutePath() + QStringLiteral("/directorysizes"));
    }

    const bool cancelled = m_cancel.load();
    QMetaObject::invokeMethod(this, [this, errors, created, cancelled] {
        finishJob(errors, created, cancelled);
    }, Qt::QueuedConnection);
}

void FileOperations::finishJob(const QStringList &errors, const QStringList &created, bool cancelled)
{
    if (m_thread) {
        m_thread->wait();
        delete m_thread;
        m_thread = nullptr;
    }

    m_busy = false;
    setProgress(0.0);
    emit busyChanged();

    if (m_clearClipboardAfter && errors.isEmpty() && !cancelled)
        QGuiApplication::clipboard()->clear();
    m_clearClipboardAfter = false;

    if (m_kind == Kind::Restore && errors.isEmpty() && !created.isEmpty()) {
        if (created.size() == 1) {
            const QFileInfo fi(created.first());
            const QString where = fi.absolutePath() == QDir::homePath() ? tr("Início")
                                                                         : fi.dir().dirName();
            emit notice(tr("Restaurado em «%1»").arg(where));
        } else {
            emit notice(tr("%1 itens restaurados").arg(created.size()));
        }
    }

    if (!errors.isEmpty()) {
        QString msg = errors.first();
        if (errors.size() > 1)
            msg += tr(" (e mais %1 problema(s))").arg(errors.size() - 1);
        emit errorOccurred(msg);
    } else if (cancelled) {
        emit errorOccurred(tr("Operação cancelada."));
    }
    emit finished(created);
}

void FileOperations::setProgress(double value)
{
    if (qFuzzyCompare(m_progress, value))
        return;
    m_progress = value;
    emit progressChanged();
}

void FileOperations::setStatusText(const QString &text)
{
    if (m_statusText == text)
        return;
    m_statusText = text;
    emit statusTextChanged();
}

bool FileOperations::rename(const QString &path, const QString &newName)
{
    const QString name = newName.trimmed();
    if (name.isEmpty() || name == QLatin1String(".") || name == QLatin1String("..")
        || name.contains(QLatin1Char('/'))) {
        emit errorOccurred(tr("Esse nome não é válido."));
        return false;
    }

    const QFileInfo fi(path);
    if (name == fi.fileName())
        return true;

    const QString target = fi.dir().filePath(name);
    if (taken(target)) {
        emit errorOccurred(tr("Já existe um item chamado «%1» nesta pasta.").arg(name));
        return false;
    }
    if (!QDir().rename(path, target)) {
        emit errorOccurred(tr("Não foi possível renomear «%1».").arg(fi.fileName()));
        return false;
    }
    return true;
}

QString FileOperations::suggestFolderName(const QString &dir) const
{
    return QFileInfo(uniquePath(dir, tr("Nova pasta"), true)).fileName();
}

QString FileOperations::createFolder(const QString &dir, const QString &name)
{
    const QString clean = name.trimmed();
    if (clean.isEmpty() || clean.contains(QLatin1Char('/')) || clean == QLatin1String(".")
        || clean == QLatin1String("..")) {
        emit errorOccurred(tr("Esse nome não é válido."));
        return {};
    }
    const QString target = uniquePath(dir, clean, true);
    if (!QDir().mkdir(target)) {
        emit errorOccurred(tr("Não foi possível criar a pasta aqui."));
        return {};
    }
    return target;
}
