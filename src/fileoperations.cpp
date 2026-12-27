#include "fileoperations.h"

#include "apps.h"
#include "safefiles.h"
#include "safetyerrors.h"
#include "trashstore.h"
#include <algorithm>
#include <limits>
#include <set>
#include <QHash>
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
#include <QSet>
#include <QStandardPaths>
#include <QTemporaryDir>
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
    return {};
}

std::string bytes(const QString &path) { return QFile::encodeName(path).toStdString(); }
QString pathText(const std::string &path) { return QFile::decodeName(QByteArray::fromStdString(path)); }

struct Progress {
    std::uint64_t total = 0, done = 0;
    QElapsedTimer timer;
    double lastReported = -1.0;
    std::function<void(double)> report;
    void flush() {
        if (done < total && timer.elapsed() < 80) return;
        const double value = total ? std::min(1.0, double(done) / double(total)) : 1.0;
        if (value == lastReported) return;
        timer.restart();
        lastReported = value;
        report(value);
    }
    void add(std::uint64_t n) { done += n; flush(); }
};

// Merge an already extracted, private directory without writing through a
// destination symlink. Conflicts are committed one item at a time.
void mergeExtracted(const QString &source, const QString &destination, const SafeFiles::Cancel &cancel)
{
    if (cancel.load()) throw SafeFiles::Cancelled();
    const auto destId = SafeFiles::identity(bytes(destination));
    const auto srcId = SafeFiles::identity(bytes(source));
    if (destId.exists && S_ISDIR(destId.status.st_mode) && S_ISDIR(srcId.status.st_mode)) {
        const auto files = QDir(source).entryInfoList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot);
        for (const auto &file : files)
            mergeExtracted(file.absoluteFilePath(), QDir(destination).filePath(file.fileName()), cancel);
    } else {
        SafeFiles::transfer(bytes(source), bytes(destination), true, destId, cancel);
    }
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
            const std::atomic<bool> &cancel)
{
    QProcess pr;
    if (!workDir.isEmpty())
        pr.setWorkingDirectory(workDir);
    pr.setStandardOutputFile(QProcess::nullDevice());
    // The UI reports localized errors; do not accumulate unbounded tool diagnostics.
    pr.setStandardErrorFile(QProcess::nullDevice());
    pr.start(program, args);
    if (!pr.waitForStarted(5000)) return -1;
    while (!pr.waitForFinished(100)) {
        if (pr.state() == QProcess::NotRunning)
            break;
        if (cancel.load()) {
            pr.kill();
            pr.waitForFinished(3000);
            return -2;
        }
    }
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
        return QStringList{zip, QStringLiteral("-r"), QStringLiteral("-y"), QStringLiteral("-q"), out} + names;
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
        cancel();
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
    if (m_busy) { emit errorOccurred(tr("Aguarde a operação atual terminar.")); return; }
    m_clearClipboardAfter = isCut;
    m_clipboardUrls = md->urls();
    startJob(isCut ? Kind::Move : Kind::Copy, paths, destDir);
}

void FileOperations::trash(const QStringList &paths)
{
    if (!paths.isEmpty())
        startJob(Kind::Trash, paths, QString());
}

QString FileOperations::trashFilesDir()
{
    const QString root = TrashStore::homeRoot();
    return root.isEmpty() ? QString() : root + QStringLiteral("/files");
}

QStringList FileOperations::trashRoots() { return TrashStore::roots(); }
QStringList FileOperations::trashFilesDirs()
{
    QStringList dirs;
    for (const QString &root : trashRoots()) dirs << root + QStringLiteral("/files");
    return dirs;
}
bool FileOperations::isInTrash(const QString &path) const { return TrashStore::contains(path); }

void FileOperations::moveTo(const QStringList &paths, const QString &destDir)
{
    if (paths.isEmpty())
        return;
    if (m_busy) { emit errorOccurred(tr("Aguarde a operação atual terminar.")); return; }
    m_clearClipboardAfter = false;
    startJob(Kind::Move, paths, destDir);
}

void FileOperations::copyTo(const QStringList &paths, const QString &destDir)
{
    if (paths.isEmpty())
        return;
    if (m_busy) { emit errorOccurred(tr("Aguarde a operação atual terminar.")); return; }
    m_clearClipboardAfter = false;
    startJob(Kind::Copy, paths, destDir);
}

bool FileOperations::sameDevice(const QStringList &paths, const QString &destDir) const
{
    // Compara volumes montados (não o número do dispositivo): em sistemas live/overlay o
    // st_dev varia de pasta para pasta, mesmo estando tudo no mesmo disco.
    const QStringList mounts = TrashStore::mountPoints(false);
    const auto canonical = [](const QString &p) {
        const QString c = QFileInfo(p).canonicalFilePath();
        return c.isEmpty() ? QDir::cleanPath(p) : c;
    };

    const QString dest = TrashStore::volumeOf(mounts, canonical(destDir));
    for (const QString &p : paths) {
        const QString parent = canonical(QFileInfo(p).absolutePath());
        if (TrashStore::volumeOf(mounts, parent) != dest)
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
        if (!out.isEmpty() && QProcess::startDetached(pzip, args, dir))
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
        if (target.isEmpty() || TrashStore::contains(dir)) {
            emit errorOccurred(tr("Não foi possível criar o arquivo aqui."));
            return {};
        }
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
    QMutexLocker lock(&m_mutex);
    m_cond.wakeAll();
}

void FileOperations::resolveSpecial(const QString &action)
{
    QMutexLocker lock(&m_mutex);
    if (!m_waitingSpecial) return;
    m_specialAnswer = action;
    m_cond.wakeAll();
}

bool FileOperations::askSpecial(const SafeFiles::SpecialFile &error)
{
    if (m_cancel.load()) return false;
    if (m_skipAllSpecial) return true;
    const auto path = pathText(error.detail());
    const auto type = SafetyErrors::specialType(error.mode());
    QMutexLocker lock(&m_mutex);
    m_waitingSpecial = true;
    m_specialAnswer.clear();
    QMetaObject::invokeMethod(this, [this, path, type] {
        if (!m_cancel.load()) emit specialFile(path, type);
    }, Qt::QueuedConnection);
    while (m_specialAnswer.isEmpty() && !m_cancel.load()) m_cond.wait(&m_mutex);
    m_waitingSpecial = false;
    if (m_cancel.load()) return false;
    m_skipAllSpecial = m_specialAnswer == QLatin1String("skipAll");
    return m_skipAllSpecial || m_specialAnswer == QLatin1String("skip");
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
    if (m_cancel.load() || m_answer == Answer::Pending)
        return Answer::Cancel;
    if (m_answerAll)
        m_sticky = m_answer;
    return m_answer;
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
    m_skipAllSpecial = false;
    m_busy = true;
    setProgress(0.0);
    emit busyChanged();

    m_thread = QThread::create([this, kind, sources, destDir] { runJob(kind, sources, destDir); });
    m_thread->start();
}

void FileOperations::runArchiveJob(Kind kind, const QStringList &sources, const QString &destDir)
{
    QStringList errors, created;
    QMetaObject::invokeMethod(this, [this] { setProgress(-1.0); }, Qt::QueuedConnection);
    try {
        const QString dest = pathText(SafeFiles::canonicalDirectory(bytes(destDir)));
        if (TrashStore::contains(dest)) throw SafeFiles::Error("destination is in trash");
        QTemporaryDir stage(QDir(dest).filePath(QStringLiteral(".fine-archive-XXXXXX")));
        if (!stage.isValid()) throw SafeFiles::Error("cannot create private archive staging directory");
        if (kind == Kind::Extract) {
            const QString archive = pathText(SafeFiles::canonicalEntry(bytes(sources.first())));
            const QString name = QFileInfo(archive).fileName();
            QString base = archiveBaseName(name);
            if (!SafeFiles::validName(bytes(base))) base = tr("Arquivos extraídos");
            QString target = QDir(dest).filePath(base);
            const auto original = SafeFiles::identity(bytes(target));
            bool merge = false, skip = false;
            if (original.exists) {
                Answer a = Answer::Keep;
                if (S_ISDIR(original.status.st_mode)) a = askConflict(base, dest, true, true, false);
                if (a == Answer::Cancel) throw SafeFiles::Cancelled();
                if (a == Answer::Skip) skip = true;
                else if (a == Answer::Replace && S_ISDIR(original.status.st_mode)) merge = true;
                else target = uniquePath(dest, base, true);
            }
            if (!skip) {
                const QString payload = stage.filePath(QStringLiteral("payload"));
                if (target.isEmpty() || !QDir().mkdir(payload)) throw SafeFiles::Error("cannot create extraction directory");
                const QStringList cmd = extractCommand(archive, payload);
                const int code = cmd.isEmpty() ? -1 : runTool(cmd.first(), cmd.mid(1), stage.path(), m_cancel);
                if (code == -2 || m_cancel.load()) throw SafeFiles::Cancelled();
                if (code != 0) throw SafeFiles::Error("archive extraction failed");
                SafeFiles::measure(bytes(payload), m_cancel);
                if (merge) {
                    if (!SafeFiles::sameObject(original, SafeFiles::identity(bytes(target))))
                        throw SafeFiles::Error("destination changed during extraction");
                    mergeExtracted(payload, target, m_cancel);
                } else {
                    SafeFiles::transfer(bytes(payload), bytes(target), true, {}, m_cancel);
                }
                created << target;
            }
        } else {
            QStringList names;
            for (const QString &p : sources) {
                const QString source = pathText(SafeFiles::canonicalEntry(bytes(p)));
                if (QFileInfo(source).absolutePath() != dest) throw SafeFiles::Error("sources are not in the same directory");
                SafeFiles::measure(bytes(source), m_cancel);
                names << QStringLiteral("./") + QFileInfo(source).fileName();
            }
            QString base = names.size() == 1 ? QFileInfo(sources.first()).completeBaseName() : tr("Arquivos");
            if (!SafeFiles::validName(bytes(base))) base = tr("Arquivos");
            const QString out = uniquePath(dest, base + QStringLiteral(".zip"), false);
            if (out.isEmpty()) throw SafeFiles::Error("no available archive name");
            const QString payload = stage.filePath(QStringLiteral("payload.zip"));
            const QStringList cmd = compressCommand(payload, names);
            const int code = cmd.isEmpty() ? -1 : runTool(cmd.first(), cmd.mid(1), dest, m_cancel);
            if (code == -2 || m_cancel.load()) throw SafeFiles::Cancelled();
            if (code != 0) throw SafeFiles::Error("archive compression failed");
            SafeFiles::transfer(bytes(payload), bytes(out), true, {}, m_cancel);
            created << out;
        }
    } catch (const SafeFiles::Cancelled &) {
        m_cancel = true;
    } catch (const std::exception &e) {
        errors << tr("Não foi possível concluir a operação: %1").arg(SafetyErrors::message(e));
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
    p.timer.start();
    p.report = [this](double v) {
        QMetaObject::invokeMethod(this, [this, v] { setProgress(v); }, Qt::QueuedConnection);
    };
    QStringList errors, created;
    int skipped = 0;
    QStringList skippedSpecials;
    auto special = [&](const SafeFiles::SpecialFile &error) {
        if (!askSpecial(error)) { m_cancel = true; return false; }
        ++skipped;
        skippedSpecials << SafetyErrors::message(error);
        return true;
    };
    const auto finish = [&] {
        const bool cancelled = m_cancel.load();
        QMetaObject::invokeMethod(this, [this, errors, created, cancelled, skipped, skippedSpecials] {
            finishJob(errors, created, cancelled, skipped, skippedSpecials);
        }, Qt::QueuedConnection);
    };
    const auto reportError = [&](const QString &src, const std::exception &e) {
        errors << tr("Não foi possível concluir «%1»: %2").arg(QFileInfo(src).fileName(),
                                                                 SafetyErrors::message(e));
    };
    const bool transfer = kind == Kind::Copy || kind == Kind::Move;
    const bool sized = transfer || kind == Kind::Restore;
    struct Item { QString source; std::uint64_t size = 0; bool itemProgress = false; };
    std::set<std::string> selected;
    QHash<QString, bool> sameParents;
    QList<Item> items;
    try {
        if (transfer) {
            destDir = pathText(SafeFiles::canonicalDirectory(bytes(destDir)));
            if (TrashStore::contains(destDir)) throw SafeFiles::Error("destination is in trash");
        }

        // Resolve the parent but never dereference the last component (a
        // symlink is an item). Reject overlapping selections in either order.
        for (const QString &original : std::as_const(sources)) {
            if (m_cancel.load()) throw SafeFiles::Cancelled();
            try {
                const QString src = pathText(SafeFiles::canonicalEntry(bytes(original)));
                if ((kind == Kind::Delete || kind == Kind::EmptyTrash || kind == Kind::Restore)
                    && src != original) throw SafeFiles::Error("unsafe trash path");
                const auto id = SafeFiles::identity(bytes(src));
                if (!id.exists) throw SafeFiles::Error("source no longer exists");
                if (transfer && TrashStore::contains(src)) throw SafeFiles::Error("use Restore");
                const auto encoded = bytes(src);
                if (selected.count(encoded)) continue;
                const auto child = selected.lower_bound(encoded + "/");
                if (child != selected.end() && SafeFiles::within(*child, encoded))
                    throw SafeFiles::Error("overlapping source selection");
                for (auto slash = encoded.find('/', 1); slash != std::string::npos;
                     slash = encoded.find('/', slash + 1)) {
                    if (selected.count(encoded.substr(0, slash)))
                        throw SafeFiles::Error("overlapping source selection");
                }
                bool fastMove = false;
                if (kind == Kind::Move) {
                    const auto parent = QFileInfo(src).absolutePath();
                    if (!sameParents.contains(parent))
                        sameParents.insert(parent, SafeFiles::sameMount(bytes(parent), bytes(destDir)));
                    // This is a progress optimization, not a safety decision.
                    // transfer() independently validates the paths, mount,
                    // complete source tree, conflicts and atomic rename.
                    fastMove = sameParents.value(parent)
                        && !SafeFiles::identity(bytes(QDir(destDir).filePath(QFileInfo(src).fileName()))).exists;
                }
                const auto size = sized && !fastMove ? SafeFiles::measure(encoded, m_cancel, kind == Kind::Copy) : 1;
                if (size > std::numeric_limits<std::uint64_t>::max() - p.total)
                    throw SafeFiles::Error("size overflow");
                items << Item{src, size, fastMove};
                selected.insert(encoded);
                p.total += size;
            } catch (const SafeFiles::Cancelled &) { throw; }
            catch (const std::exception &e) { reportError(original, e); }
        }
        // Mixed/conflict/cross-volume jobs retain the byte-based progress
        // used by teste2; only wholly fast same-mount jobs use item units.
        if (kind == Kind::Move && std::any_of(items.cbegin(), items.cend(),
                [](const Item &i) { return !i.itemProgress; })) {
            for (auto it = items.begin(); it != items.end();) {
                if (!it->itemProgress) { ++it; continue; }
                try {
                    const auto size = SafeFiles::measure(bytes(it->source), m_cancel);
                    if (size > std::numeric_limits<std::uint64_t>::max() - (p.total - 1))
                        throw SafeFiles::Error("size overflow");
                    p.total = p.total - 1 + size;
                    it->size = size;
                    it->itemProgress = false;
                    ++it;
                } catch (const SafeFiles::Cancelled &) { throw; }
                catch (const std::exception &e) {
                    reportError(it->source, e);
                    --p.total;
                    it = items.erase(it);
                }
            }
        }
        if (m_cancel.load()) throw SafeFiles::Cancelled();
    } catch (const SafeFiles::Cancelled &) { finish(); return; }
    catch (const std::exception &e) { reportError(destDir, e); finish(); return; }

    for (qsizetype i = 0; i < items.size(); ++i) {
        if (m_cancel.load()) break;
        const auto &item = items.at(i);
        const QString &src = item.source;
        const auto before = p.done;
        try {
            const QFileInfo fi(src);
            const QString name = fi.fileName();
            const bool isDir = fi.isDir() && !fi.isSymLink();
            if (kind == Kind::Trash) {
                TrashStore::put(src, m_cancel);
            } else if (kind == Kind::Delete || kind == Kind::EmptyTrash) {
                // The preflight rejected any redirected spelling. Check
                // the current trash root again before permanent removal.
                const QString root = TrashStore::memberRoot(src, false);
                if (root.isEmpty()) throw SafeFiles::Error("not a safe trash member");
                const bool top = TrashStore::memberRoot(src, true) == root;
                SafeFiles::remove(bytes(src), m_cancel, true);
                if (top) TrashStore::removeRecord(root, name);
            } else if (kind == Kind::Restore) {
                const QString root = TrashStore::memberRoot(src, true);
                if (root.isEmpty()) throw SafeFiles::Error("restore requires a safe top-level trash item");
                const QString origin = TrashStore::restoreOrigin(root, name);
                const QFileInfo of(origin);
                SafeFiles::ensureDirectories(bytes(of.absolutePath()));
                const QString target = uniquePath(of.absolutePath(), of.fileName(), isDir);
                if (target.isEmpty()) throw SafeFiles::Error("no available destination name");
                SafeFiles::transfer(bytes(src), bytes(target), true, {}, m_cancel,
                                    [&](std::uint64_t n) { p.add(n); });
                TrashStore::removeRecord(root, name);
                created << target;
            } else {
                if (kind == Kind::Move && fi.absolutePath() == destDir) {
                    p.done = before + item.size; p.flush(); continue;
                }
                if (kind == Kind::Copy) {
                    const auto id = SafeFiles::identity(bytes(src));
                    if (id.exists && !S_ISREG(id.status.st_mode) && !S_ISDIR(id.status.st_mode)
                        && !S_ISLNK(id.status.st_mode)) {
                        // Nothing will be read or written for the skipped item.
                        if (!special(SafeFiles::SpecialFile(bytes(src), id.status.st_mode))) throw SafeFiles::Cancelled();
                        p.done = before + item.size; p.flush(); continue;
                    }
                }
                QString target = QDir(destDir).filePath(name);
                auto expected = SafeFiles::identity(bytes(target));
                if (src == target) {
                    target = uniquePath(destDir, name, isDir);
                    expected = {};
                } else {
                    // Validate both ancestor directions before any conflict
                    // prompt, including paths that alias the source.
                    SafeFiles::validateTransfer(bytes(src), bytes(target), kind == Kind::Copy);
                    if (expected.exists) {
                        const Answer a = askConflict(name, destDir, isDir, false, items.size() - i > 1);
                        if (a == Answer::Cancel) throw SafeFiles::Cancelled();
                        if (a == Answer::Skip) { if (kind == Kind::Copy) ++skipped; p.done = before + item.size; p.flush(); continue; }
                        if (a == Answer::Keep) {
                            target = uniquePath(destDir, name, isDir);
                            expected = {};
                        }
                    }
                }
                if (target.isEmpty()) throw SafeFiles::Error("no available destination name");
                const auto result = SafeFiles::transfer(bytes(src), bytes(target), kind == Kind::Move, expected, m_cancel,
                                    [&](std::uint64_t n) { if (!item.itemProgress) p.add(n); },
                                    kind == Kind::Copy ? SafeFiles::SpecialHandler(special) : SafeFiles::SpecialHandler{});
                if (result.published) created << target;
            }
        } catch (const SafeFiles::Cancelled &) { m_cancel = true; break; }
        catch (const std::exception &e) { reportError(src, e); }
        p.done = before + item.size;
        p.flush();
    }
    // Never sweep all .trashinfo entries: another process may have reserved
    // one just before moving its file. Orphan records stay harmless.
    finish();
}

void FileOperations::finishJob(const QStringList &errors, const QStringList &created, bool cancelled, int skipped, const QStringList &skippedSpecials)
{
    if (m_thread) {
        m_thread->wait();
        delete m_thread;
        m_thread = nullptr;
    }

    m_busy = false;
    setProgress(0.0);
    emit busyChanged();

    const QMimeData *currentClipboard = QGuiApplication::clipboard()->mimeData();
    if (m_clearClipboardAfter && errors.isEmpty() && !cancelled && currentClipboard
        && currentClipboard->urls() == m_clipboardUrls
        && currentClipboard->data(QStringLiteral("application/x-kde-cutselection")).startsWith('1'))
        QGuiApplication::clipboard()->clear();
    m_clearClipboardAfter = false;
    m_clipboardUrls.clear();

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

    if (m_kind == Kind::Copy && (skipped || !errors.isEmpty() || cancelled)) {
        QString msg = tr("Cópia incompleta.");
        if (skipped) msg += QLatin1Char(' ') + tr("%1 item(ns) ignorado(s).").arg(skipped);
        if (!skippedSpecials.isEmpty()) msg += QLatin1Char('\n') + skippedSpecials.join(QLatin1Char('\n'));
        if (!errors.isEmpty()) msg += QLatin1Char('\n') + errors.join(QLatin1Char('\n'));
        if (cancelled) msg += QLatin1Char(' ') + tr("Operação cancelada.");
        emit errorOccurred(msg);
    } else if (!errors.isEmpty()) {
        QString msg = errors.join(QLatin1Char('\n'));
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
        || !SafeFiles::validName(bytes(name))) {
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
    try {
        if (TrashStore::contains(path) || TrashStore::contains(target))
            throw SafeFiles::Error("unsafe trash operation");
        SafeFiles::renameNew(bytes(path), bytes(target));
    } catch (const std::exception &e) {
        emit errorOccurred(tr("Não foi possível renomear «%1»: %2").arg(fi.fileName(), SafetyErrors::message(e)));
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
    if (!SafeFiles::validName(bytes(clean))) {
        emit errorOccurred(tr("Esse nome não é válido."));
        return {};
    }
    const QString target = uniquePath(dir, clean, true);
    if (target.isEmpty() || TrashStore::contains(dir) || !QDir().mkdir(target)) {
        emit errorOccurred(tr("Não foi possível criar a pasta aqui."));
        return {};
    }
    return target;
}
