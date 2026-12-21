#include "fileoperations.h"

#include "apps.h"
#include <QMimeDatabase>

#include <QClipboard>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QMimeData>
#include <QProcess>
#include <QCollator>
#include <QSet>
#include <QStandardPaths>
#include <sys/stat.h>
#include <unistd.h>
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
            return QUrl::fromPercentEncoding(line.mid(5).toUtf8());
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

// Pontos de montagem de discos locais (lê /proc/self/mountinfo).
// Só considera sistemas de arquivos de disco: evita travar em pastas de rede desconectadas.
QStringList readMountPoints(bool onlyDiskFs)
{
    static const QSet<QString> diskFs = {
        QStringLiteral("ext2"), QStringLiteral("ext3"), QStringLiteral("ext4"),
        QStringLiteral("btrfs"), QStringLiteral("xfs"), QStringLiteral("f2fs"),
        QStringLiteral("vfat"), QStringLiteral("msdos"), QStringLiteral("exfat"),
        QStringLiteral("ntfs"), QStringLiteral("ntfs3"), QStringLiteral("fuseblk"),
        QStringLiteral("jfs"), QStringLiteral("reiserfs"), QStringLiteral("hfsplus"),
        QStringLiteral("zfs"), QStringLiteral("bcachefs"), QStringLiteral("tmpfs")};

    QStringList points;
    QFile f(QStringLiteral("/proc/self/mountinfo"));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return points;

    // arquivos do /proc dizem ter tamanho 0: é preciso ler tudo de uma vez
    const QList<QByteArray> lines = f.readAll().split('\n');
    for (const QByteArray &line : lines) {
        const QStringList tok = QString::fromUtf8(line).trimmed().split(QLatin1Char(' '));
        const int dash = tok.indexOf(QStringLiteral("-"));
        if (tok.size() < 7 || dash < 6 || dash + 1 >= tok.size())
            continue;
        if (onlyDiskFs && !diskFs.contains(tok.at(dash + 1)))
            continue;
        const QString mp = tok.at(4);
        // espaços e outros caracteres vêm escritos como \040, \011...
        QString decoded;
        for (int i = 0; i < mp.size(); ++i) {
            if (mp.at(i) == QLatin1Char('\\') && i + 3 < mp.size()) {
                bool ok = false;
                const int code = mp.mid(i + 1, 3).toInt(&ok, 8);
                if (ok) {
                    decoded += QChar(code);
                    i += 3;
                    continue;
                }
            }
            decoded += mp.at(i);
        }
        points << decoded;
    }
    points.removeDuplicates();
    return points;
}

// Em qual volume montado (ponto de montagem mais específico) está este caminho?
QString volumeOf(const QStringList &mounts, const QString &path)
{
    QString best = QStringLiteral("/");
    for (const QString &m : mounts) {
        const bool inside = (m == QLatin1String("/")) || path == m
                            || path.startsWith(m + QLatin1Char('/'));
        if (inside && m.size() > best.size())
            best = m;
    }
    return best;
}

// Qual lixeira (raiz que contém files/ e info/) guarda este caminho?
QString rootOfPath(const QStringList &roots, const QString &cleanPath)
{
    for (const QString &root : roots)
        if (cleanPath == root + QStringLiteral("/files")
            || cleanPath.startsWith(root + QStringLiteral("/files/")))
            return root;
    return {};
}

// Em lixeiras de discos externos, o "Path=" é relativo à raiz do disco.
QString topdirOf(const QString &root)
{
    const QFileInfo fi(root);
    if (fi.fileName().startsWith(QLatin1String(".Trash-")))
        return fi.absolutePath();                       // <disco>/.Trash-UID
    const QFileInfo parent(fi.absolutePath());
    if (parent.fileName() == QLatin1String(".Trash"))
        return parent.absolutePath();                   // <disco>/.Trash/UID
    return QStringLiteral("/");                         // lixeira do computador
}

// ---------- Arquivos compactados ----------

const QStringList &archiveSuffixes()
{
    static const QStringList list{
        QStringLiteral(".tar.gz"), QStringLiteral(".tar.bz2"), QStringLiteral(".tar.xz"),
        QStringLiteral(".tar.zst"), QStringLiteral(".tar.lz"), QStringLiteral(".tgz"),
        QStringLiteral(".tbz2"), QStringLiteral(".tbz"), QStringLiteral(".txz"),
        QStringLiteral(".tzst"), QStringLiteral(".zip"), QStringLiteral(".tar"),
        QStringLiteral(".7z"), QStringLiteral(".rar"), QStringLiteral(".iso")};
    return list;
}

QString findTool(const QStringList &names)
{
    for (const QString &n : names) {
        const QString p = QStandardPaths::findExecutable(n);
        if (!p.isEmpty())
            return p;
    }
    return {};
}

// Roda um programa em segundo plano esperando terminar; dá para cancelar (mata o programa).
// Devolve o código de saída, ou -1 (não rodou / falhou) / -2 (cancelado).
int runTool(const QString &program, const QStringList &args, const QString &workDir,
            const std::atomic<bool> &cancel, QString *errorText)
{
    QProcess pr;
    if (!workDir.isEmpty())
        pr.setWorkingDirectory(workDir);
    pr.setStandardOutputFile(QProcess::nullDevice());
    pr.start(program, args);
    if (!pr.waitForStarted(5000)) {
        if (errorText) *errorText = pr.errorString();
        return -1;
    }
    while (!pr.waitForFinished(100)) {
        if (pr.state() == QProcess::NotRunning)
            break;
        if (cancel.load()) {
            pr.kill();
            pr.waitForFinished(3000);
            return -2;
        }
    }
    if (errorText)
        *errorText = QString::fromLocal8Bit(pr.readAllStandardError()).trimmed();
    return pr.exitStatus() == QProcess::NormalExit ? pr.exitCode() : -1;
}

// Programa + argumentos para extrair; lista vazia = nenhum programa disponível
QStringList extractCommand(const QString &archive, const QString &target)
{
    const QString lower = archive.toLower();
    if (const QString bsd = findTool({QStringLiteral("bsdtar")}); !bsd.isEmpty())
        return {bsd, QStringLiteral("-x"), QStringLiteral("-f"), archive, QStringLiteral("-C"), target};

    if (const QString sz = findTool({QStringLiteral("7zz"), QStringLiteral("7z"), QStringLiteral("7za")}); !sz.isEmpty())
        return {sz, QStringLiteral("x"), QStringLiteral("-y"), QStringLiteral("-o") + target, archive};

    if (lower.endsWith(QLatin1String(".zip"))) {
        if (const QString uz = findTool({QStringLiteral("unzip")}); !uz.isEmpty())
            return {uz, QStringLiteral("-q"), QStringLiteral("-o"), archive, QStringLiteral("-d"), target};
    }
    if (const QString tar = findTool({QStringLiteral("tar")}); !tar.isEmpty() && !lower.endsWith(QLatin1String(".zip"))
        && !lower.endsWith(QLatin1String(".7z")) && !lower.endsWith(QLatin1String(".rar")))
        return {tar, QStringLiteral("-xf"), archive, QStringLiteral("-C"), target};
    return {};
}

// Programa + argumentos para criar um .zip com os itens (dentro da pasta workDir)
QStringList compressCommand(const QString &out, const QStringList &names)
{
    if (const QString bsd = findTool({QStringLiteral("bsdtar")}); !bsd.isEmpty())
        return QStringList{bsd, QStringLiteral("--format"), QStringLiteral("zip"),
                           QStringLiteral("-cf"), out} + names;
    if (const QString zip = findTool({QStringLiteral("zip")}); !zip.isEmpty())
        return QStringList{zip, QStringLiteral("-r"), QStringLiteral("-q"), out} + names;
    if (const QString sz = findTool({QStringLiteral("7zz"), QStringLiteral("7z"), QStringLiteral("7za")}); !sz.isEmpty())
        return QStringList{sz, QStringLiteral("a"), QStringLiteral("-tzip"), out} + names;
    return {};
}

// Se o PZip estiver instalado E for o aplicativo padrão do usuário para este tipo de arquivo,
// devolve o caminho do programa; senão vazio (o Fine usa então o próprio motor).
QString pzipFor(const QString &path)
{
    const QString pzip = QStandardPaths::findExecutable(QStringLiteral("pzip"));
    if (pzip.isEmpty())
        return {};
    const QString mime = QMimeDatabase().mimeTypeForFile(path).name();
    const QString id = Apps::defaultAppId(mime);
    return (id == QLatin1String("pzip.desktop") || id == QLatin1String("org.perspicioos.pzip.desktop")) ? pzip : QString();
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

QStringList FileOperations::trashRoots()
{
    QStringList roots{QFileInfo(trashFilesDir()).absolutePath()};

    // Discos externos guardam a própria lixeira: <disco>/.Trash-UID (ou .Trash/UID)
    const QString uid = QString::number(::getuid());
    const QStringList mounts = readMountPoints(true);
    for (const QString &mountPoint : mounts) {
        const QDir top(mountPoint);
        QStringList candidates{top.filePath(QStringLiteral(".Trash-") + uid)};
        const QFileInfo dotTrash(top.filePath(QStringLiteral(".Trash")));
        if (dotTrash.isDir() && !dotTrash.isSymLink())
            candidates << dotTrash.absoluteFilePath() + QLatin1Char('/') + uid;
        for (const QString &c : std::as_const(candidates))
            if (QFileInfo(c + QStringLiteral("/files")).isDir())
                roots << QDir::cleanPath(c);
    }
    roots.removeDuplicates();
    return roots;
}

QStringList FileOperations::trashFilesDirs()
{
    QStringList dirs;
    for (const QString &root : trashRoots())
        dirs << root + QStringLiteral("/files");
    return dirs;
}

bool FileOperations::isInTrash(const QString &path) const
{
    return !rootOfPath(trashRoots(), QDir::cleanPath(path)).isEmpty();
}

void FileOperations::moveTo(const QStringList &paths, const QString &destDir)
{
    if (paths.isEmpty())
        return;
    m_clearClipboardAfter = false;
    startJob(Kind::Move, paths, destDir);
}

void FileOperations::copyTo(const QStringList &paths, const QString &destDir)
{
    if (paths.isEmpty())
        return;
    m_clearClipboardAfter = false;
    startJob(Kind::Copy, paths, destDir);
}

bool FileOperations::sameDevice(const QStringList &paths, const QString &destDir) const
{
    // Compara volumes montados (não o número do dispositivo): em sistemas live/overlay o
    // st_dev varia de pasta para pasta, mesmo estando tudo no mesmo disco.
    const QStringList mounts = readMountPoints(false);
    const auto canonical = [](const QString &p) {
        const QString c = QFileInfo(p).canonicalFilePath();
        return c.isEmpty() ? QDir::cleanPath(p) : c;
    };

    const QString dest = volumeOf(mounts, canonical(destDir));
    for (const QString &p : paths) {
        const QString parent = canonical(QFileInfo(p).absolutePath());
        if (volumeOf(mounts, parent) != dest)
            return false;
    }
    return true;
}

QStringList FileOperations::pathsFromUrls(const QVariantList &urls) const
{
    QStringList out;
    for (const QVariant &v : urls) {
        const QUrl u = v.toUrl();
        if (u.isLocalFile())
            out << u.toLocalFile();
    }
    return out;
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
    QFileInfoList list;
    for (const QString &dir : trashFilesDirs())
        list += QDir(dir).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot
                                        | QDir::Hidden | QDir::System);
    if (list.isEmpty()) {
        emit errorOccurred(tr("A lixeira já está vazia."));
        return;
    }
    QStringList paths;
    for (const QFileInfo &fi : list)
        paths << fi.absoluteFilePath();
    startJob(Kind::EmptyTrash, paths, QString());
}

QString FileOperations::archiveBaseName(const QString &fileName)
{
    const QString lower = fileName.toLower();
    for (const QString &suffix : archiveSuffixes()) {
        if (lower.endsWith(suffix) && fileName.size() > suffix.size())
            return fileName.left(fileName.size() - suffix.size());
    }
    return QFileInfo(fileName).completeBaseName();
}

bool FileOperations::isArchive(const QString &path) const
{
    const QFileInfo fi(path);
    if (!fi.isFile())
        return false;
    const QString lower = fi.fileName().toLower();
    for (const QString &suffix : archiveSuffixes())
        if (lower.endsWith(suffix))
            return true;
    return false;
}

bool FileOperations::canExtract() const
{
    return !extractCommand(QStringLiteral("x.zip"), QStringLiteral("/tmp")).isEmpty();
}

void FileOperations::extract(const QString &archive, const QString &destDir)
{
    if (!isArchive(archive))
        return;
    // Com o PZip como aplicativo padrão para este tipo, ele faz a extração (senhas, RAR, 7Z…),
    // numa janela própria. O Fine só acompanha a pasta, que se atualiza sozinha.
    if (const QString pzip = pzipFor(archive); !pzip.isEmpty()) {
        const bool here = QFileInfo(archive).absolutePath() == QDir::cleanPath(destDir);
        const QStringList args = here ? QStringList{QStringLiteral("--gui"), QStringLiteral("--extract-here"), archive}
                                      : QStringList{QStringLiteral("--gui"), QStringLiteral("--extract-to"), destDir, archive};
        if (QProcess::startDetached(pzip, args, destDir))
            return;
        // não abriu: segue com o motor do Fine
    }
    if (extractCommand(archive, destDir).isEmpty()) {
        emit errorOccurred(tr("Falta um programa para extrair. Instale o pacote «libarchive-tools»."));
        return;
    }
    startJob(Kind::Extract, {archive}, destDir);
}

void FileOperations::compress(const QStringList &paths)
{
    if (paths.isEmpty())
        return;
    if (const QString pzip = pzipFor(QStringLiteral("x.zip")); !pzip.isEmpty()) {
        const QString dir = QFileInfo(paths.first()).absolutePath();
        const QString base = paths.size() == 1 ? QFileInfo(paths.first()).completeBaseName() : tr("Arquivos");
        const QString out = uniquePath(dir, (base.isEmpty() ? QFileInfo(paths.first()).fileName() : base) + QStringLiteral(".zip"), false);
        QStringList args{QStringLiteral("--gui"), QStringLiteral("--compress"), out};
        args += paths;
        if (QProcess::startDetached(pzip, args, dir))
            return;
        // não abriu: segue com o motor do Fine
    }
    if (compressCommand(QStringLiteral("x.zip"), {QStringLiteral("x")}).isEmpty()) {
        emit errorOccurred(tr("Falta um programa para compactar. Instale o pacote «zip»."));
        return;
    }
    startJob(Kind::Compress, paths, QFileInfo(paths.first()).absolutePath());
}

QString FileOperations::createFile(const QString &dir, const QString &kind)
{
    struct Type { const char *kind; QString name; const char *templ; };
    const Type types[] = {
        {"txt",  tr("Novo documento de texto.txt"), nullptr},
        {"md",   tr("Nova nota.md"),                nullptr},
        {"odt",  tr("Novo documento.odt"),          ":/templates/blank.odt"},
        {"ods",  tr("Nova planilha.ods"),           ":/templates/blank.ods"},
        {"odp",  tr("Nova apresentação.odp"),       ":/templates/blank.odp"},
        {"docx", tr("Novo documento do Word.docx"), ":/templates/blank.docx"},
        {"xlsx", tr("Nova planilha do Excel.xlsx"), ":/templates/blank.xlsx"},
    };

    for (const Type &t : types) {
        if (kind != QLatin1String(t.kind))
            continue;

        const QString target = uniquePath(dir, t.name, false);
        bool ok = false;
        if (t.templ) {
            ok = QFile::copy(QString::fromLatin1(t.templ), target);
            if (ok)   // cópia de recurso nasce somente-leitura
                QFile::setPermissions(target, QFileDevice::ReadOwner | QFileDevice::WriteOwner
                                                  | QFileDevice::ReadGroup | QFileDevice::ReadOther);
        } else {
            QFile f(target);
            ok = f.open(QIODevice::WriteOnly | QIODevice::NewOnly);
        }
        if (!ok) {
            emit errorOccurred(tr("Não foi possível criar o arquivo aqui."));
            return {};
        }
        return target;
    }
    return {};
}

void FileOperations::cancel()
{
    m_cancel = true;
}

void FileOperations::resolveConflict(const QString &action, bool applyToAll)
{
    QMutexLocker lock(&m_mutex);
    if (action == QLatin1String("replace")) m_answer = Answer::Replace;
    else if (action == QLatin1String("keep")) m_answer = Answer::Keep;
    else if (action == QLatin1String("skip")) m_answer = Answer::Skip;
    else m_answer = Answer::Cancel;
    m_answerAll = applyToAll && m_answer != Answer::Cancel;
    m_cond.wakeAll();
}

// Chamado pela thread de trabalho: pergunta ao usuário e espera a resposta
FileOperations::Answer FileOperations::askConflict(const QString &name, const QString &destDir, bool isDir,
                                                   bool isExtract, bool canApplyAll)
{
    if (m_sticky != Answer::Pending)
        return m_sticky;

    QMutexLocker lock(&m_mutex);
    m_answer = Answer::Pending;
    m_answerAll = false;
    QMetaObject::invokeMethod(this, [this, name, destDir, isDir, isExtract, canApplyAll] {
        emit conflict(name, destDir, isDir, isExtract, canApplyAll);
    }, Qt::QueuedConnection);
    while (m_answer == Answer::Pending && !m_cancel.load())
        m_cond.wait(&m_mutex, 100);
    if (m_answer == Answer::Pending)
        return Answer::Cancel;
    if (m_answerAll)
        m_sticky = m_answer;
    return m_answer;
}

QVariantList FileOperations::listFolders(const QString &path) const
{
    QVariantList out;
    QDir dir(path);
    if (!dir.exists())
        return out;
    QFileInfoList list = dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable);
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(list.begin(), list.end(), [&](const QFileInfo &a, const QFileInfo &b) {
        return collator.compare(a.fileName(), b.fileName()) < 0;
    });
    for (const QFileInfo &fi : std::as_const(list))
        out.append(QVariantMap{{QStringLiteral("name"), fi.fileName()},
                               {QStringLiteral("path"), fi.absoluteFilePath()}});
    return out;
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
    case Kind::Extract: setStatusText(tr("Extraindo %1…").arg(what)); break;
    case Kind::Compress: setStatusText(tr("Compactando %1…").arg(what)); break;
    }
    m_kind = kind;

    m_cancel = false;
    m_sticky = Answer::Pending;
    m_busy = true;
    setProgress(0.0);
    emit busyChanged();

    m_thread = QThread::create([this, kind, sources, destDir] { runJob(kind, sources, destDir); });
    m_thread->start();
}

void FileOperations::runArchiveJob(Kind kind, const QStringList &sources, const QString &destDir)
{
    QStringList errors;
    QStringList created;

    // barra de progresso "indeterminada" (não dá para saber quanto falta)
    QMetaObject::invokeMethod(this, [this] { setProgress(-1.0); }, Qt::QueuedConnection);

    if (kind == Kind::Extract) {
        const QString archive = sources.first();
        const QString name = QFileInfo(archive).fileName();
        QString base = archiveBaseName(name);
        if (base.isEmpty())
            base = tr("Arquivos extraídos");
        QString target = QDir(destDir).filePath(base);
        bool merge = false;      // extrair por cima de uma pasta que já existe
        bool skip = false;
        if (taken(target)) {
            Answer a = Answer::Keep;
            if (QFileInfo(target).isDir())
                a = askConflict(base, destDir, true, true, false);
            if (a == Answer::Cancel) { m_cancel = true; skip = true; }
            else if (a == Answer::Skip) skip = true;
            else if (a == Answer::Replace && QFileInfo(target).isDir()) merge = true;
            else target = uniquePath(destDir, base, true);
        }

        if (skip) {
            // nada a fazer
        } else if (!merge && !QDir().mkpath(target)) {
            errors << tr("Não foi possível criar a pasta «%1».").arg(QFileInfo(target).fileName());
        } else {
            const QStringList cmd = extractCommand(archive, target);
            QString errText;
            const int code = cmd.isEmpty() ? -1
                : runTool(cmd.first(), cmd.mid(1), destDir, m_cancel, &errText);
            if (code == 0) {
                created << target;
            } else {
                if (!merge)
                    removeTreeForce(target);   // não deixa pasta pela metade
                if (code != -2)
                    errors << tr("Não foi possível extrair «%1». O arquivo pode estar danificado ou protegido por senha.").arg(name);
            }
        }
    } else {   // Compress
        QStringList names;
        for (const QString &p : sources)
            names << QFileInfo(p).fileName();

        QString base = names.size() == 1 ? QFileInfo(sources.first()).completeBaseName() : tr("Arquivos");
        if (base.isEmpty())
            base = names.first();
        const QString out = uniquePath(destDir, base + QStringLiteral(".zip"), false);

        const QStringList cmd = compressCommand(out, names);
        QString errText;
        const int code = cmd.isEmpty() ? -1 : runTool(cmd.first(), cmd.mid(1), destDir, m_cancel, &errText);
        if (code == 0) {
            created << out;
        } else {
            QFile::remove(out);
            if (code != -2)
                errors << tr("Não foi possível compactar os itens.");
        }
    }

    const bool cancelled = m_cancel.load();
    QMetaObject::invokeMethod(this, [this, errors, created, cancelled] {
        finishJob(errors, created, cancelled);
    }, Qt::QueuedConnection);
}

void FileOperations::runJob(Kind kind, QStringList sources, QString destDir)
{
    if (kind == Kind::Extract || kind == Kind::Compress) {
        runArchiveJob(kind, sources, destDir);
        return;
    }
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
    const QStringList roots = (kind == Kind::Restore || kind == Kind::Delete
                               || kind == Kind::EmptyTrash) ? trashRoots() : QStringList();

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
            const QString clean = QDir::cleanPath(src);
            const QString root = rootOfPath(roots, clean);
            if (root.isEmpty() || clean == root + QStringLiteral("/files")) {
                errors << tr("«%1» não está na lixeira.").arg(name);
                continue;
            }
            removeTreeForce(src);
            if (taken(src))
                errors << tr("Não foi possível excluir «%1».").arg(name);
            else if (fi.absolutePath() == root + QStringLiteral("/files"))
                QFile::remove(root + QStringLiteral("/info/") + name + QStringLiteral(".trashinfo"));
            p.done = i + 1;
            p.flush();
            continue;
        }

        if (kind == Kind::Restore) {
            const QString root = rootOfPath(roots, QDir::cleanPath(src));
            if (root.isEmpty() || fi.absolutePath() != root + QStringLiteral("/files")) {
                errors << tr("«%1» só pode ser restaurado a partir da raiz da lixeira.").arg(name);
                continue;
            }
            const QString infoFile = root + QStringLiteral("/info/") + name + QStringLiteral(".trashinfo");
            QString origin = readTrashOrigin(infoFile);
            if (!origin.isEmpty() && !origin.startsWith(QLatin1Char('/')))
                origin = QDir(topdirOf(root)).filePath(origin);   // caminho relativo ao disco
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

        QString target = QDir(destDir).filePath(name);
        QString backup;   // item antigo, guardado até o novo chegar inteiro
        if (taken(target)) {
            if (QDir::cleanPath(target) == QDir::cleanPath(absSrc)) {
                target = uniquePath(destDir, name, isDir);   // copiar na mesma pasta: "nome (2)"
            } else {
                const Answer a = askConflict(name, destDir, isDir, false, sources.size() - i > 1);
                if (a == Answer::Cancel) { m_cancel = true; break; }
                if (a == Answer::Skip) {
                    p.done += sizes.at(i);
                    p.flush();
                    continue;
                }
                if (a == Answer::Keep) {
                    target = uniquePath(destDir, name, isDir);
                } else {   // substituir
                    if (absSrc.startsWith(QDir::cleanPath(target) + QLatin1Char('/'))) {
                        errors << tr("Não é possível substituir «%1» por algo que está dentro dele.").arg(name);
                        continue;
                    }
                    backup = uniquePath(destDir, QLatin1Char('.') + name + QStringLiteral(".fine-antigo"), isDir);
                    if (!QDir().rename(target, backup)) {
                        errors << tr("Não foi possível substituir «%1».").arg(name);
                        continue;
                    }
                }
            }
        }
        const auto undoReplace = [&] {
            if (!backup.isEmpty()) {
                removeAny(target);
                QDir().rename(backup, target);
            }
        };

        if (kind == Kind::Move && QDir().rename(src, target)) {
            if (!backup.isEmpty())
                removeTreeForce(backup);
            p.done += sizes.at(i);
            p.flush();
            created << target;
            continue;
        }

        QString err;
        if (!copyTree(src, target, p, &err)) {
            removeAny(target);
            undoReplace();
            if (!p.cancelled)
                errors << tr("Não foi possível copiar «%1».").arg(name);
            if (p.cancelled)
                break;
            continue;
        }
        if (!backup.isEmpty())
            removeTreeForce(backup);

        if (kind == Kind::Move) {
            removeAny(src);
            if (QFileInfo(src).exists() || QFileInfo(src).isSymLink())
                errors << tr("«%1» foi copiado, mas o original não pôde ser removido.").arg(name);
        }
        created << target;
    }

    if (kind == Kind::EmptyTrash && errors.isEmpty() && !m_cancel.load()) {
        // Sobras de registros e cache de tamanhos
        for (const QString &root : roots) {
            const QStringList leftovers = QDir(root + QStringLiteral("/info")).entryList(QDir::Files | QDir::Hidden);
            for (const QString &f : leftovers)
                QFile::remove(root + QStringLiteral("/info/") + f);
            QFile::remove(root + QStringLiteral("/directorysizes"));
        }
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

    if (m_kind == Kind::Extract && errors.isEmpty() && !created.isEmpty())
        emit notice(tr("Extraído em «%1»").arg(QFileInfo(created.first()).fileName()));
    if (m_kind == Kind::Compress && errors.isEmpty() && !created.isEmpty())
        emit notice(tr("«%1» criado").arg(QFileInfo(created.first()).fileName()));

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
