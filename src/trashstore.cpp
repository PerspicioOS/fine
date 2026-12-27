#include "trashstore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <unistd.h>

namespace TrashStore {
namespace {
std::string bytes(const QString &path) { return QFile::encodeName(path).toStdString(); }
QString text(const std::string &path) { return QFile::decodeName(QByteArray::fromStdString(path)); }
[[noreturn]] void invalid(const char *message) { throw SafeFiles::Error(message); }
QString files(const QString &root) { return root + QStringLiteral("/files"); }
QString info(const QString &root) { return root + QStringLiteral("/info"); }

QString topdir(const QString &root)
{
    if (root == homeRoot()) return {};
    const QFileInfo fi(root);
    return fi.fileName().startsWith(QLatin1String(".Trash-"))
        ? fi.absolutePath() : QFileInfo(fi.absolutePath()).absolutePath();
}
QStringList candidates(const QString &mount)
{
#ifdef FINE_ISOLATED_TESTS
    // Unit tests must never create or migrate trash on the host's mounts.
    Q_UNUSED(mount);
    return {};
#else
    const QString uid = QString::number(::geteuid());
    QStringList result;
    const QString shared = QDir(mount).filePath(QStringLiteral(".Trash"));
    if (SafeFiles::stickyDirectory(bytes(shared)))
        result << QDir(shared).filePath(uid);
    result << QDir(mount).filePath(QStringLiteral(".Trash-") + uid);
    return result;
#endif
}
void initialize(const QString &root, bool createRoot = true)
{
    SafeFiles::initializeTrash(bytes(root), createRoot);
    if (!validRoot(root)) invalid("unsafe trash structure");
}

// Discover and migrate legacy roots without creating new roots on mounted
// volumes merely because the user opens the trash view.
bool existingRoot(const QString &root)
{
    if (validRoot(root)) return true;
    if (root.isEmpty()) return false;
    const QFileInfo entry(root);
    if (!entry.isDir() || entry.isSymLink()) return false;
    try { initialize(root, false); return true; }
    catch (...) { return false; }
}
bool safeOrigin(const QString &path)
{
    if (path.isEmpty() || path == QLatin1String("/") || path.contains(QChar(0))
        || path.endsWith(QLatin1Char('/'))) return false;
    const auto parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    return !parts.contains(QStringLiteral(".")) && !parts.contains(QStringLiteral(".."))
        && !parts.isEmpty();
}
int hexValue(char ch)
{
    if (ch >= '0' && ch <= '9') return ch - '0';
    if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
    return -1;
}
QString decodePath(const QByteArray &input)
{
    QByteArray raw;
    for (qsizetype i = 0; i < input.size(); ++i) {
        if (input[i] == '%') {
            if (i + 2 >= input.size()) invalid("invalid percent encoding");
            const int a = hexValue(input[++i]), b = hexValue(input[++i]);
            if (a < 0 || b < 0) invalid("invalid percent encoding");
            raw += char(a * 16 + b);
        } else {
            raw += input[i];
        }
    }
    if (raw.contains('\0')) invalid("invalid NUL in trash record");
    const QString path = QFile::decodeName(raw);
    if (QFile::encodeName(path) != raw) invalid("invalid file name encoding");
    return path;
}
} // namespace

QString homeRoot()
{
    const QString data = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation);
    if (data.isEmpty() || !QDir::isAbsolutePath(data)) return {};
    // XDG_DATA_HOME can legitimately be a symlink. Resolve the base, never
    // the Trash directory itself, whose ownership and mode are validated.
    const QString canonical = QFileInfo(data).canonicalFilePath();
    return QDir(canonical.isEmpty() ? data : canonical).filePath(QStringLiteral("Trash"));
}
bool initializeHome()
{
    try {
        const QString root = homeRoot();
        if (root.isEmpty()) return false;
        SafeFiles::ensureDirectories(bytes(QFileInfo(root).absolutePath()));
        initialize(root);
        return true;
    } catch (...) { return false; }
}
QStringList mountPoints(bool onlyDiskFs)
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

bool validRoot(const QString &root)
{
    return !root.isEmpty() && SafeFiles::privateDirectory(bytes(root))
        && SafeFiles::privateDirectory(bytes(files(root))) && SafeFiles::privateDirectory(bytes(info(root)))
        && SafeFiles::sameMount(bytes(root), bytes(files(root))) && SafeFiles::sameMount(bytes(root), bytes(info(root)));
}
QStringList roots()
{
    QStringList result;
    const QString home = homeRoot();
    if (existingRoot(home)) result << home;
    for (const QString &mount : mountPoints(true))
        for (const QString &root : candidates(mount))
            if (existingRoot(root)) result << root;
    result.removeDuplicates();
    return result;
}
bool contains(const QString &path)
{
    // UI classification also covers the virtual home trash even if its
    // directory could not be initialized; destructive actions use memberRoot.
    const auto clean = QDir::cleanPath(path);
    auto all = roots();
    if (!homeRoot().isEmpty()) all << homeRoot();
    for (const QString &root : all)
        if (SafeFiles::within(bytes(clean), bytes(files(root)))) return true;
    return false;
}
QString memberRoot(const QString &path, bool topOnly)
{
    for (const QString &root : roots())
        if (SafeFiles::trashMember(bytes(files(root)), bytes(path), topOnly))
            return root;
    return {};
}
QString infoPath(const QString &root, const QString &name)
{
    if (!validRoot(root) || !SafeFiles::validName(bytes(name))) invalid("unsafe trash record name");
    return QDir(info(root)).filePath(name + QStringLiteral(".trashinfo"));
}
QString restoreOrigin(const QString &root, const QString &name)
{
    const QByteArray record = QByteArray::fromStdString(
        SafeFiles::readPrivateFile(bytes(infoPath(root, name)), 65536));
    QString path;
    bool gotPath = false, gotDate = false;
    const auto lines = record.split('\n');
    if (lines.isEmpty() || lines.first().trimmed() != "[Trash Info]") invalid("invalid trashinfo header");
    for (qsizetype i = 1; i < lines.size(); ++i) {
        QByteArray line = lines.at(i);
        if (line.endsWith('\r')) line.chop(1);
        if (line.startsWith("Path=") && !gotPath) {
            gotPath = true;
            path = decodePath(line.mid(5));
        } else if (line.startsWith("DeletionDate=") && !gotDate) {
            gotDate = true;
            if (!QDateTime::fromString(QString::fromLatin1(line.mid(13)),
                                      QStringLiteral("yyyy-MM-ddTHH:mm:ss")).isValid())
                invalid("invalid trashinfo date");
        }
    }
    if (!gotPath || !gotDate || !safeOrigin(path)) invalid("missing or invalid trashinfo fields");
    const QString mount = topdir(root);
    if (mount.isEmpty()) {
        if (!QDir::isAbsolutePath(path)) path = QDir(QFileInfo(root).absolutePath()).filePath(path);
    } else {
        // Standards allow an absolute path in a topdir trash too, but it
        // must still refer to that same mounted volume.
        if (!QDir::isAbsolutePath(path)) path = QDir(mount).filePath(path);
        if (!SafeFiles::within(bytes(QDir::cleanPath(path)), bytes(mount))
            || QDir::cleanPath(path) == mount
            || volumeOf(mountPoints(false), QDir::cleanPath(path)) != mount)
            invalid("trash origin outside its volume");
    }
    path = QDir::cleanPath(path);
    auto all = roots();
    if (!homeRoot().isEmpty()) all << homeRoot();
    for (const QString &trash : all)
        if (SafeFiles::within(bytes(path), bytes(trash)) || SafeFiles::within(bytes(trash), bytes(path)))
            invalid("trash origin overlaps trash storage");
    return path;
}
void put(const QString &source, const SafeFiles::Cancel &cancel)
{
    if (cancel.load()) throw SafeFiles::Cancelled();
    const QString src = text(SafeFiles::canonicalEntry(bytes(source)));
    const QString home = homeRoot();
    if (home.isEmpty()) invalid("invalid XDG data directory");
    auto all = roots(); all << home;
    for (const QString &root : all)
        if (SafeFiles::within(bytes(src), bytes(root)) || SafeFiles::within(bytes(root), bytes(src)))
            invalid("source overlaps trash storage");
    const QStringList mounts = mountPoints(false);
    const QString mount = volumeOf(mounts, QFileInfo(src).absolutePath());
    QString root;
    bool relative = false;
    if (initializeHome() && mount == volumeOf(mounts, home)) {
        root = home;
    } else {
        for (const QString &candidate : candidates(mount)) {
            if (SafeFiles::within(bytes(src), bytes(candidate)) || SafeFiles::within(bytes(candidate), bytes(src)))
                invalid("source overlaps trash storage");
            try { initialize(candidate); root = candidate; relative = true; break; }
            catch (...) {}
        }
    }
    if (root.isEmpty()) invalid("no secure trash on source volume");
    // Do not move mount points or trees containing other mounts/special files.
    SafeFiles::measure(bytes(src), cancel);
    QString name = QFileInfo(src).fileName();
    // Leave space for the .trashinfo suffix and unique numeric suffix.
    while (QFile::encodeName(name).size() > 230) name.chop(1);
    if (name.isEmpty()) name = QStringLiteral("item");
    const QString original = relative ? QDir(mount).relativeFilePath(src) : src;
    const QByteArray record = "[Trash Info]\nPath=" + QFile::encodeName(original).toPercentEncoding(QByteArray("/"))
        + "\nDeletionDate=" + QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-ddTHH:mm:ss")).toLatin1() + "\n";
    for (int i = 1; i <= 10000; ++i) {
        if (cancel.load()) throw SafeFiles::Cancelled();
        const QString item = i == 1 ? name : name + QStringLiteral(".%1").arg(i);
        const QString destination = QDir(files(root)).filePath(item);
        const QString metadata = infoPath(root, item);
        if (SafeFiles::identity(bytes(destination)).exists || SafeFiles::identity(bytes(metadata)).exists) continue;
        // Reserve and sync the record before the atomic move, never erase an
        // existing record. An interruption may leave an orphan record, not
        // an unidentifiable trashed file.
        SafeFiles::writePrivateFile(bytes(metadata), record.toStdString());
        try {
            if (cancel.load()) throw SafeFiles::Cancelled();
            SafeFiles::renameNew(bytes(src), bytes(destination));
        } catch (...) {
            SafeFiles::unlinkRegular(bytes(metadata));
            throw;
        }
        return;
    }
    invalid("no unique trash name");
}
void removeRecord(const QString &root, const QString &name)
{
    SafeFiles::unlinkRegular(bytes(infoPath(root, name)));
}
} // namespace TrashStore
