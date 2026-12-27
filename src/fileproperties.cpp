#include "fileproperties.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QMimeDatabase>
#include <QSet>
#include <cerrno>
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <limits>
#include <memory>

namespace {
using Cancellation = std::atomic_bool;
struct Fd {
    int fd;
    explicit Fd(int value) : fd(value) {}
    ~Fd() { if (fd >= 0) ::close(fd); }
    Fd(const Fd &) = delete;
    Fd &operator=(const Fd &) = delete;
};
struct DirCloser { void operator()(DIR *dir) const { ::closedir(dir); } };
struct Total {
    quint64 bytes = 0;
    quint64 files = 0, skipped = 0;
    bool add(qint64 n) {
        if (n < 0 || quint64(n) > std::numeric_limits<quint64>::max() - bytes) {
            ++skipped; return false;
        }
        bytes += quint64(n); ++files; return true;
    }
};
bool same(const struct stat &a, const struct stat &b)
{
    return a.st_dev == b.st_dev && a.st_ino == b.st_ino && (a.st_mode & S_IFMT) == (b.st_mode & S_IFMT);
}
quint64 mountId(int fd, const char *name, int flags)
{
    struct statx sx{};
    if (::statx(fd, name, flags, STATX_MNT_ID, &sx) != 0 || !(sx.stx_mask & STATX_MNT_ID)) return 0;
    return sx.stx_mnt_id;
}
void measureDirectory(int fd, const struct stat &origin, quint64 mount, int depth,
                      const Cancellation &cancel, Total &total)
{
    if (cancel.load()) return;
    // Keep stack descriptors bounded, and refuse unknown or nested mounts
    // (including bind mounts), loops, and unreadable directories.
    if (depth >= 128 || !mount || mountId(fd, "", AT_EMPTY_PATH) != mount) { ++total.skipped; return; }
    const int duplicate = ::fcntl(fd, F_DUPFD_CLOEXEC, 0);
    if (duplicate < 0) { ++total.skipped; return; }
    std::unique_ptr<DIR, DirCloser> dir(::fdopendir(duplicate));
    if (!dir) { ::close(duplicate); ++total.skipped; return; }
    for (;;) {
        if (cancel.load()) return;
        errno = 0;
        auto *entry = ::readdir(dir.get());
        if (!entry) { if (errno) ++total.skipped; break; }
        const char *name = entry->d_name;
        if (qstrcmp(name, ".") == 0 || qstrcmp(name, "..") == 0) continue;
        struct stat st{};
        if (::fstatat(fd, name, &st, AT_SYMLINK_NOFOLLOW)) { ++total.skipped; continue; }
        if (S_ISLNK(st.st_mode)) continue; // never count link targets
        if (st.st_dev != origin.st_dev || mountId(fd, name, AT_SYMLINK_NOFOLLOW) != mount) {
            ++total.skipped; continue;
        }
        if (S_ISREG(st.st_mode)) { total.add(st.st_size); continue; }
        if (!S_ISDIR(st.st_mode)) continue; // sockets, FIFOs, device nodes: no file payload
        Fd child(::openat(fd, name, O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
        struct stat opened{};
        if (child.fd < 0 || ::fstat(child.fd, &opened) || !same(st, opened)) { ++total.skipped; continue; }
        measureDirectory(child.fd, origin, mount, depth+1, cancel, total);
    }
}
QString dateString(const timespec &stamp)
{
    return QLocale().toString(QDateTime::fromSecsSinceEpoch(stamp.tv_sec), QLocale::ShortFormat);
}
QString birthString(const QByteArray &path)
{
    struct statx st{};
    if (::statx(AT_FDCWD, path.constData(), AT_SYMLINK_NOFOLLOW, STATX_BTIME, &st) != 0 || !(st.stx_mask & STATX_BTIME))
        return QStringLiteral("—");
    return QLocale().toString(QDateTime::fromSecsSinceEpoch(st.stx_btime.tv_sec), QLocale::ShortFormat);
}
QString permissions(mode_t mode)
{
    QString result;
    const mode_t bits[]{S_IRUSR,S_IWUSR,S_IXUSR,S_IRGRP,S_IWGRP,S_IXGRP,S_IROTH,S_IWOTH,S_IXOTH};
    const char chars[] = "rwxrwxrwx";
    for (int i=0; i<9; ++i) result += QLatin1Char(mode & bits[i] ? chars[i] : '-');
    if (mode & S_ISUID) result[2] = QLatin1Char(mode & S_IXUSR ? 's' : 'S');
    if (mode & S_ISGID) result[5] = QLatin1Char(mode & S_IXGRP ? 's' : 'S');
    if (mode & S_ISVTX) result[8] = QLatin1Char(mode & S_IXOTH ? 't' : 'T');
    return result + QStringLiteral(" (%1)").arg(uint(mode & 07777), 4, 8, QLatin1Char('0'));
}
QString typeName(const QString &path, mode_t mode)
{
    if (S_ISDIR(mode)) return FileProperties::tr("Pasta");
    if (S_ISLNK(mode)) return FileProperties::tr("Link simbólico");
    if (S_ISFIFO(mode)) return FileProperties::tr("FIFO");
    if (S_ISSOCK(mode)) return FileProperties::tr("Socket Unix");
    if (S_ISCHR(mode)) return FileProperties::tr("Dispositivo de caracteres");
    if (S_ISBLK(mode)) return FileProperties::tr("Dispositivo de blocos");
    if (S_ISREG(mode)) {
        const auto mime = QMimeDatabase().mimeTypeForFile(path, QMimeDatabase::MatchExtension);
        const QString comment = mime.comment();
        return comment.isEmpty() ? FileProperties::tr("Arquivo") : comment;
    }
    return FileProperties::tr("Arquivo especial");
}
QString sizeString(const Total &total)
{
    const auto n = total.bytes;
    // Qt takes qint64 for formattedDataSize, so retain an exact unsigned
    // byte count for very large aggregate values.
    if (n > quint64(std::numeric_limits<qint64>::max()))
        return FileProperties::tr("%1 bytes").arg(QLocale().toString(n));
    return FileProperties::tr("%1 (%2 bytes)")
        .arg(QLocale().formattedDataSize(qint64(n)), QLocale().toString(n));
}
struct Target { QString path; struct stat st{}; };
}

FileProperties::FileProperties(QObject *parent) : QObject(parent)
{
    m_pool.setMaxThreadCount(1);
    m_pool.setExpiryTimeout(1500);
}
FileProperties::~FileProperties()
{
    if (m_cancel) m_cancel->store(true);
    m_pool.clear();
    m_pool.waitForDone();
}
void FileProperties::cancel()
{
    if (m_cancel) m_cancel->store(true);
    ++m_generation;
    m_pool.clear();
    if (m_loading) { m_loading = false; emit loadingChanged(); }
}
void FileProperties::publish(quint64 generation, QVariantMap details, bool finished)
{
    if (generation != m_generation) return;
    m_details = std::move(details);
    emit detailsChanged();
    if (finished && m_loading) { m_loading = false; emit loadingChanged(); }
}
void FileProperties::inspect(const QStringList &paths)
{
    cancel();
    if (paths.isEmpty()) return;
    m_details.clear(); emit detailsChanged();
    m_loading = true; emit loadingChanged();
    auto cancel = std::make_shared<Cancellation>(false);
    m_cancel = cancel;
    const quint64 generation = m_generation;
    m_pool.start([this, paths, cancel, generation] {
        QVariantMap info;
        const QString dash = QStringLiteral("—");
        const auto post = [this, generation](const QVariantMap &map, bool done) {
            QMetaObject::invokeMethod(this, [this, generation, map, done] { publish(generation, map, done); }, Qt::QueuedConnection);
        };
        QStringList cleanPaths;
        QSet<QString> seen;
        for (const QString &path : paths) {
            if (cancel->load()) return;
            const auto clean = QDir::cleanPath(path);
            if (QDir::isAbsolutePath(clean) && !clean.contains(QChar(0)) && !seen.contains(clean)) {
                seen.insert(clean); cleanPaths << clean;
            }
        }
        QList<Target> targets;
        Total total;
        for (const auto &path : std::as_const(cleanPaths)) {
            if (cancel->load()) return;
            Target target{path, {}};
            if (::lstat(QFile::encodeName(path).constData(), &target.st)) ++total.skipped;
            else targets << target;
        }
        if (cleanPaths.isEmpty() || targets.isEmpty()) {
            info["error"] = tr("Não foi possível ler as propriedades.");
            post(info, true); return;
        }
        const bool single = cleanPaths.size() == 1;
        info["name"] = single ? QFileInfo(cleanPaths.front()).fileName() : tr("%1 itens selecionados").arg(cleanPaths.size());
        if (single && info["name"].toString().isEmpty()) info["name"] = cleanPaths.front();
        info["location"] = QFileInfo(cleanPaths.front()).absolutePath();
        for (const auto &path : std::as_const(cleanPaths))
            if (QFileInfo(path).absolutePath() != info["location"].toString()) {
                info["location"] = tr("Locais diferentes"); break;
            }
        info["type"] = single ? typeName(targets.front().path, targets.front().st.st_mode) : tr("Vários itens");
        info["created"] = single ? birthString(QFile::encodeName(targets.front().path)) : dash;
        info["modified"] = single ? dateString(targets.front().st.st_mtim) : dash;
        info["accessed"] = single ? dateString(targets.front().st.st_atim) : dash;
        info["permissions"] = single ? permissions(targets.front().st.st_mode) : dash;
        bool folders = false;
        for (const auto &t : std::as_const(targets)) {
            if (S_ISDIR(t.st.st_mode)) folders = true;
            else if (S_ISREG(t.st.st_mode) || (single && S_ISLNK(t.st.st_mode))) total.add(t.st.st_size);
        }
        info["size"] = folders ? tr("Calculando…") : (total.files ? sizeString(total) : dash);
        info["bytes"] = QVariant::fromValue(total.bytes);
        info["partial"] = total.skipped > 0;
        info["skipped"] = QVariant::fromValue(total.skipped);
        if (!folders) { post(info, true); return; }
        post(info, false);
        for (const auto &target : std::as_const(targets)) {
            if (cancel->load()) return;
            if (!S_ISDIR(target.st.st_mode)) continue;
            const QByteArray path = QFile::encodeName(target.path);
            Fd fd(::open(path.constData(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC));
            struct stat actual{};
            if (fd.fd < 0 || ::fstat(fd.fd, &actual) || !same(target.st, actual)) { ++total.skipped; continue; }
            const auto mount = mountId(fd.fd, "", AT_EMPTY_PATH);
            measureDirectory(fd.fd, actual, mount, 0, *cancel, total);
        }
        if (cancel->load()) return;
        info["size"] = sizeString(total);
        info["bytes"] = QVariant::fromValue(total.bytes);
        info["partial"] = total.skipped > 0;
        info["skipped"] = QVariant::fromValue(total.skipped);
        post(info, true);
    });
}
