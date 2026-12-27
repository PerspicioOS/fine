#include "safefiles.h"

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <cstdlib>
#include <dirent.h>
#include <fcntl.h>
#include <filesystem>
#include <limits>
#include <memory>
#include <map>
#include <sys/random.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <vector>

namespace SafeFiles {
namespace {
namespace fs = std::filesystem;

[[noreturn]] void fail(const std::string &what, int error = errno)
{
    throw Error(what, error, std::strerror(error));
}
[[noreturn]] void invalid(const char *what) { throw Error(what); }
void checkCancel(const Cancel &cancel) { if (cancel.load()) throw Cancelled(); }

class Fd {
    int fd_;
public:
    explicit Fd(int fd = -1) : fd_(fd) {}
    ~Fd() { if (fd_ >= 0) ::close(fd_); }
    Fd(const Fd &) = delete;
    Fd &operator=(const Fd &) = delete;
    Fd(Fd &&other) noexcept : fd_(other.fd_) { other.fd_ = -1; }
    Fd &operator=(Fd &&other) noexcept {
        if (this != &other) { if (fd_ >= 0) ::close(fd_); fd_ = other.fd_; other.fd_ = -1; }
        return *this;
    }
    int get() const { return fd_; }
};
Fd checked(int fd, const char *what) { if (fd < 0) fail(what); return Fd(fd); }

void validateAbsolute(const std::string &path)
{
    if (path.empty() || path[0] != '/' || path.find('\0') != std::string::npos)
        invalid("invalid absolute path");
    for (const auto &part : fs::path(path))
        if (part == ".." || part == ".") invalid("invalid path component");
}

struct stat fdStat(int fd)
{
    struct stat st{};
    if (::fstat(fd, &st)) fail("fstat");
    return st;
}
Identity atStat(int fd, const std::string &name)
{
    Identity result;
    if (::fstatat(fd, name.c_str(), &result.status, AT_SYMLINK_NOFOLLOW) == 0)
        result.exists = true;
    else if (errno != ENOENT)
        fail("fstatat");
    return result;
}
bool same(const struct stat &a, const struct stat &b)
{
    return a.st_dev == b.st_dev && a.st_ino == b.st_ino && (a.st_mode & S_IFMT) == (b.st_mode & S_IFMT);
}
bool equalTime(const timespec &a, const timespec &b)
{
    return a.tv_sec == b.tv_sec && a.tv_nsec == b.tv_nsec;
}
bool unchanged(const struct stat &a, const struct stat &b)
{
    return same(a, b) && a.st_size == b.st_size && a.st_mode == b.st_mode
        && equalTime(a.st_mtim, b.st_mtim) && equalTime(a.st_ctim, b.st_ctim);
}

Fd openDirectory(const std::string &canonical)
{
    validateAbsolute(canonical);
    Fd fd = checked(::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC), "open root");
    for (const auto &part : fs::path(canonical).relative_path()) {
        if (part.empty()) continue;
        fd = checked(::openat(fd.get(), part.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC),
                     "open directory");
    }
    return fd;
}

struct Entry {
    std::string path, name;
    Fd parent;
    Identity id;
};
Entry entry(const std::string &path)
{
    const std::string clean = canonicalEntry(path);
    const fs::path p(clean);
    auto parent = openDirectory(p.parent_path().string());
    auto id = atStat(parent.get(), p.filename().string());
    return {clean, p.filename().string(), std::move(parent), id};
}
void requirePresent(const Entry &e)
{
    if (!e.id.exists) invalid("source no longer exists");
}
bool directory(const Identity &id) { return id.exists && S_ISDIR(id.status.st_mode); }
bool supported(const struct stat &st)
{
    return S_ISREG(st.st_mode) || S_ISDIR(st.st_mode) || S_ISLNK(st.st_mode);
}

// Mount IDs distinguish bind mounts too. Never descend into another mount
// when copying or deleting a tree; a mount root is not an ordinary item.
std::uint64_t mountId(int fd, const char *name, int flags)
{
    struct statx sx{};
    if (::statx(fd, name, flags, STATX_MNT_ID, &sx) || !(sx.stx_mask & STATX_MNT_ID))
        invalid("cannot verify mount boundary");
    return sx.stx_mnt_id;
}
std::uint64_t mountOf(int fd) { return mountId(fd, "", AT_EMPTY_PATH); }
void checkMount(int fd, const std::string &name, std::uint64_t mount)
{
    if (mountId(fd, name.c_str(), AT_SYMLINK_NOFOLLOW) != mount)
        invalid("operation crosses a mount point");
}

bool ancestor(int fd, const struct stat &object)
{
    Fd current = checked(::fcntl(fd, F_DUPFD_CLOEXEC, 0), "dup");
    for (;;) {
        const auto st = fdStat(current.get());
        if (same(st, object)) return true;
        Fd up = checked(::openat(current.get(), "..", O_RDONLY | O_DIRECTORY | O_CLOEXEC), "open parent");
        if (same(st, fdStat(up.get()))) return false;
        current = std::move(up);
    }
}
void validatePair(const Entry &src, const Entry &dst, bool allowSpecial = false)
{
    requirePresent(src);
    if (!allowSpecial && !supported(src.id.status)) throw SpecialFile(src.path, src.id.status.st_mode);
    if (sameObject(src.id, dst.id)) invalid("source and destination refer to the same object");
    if (directory(src.id) && (within(dst.path, src.path) || ancestor(dst.parent.get(), src.id.status)))
        invalid("destination is inside source");
    if (directory(dst.id) && (within(src.path, dst.path) || ancestor(src.parent.get(), dst.id.status)))
        invalid("replacement contains source");
    checkMount(src.parent.get(), src.name, mountOf(src.parent.get()));
    if (dst.id.exists) checkMount(dst.parent.get(), dst.name, mountOf(dst.parent.get()));
}
Fd openObject(int parent, const std::string &name, const struct stat &expected, int flags)
{
    auto fd = checked(::openat(parent, name.c_str(), flags | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK),
                      "open source");
    if (!same(expected, fdStat(fd.get()))) invalid("source changed");
    return fd;
}

struct DirCloser { void operator()(DIR *d) const { ::closedir(d); } };
template<class Visit>
void children(int fd, Visit visit)
{
    auto copy = checked(::openat(fd, ".", O_RDONLY | O_DIRECTORY | O_CLOEXEC), "open directory");
    const int raw = ::fcntl(copy.get(), F_DUPFD_CLOEXEC, 0);
    if (raw < 0) fail("dup directory");
    std::unique_ptr<DIR, DirCloser> dir(::fdopendir(raw));
    if (!dir) { ::close(raw); fail("fdopendir"); }
    for (;;) {
        errno = 0;
        const dirent *item = ::readdir(dir.get());
        if (!item) { if (errno) fail("readdir"); break; }
        std::string name(item->d_name);
        if (name != "." && name != "..") visit(name);
    }
}

std::uint64_t scan(int parent, const std::string &name, std::uint64_t mount,
                   const Cancel &cancel, const std::string &path, bool allowSpecial = false)
try {
    checkCancel(cancel);
    auto id = atStat(parent, name);
    if (!id.exists) invalid("source disappeared");
    checkMount(parent, name, mount);
    const auto &st = id.status;
    if (S_ISLNK(st.st_mode)) return 0;
    if (S_ISREG(st.st_mode)) return static_cast<std::uint64_t>(st.st_size);
    if (!S_ISDIR(st.st_mode)) {
        if (allowSpecial) return 0;
        throw SpecialFile(path, st.st_mode);
    }
    auto dir = openObject(parent, name, st, O_RDONLY | O_DIRECTORY);
    if (mountOf(dir.get()) != mount) invalid("mount changed");
    std::uint64_t total = 0;
    children(dir.get(), [&](const std::string &child) {
        const auto size = scan(dir.get(), child, mount, cancel, path + "/" + child, allowSpecial);
        if (size > std::numeric_limits<std::uint64_t>::max() - total) invalid("size overflow");
        total += size;
    });
    checkCancel(cancel);
    return total;
} catch (const SpecialFile &) { throw; }
  catch (const Error &e) { if (!e.path().empty()) throw; throw Error(e.key(), e.systemError(), e.detail(), path); }
void syncFd(int fd)
{
    if (::fsync(fd) && errno != EINVAL && errno != EOPNOTSUPP && errno != EROFS)
        fail("fsync");
}
void metadata(int fd, const struct stat &st)
{
    // Explicitly never propagate setuid/setgid bits to a new file.
    if (::fchmod(fd, st.st_mode & 01777) && errno != EOPNOTSUPP && errno != ENOSYS)
        fail("chmod");
    const timespec times[] = {st.st_atim, st.st_mtim};
    if (::futimens(fd, times) && errno != EOPNOTSUPP && errno != ENOSYS)
        fail("timestamps");
}
void writeAll(int fd, const char *data, std::size_t size)
{
    while (size) {
        const auto n = ::write(fd, data, size);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) fail("write", n == 0 ? EIO : errno);
        data += n; size -= static_cast<std::size_t>(n);
    }
}

struct Snapshot { std::string path; struct stat st; };
void copyNode(int from, const std::string &name, int to, const std::string &target,
              const std::string &relative, std::uint64_t mount, const Cancel &cancel,
              const Progress &report, std::vector<Snapshot> *snapshot,
              const std::string &root, const SpecialHandler &special, std::size_t &skipped)
{
    checkCancel(cancel);
    auto id = atStat(from, name);
    if (!id.exists) invalid("source disappeared");
    checkMount(from, name, mount);
    const auto &st = id.status;
    if (snapshot) snapshot->push_back({relative, st});

    if (S_ISLNK(st.st_mode)) {
        std::vector<char> link(256);
        ssize_t n;
        for (;;) {
            n = ::readlinkat(from, name.c_str(), link.data(), link.size());
            if (n < 0) fail("readlink");
            if (static_cast<std::size_t>(n) < link.size()) break;
            if (link.size() >= 1024 * 1024) invalid("link target too long");
            link.resize(link.size() * 2);
        }
        if (::symlinkat(std::string(link.data(), n).c_str(), to, target.c_str())) fail("symlink");
        const timespec times[] = {st.st_atim, st.st_mtim};
        if (::utimensat(to, target.c_str(), times, AT_SYMLINK_NOFOLLOW)
            && errno != EOPNOTSUPP && errno != ENOSYS && errno != EINVAL)
            fail("link timestamps");
    } else if (S_ISREG(st.st_mode)) {
        auto in = openObject(from, name, st, O_RDONLY);
        if (mountOf(in.get()) != mount) invalid("mount changed");
        auto out = checked(::openat(to, target.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC,
                                    0600), "create temporary file");
        std::vector<char> buffer(1024 * 1024);
        std::uint64_t count = 0;
        for (;;) {
            checkCancel(cancel);
            const auto n = ::read(in.get(), buffer.data(), buffer.size());
            if (n < 0 && errno == EINTR) continue;
            if (n < 0) fail("read");
            if (!n) break;
            count += static_cast<std::uint64_t>(n);
            if (count > static_cast<std::uint64_t>(st.st_size)) invalid("source grew during copy");
            writeAll(out.get(), buffer.data(), static_cast<std::size_t>(n));
            if (report) report(static_cast<std::uint64_t>(n));
        }
        if (count != static_cast<std::uint64_t>(st.st_size) || !unchanged(st, fdStat(in.get())))
            invalid("source changed during copy");
        metadata(out.get(), st);
        syncFd(out.get());
    } else if (S_ISDIR(st.st_mode)) {
        auto in = openObject(from, name, st, O_RDONLY | O_DIRECTORY);
        if (mountOf(in.get()) != mount) invalid("mount changed");
        if (::mkdirat(to, target.c_str(), 0700)) fail("create temporary directory");
        auto out = checked(::openat(to, target.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC),
                           "open temporary directory");
        children(in.get(), [&](const std::string &child) {
            copyNode(in.get(), child, out.get(), child, relative + "/" + child, mount, cancel, report, snapshot, root, special, skipped);
        });
        if (!unchanged(st, fdStat(in.get()))) invalid("source directory changed during copy");
        metadata(out.get(), st);
        syncFd(out.get());
    } else {
        const SpecialFile error(root + relative, st.st_mode);
        if (!special) throw error;
        if (!special(error)) throw Cancelled();
        ++skipped;
    }
    auto after = atStat(from, name);
    if (!after.exists || !unchanged(st, after.status)) invalid("source changed during copy");
    checkCancel(cancel);
}

void unlinkNode(int parent, const std::string &name, std::uint64_t mount,
                const Cancel &cancel, bool ownedTemporary = false)
{
    checkCancel(cancel);
    auto id = atStat(parent, name);
    if (!id.exists) return;
    checkMount(parent, name, mount);
    if (S_ISDIR(id.status.st_mode)) {
        // Only private staging data may be made writable for cleanup. Never
        // change permissions of an original file or follow a symlink.
        if (ownedTemporary && id.status.st_uid == ::geteuid() && (id.status.st_mode & 0700) != 0700) {
            auto handle = openObject(parent, name, id.status, O_PATH | O_DIRECTORY);
            if (::chmod(("/proc/self/fd/" + std::to_string(handle.get())).c_str(),
                        (id.status.st_mode & 0777) | 0700)) fail("temporary chmod");
        }
        auto dir = openObject(parent, name, id.status, O_RDONLY | O_DIRECTORY);
        if (mountOf(dir.get()) != mount) invalid("mount changed");
        children(dir.get(), [&](const std::string &child) {
            unlinkNode(dir.get(), child, mount, cancel, ownedTemporary);
        });
        if (!sameObject(id, atStat(parent, name))) invalid("directory changed during removal");
        if (::unlinkat(parent, name.c_str(), AT_REMOVEDIR)) fail("remove directory");
    } else {
        if (!sameObject(id, atStat(parent, name))) invalid("file changed during removal");
        if (::unlinkat(parent, name.c_str(), 0)) fail("remove file");
    }
}

int renameFlags(int from, const std::string &name, int to, const std::string &target, unsigned flags)
{
    return static_cast<int>(::syscall(SYS_renameat2, from, name.c_str(), to, target.c_str(), flags));
}
bool expectedMatches(const Identity &before, const Identity &now)
{
    return before.exists == now.exists && (!before.exists || unchanged(before.status, now.status));
}

std::string randomName()
{
    unsigned char bytes[12];
    ssize_t n;
    do { n = ::getrandom(bytes, sizeof bytes, 0); } while (n < 0 && errno == EINTR);
    if (n != sizeof bytes) fail("getrandom", n < 0 ? errno : EIO);
    static const char hex[] = "0123456789abcdef";
    std::string name = ".fine-transfer-";
    for (auto b : bytes) { name += hex[b >> 4]; name += hex[b & 15]; }
    return name;
}

class Stage {
    int parent_;
    std::uint64_t mount_;
    bool preserve_ = false;
public:
    std::string name;
    Fd fd;
    explicit Stage(int parent) : parent_(parent), mount_(mountOf(parent)) {
        for (;;) {
            name = randomName();
            if (::mkdirat(parent_, name.c_str(), 0700) == 0) break;
            if (errno != EEXIST) fail("stage mkdir");
        }
        fd = checked(::openat(parent_, name.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC),
                     "stage open");
    }
    Stage(const Stage &) = delete;
    void preserve() { preserve_ = true; }
    void cleanup() {
        const Cancel never{false};
        if (!same(fdStat(fd.get()), atStat(parent_, name).status)) invalid("staging directory changed");
        unlinkNode(parent_, name, mount_, never, true);
        syncFd(parent_);
        preserve_ = true;
    }
    ~Stage() {
        if (!preserve_) { try { cleanup(); } catch (...) {} }
    }
};

void verifySnapshot(const Entry &src, const std::vector<Snapshot> &snapshot, const Cancel &cancel)
{
    // Every directory's mtime/ctime detects additions/removals. Paths are
    // opened component-by-component without following intermediate links.
    for (const auto &item : snapshot) {
        checkCancel(cancel);
        const auto path = src.path + item.path;
        const fs::path p(path);
        const auto parent = openDirectory(p.parent_path().string());
        const auto id = atStat(parent.get(), p.filename().string());
        if (!id.exists || !unchanged(item.st, id.status)) invalid("source changed; original retained");
    }
}
} // namespace

bool validName(const std::string &name)
{
    return !name.empty() && name != "." && name != ".."
        && name.find('/') == std::string::npos && name.find('\0') == std::string::npos;
}
std::string canonicalDirectory(const std::string &path)
{
    validateAbsolute(path);
    std::unique_ptr<char, decltype(&::free)> real(::realpath(path.c_str(), nullptr), &::free);
    if (!real) fail("resolve directory");
    const std::string result(real.get());
    openDirectory(result);
    return result;
}
std::string canonicalEntry(const std::string &path)
{
    validateAbsolute(path);
    const fs::path p(path);
    if (!validName(p.filename().string())) invalid("invalid item name");
    return (fs::path(canonicalDirectory(p.parent_path().string())) / p.filename()).string();
}
Identity identity(const std::string &path) { return entry(path).id; }
bool sameObject(const Identity &a, const Identity &b)
{
    return a.exists && b.exists && same(a.status, b.status);
}
bool within(const std::string &path, const std::string &dir)
{
    return path == dir || (dir == "/" && !path.empty() && path[0] == '/')
        || (path.size() > dir.size() && path.compare(0, dir.size(), dir) == 0 && path[dir.size()] == '/');
}
std::uint64_t measure(const std::string &source, const Cancel &cancel, bool allowSpecial)
{
    checkCancel(cancel);
    auto src = entry(source);
    requirePresent(src);
    return scan(src.parent.get(), src.name, mountOf(src.parent.get()), cancel, src.path, allowSpecial);
}
void validateTransfer(const std::string &source, const std::string &target, bool allowSpecial)
{
    auto src = entry(source), dst = entry(target);
    validatePair(src, dst, allowSpecial);
}
void renameNew(const std::string &source, const std::string &target)
{
    auto src = entry(source), dst = entry(target);
    validatePair(src, dst);
    if (dst.id.exists) invalid("destination already exists");
    if (renameFlags(src.parent.get(), src.name, dst.parent.get(), dst.name, RENAME_NOREPLACE))
        fail("rename");
    // The rename succeeded. A later sync error must never be mistaken for
    // a failed rename (the trash caller would remove the only metadata).
    try { syncFd(src.parent.get()); syncFd(dst.parent.get()); } catch (...) {}
}
TransferResult transfer(const std::string &source, const std::string &target, bool move,
              const Identity &expectedTarget, const Cancel &cancel, const Progress &report, const SpecialHandler &special)
{
    checkCancel(cancel);
    auto src = entry(source), dst = entry(target);
    const bool maySkip = !move && bool(special);
    validatePair(src, dst, maySkip);
    if (!expectedMatches(expectedTarget, dst.id)) invalid("destination changed");
    const auto sourceMount = mountOf(src.parent.get());
    // Preflight every entry, even for a fast same-volume move. In a
    // replacement, refuse a destination containing a nested mount too.
    scan(src.parent.get(), src.name, sourceMount, cancel, src.path, maySkip);
    if (!supported(src.id.status)) {
        if (!maySkip) throw SpecialFile(src.path, src.id.status.st_mode);
        if (!special(SpecialFile(src.path, src.id.status.st_mode))) throw Cancelled();
        checkCancel(cancel);
        return {false, 1};
    }
    if (dst.id.exists) scan(dst.parent.get(), dst.name, mountOf(dst.parent.get()), cancel, dst.path, true);
    checkCancel(cancel);
    if (move && !dst.id.exists) {
        const auto current = atStat(src.parent.get(), src.name);
        if (!current.exists || !same(src.id.status, current.status)) invalid("source changed");
        checkMount(src.parent.get(), src.name, sourceMount);
        checkCancel(cancel);
        if (!renameFlags(src.parent.get(), src.name, dst.parent.get(), dst.name, RENAME_NOREPLACE)) {
            try { syncFd(src.parent.get()); syncFd(dst.parent.get()); } catch (...) {}
            return {true, 0};
        }
        if (errno != EXDEV) fail("move");
    }

    Stage stage(dst.parent.get());
    std::vector<Snapshot> snapshot;
    std::size_t skipped = 0;
    copyNode(src.parent.get(), src.name, stage.fd.get(), "payload", "", sourceMount,
             cancel, report, &snapshot, src.path, maySkip ? special : SpecialHandler{}, skipped);
    if (skipped && dst.id.exists) invalid("incomplete replacement not committed");
    verifySnapshot(src, snapshot, cancel);
    if (!expectedMatches(expectedTarget, atStat(dst.parent.get(), dst.name))) invalid("destination changed");
    if (dst.id.exists) scan(dst.parent.get(), dst.name, mountOf(dst.parent.get()), cancel, dst.path, true);
    // Before the commit, sync the complete staged tree and recovery name.
    // The directory name is visible only as a hidden staging folder.
    const std::string recovery = dst.name;
    auto marker = checked(::openat(stage.fd.get(), "destination-name", O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC,
                                   0600), "create recovery marker");
    writeAll(marker.get(), recovery.data(), recovery.size());
    syncFd(marker.get());
    syncFd(stage.fd.get());
    syncFd(dst.parent.get());
    checkCancel(cancel);

    // No time window where the old destination is missing. If interrupted
    // after exchange, the old item is still in .fine-transfer-*/payload.
    // On an unsupported filesystem fail safely rather than unlink first.
    const unsigned flags = dst.id.exists ? RENAME_EXCHANGE : RENAME_NOREPLACE;
    if (renameFlags(stage.fd.get(), "payload", dst.parent.get(), dst.name, flags))
        fail("atomic commit");
    stage.preserve();
    try {
        syncFd(dst.parent.get());
        syncFd(stage.fd.get());
    } catch (...) {
        // Do not delete the backup if the directory commit could not be synced.
        throw Error("destination published; recovery retained at", 0,
                                 (fs::path(dst.path).parent_path() / stage.name).string());
    }

    // Publication is the commit point. Cancellation after it never deletes
    // the source. The old destination can be cleaned only after publication.
    if (move) {
        try {
            verifySnapshot(src, snapshot, cancel);
            // Only remove entries that were actually copied. New children
            // make rmdir fail instead of being deleted recursively.
            std::map<std::pair<dev_t, ino_t>, struct stat> remainingLinks;
            std::map<std::string, struct stat> directories;
            directories.emplace(fs::path(src.path).parent_path().string(), fdStat(src.parent.get()));
            for (const auto &node : snapshot)
                if (S_ISDIR(node.st.st_mode)) directories.emplace(src.path + node.path, node.st);
            for (auto it = snapshot.rbegin(); it != snapshot.rend(); ++it) {
                checkCancel(cancel);
                const fs::path p(src.path + it->path);
                const auto parentPath = p.parent_path().string();
                auto parent = openDirectory(parentPath);
                const auto name = p.filename().string();
                if (!same(directories.at(parentPath), fdStat(parent.get())))
                    invalid("source changed; original retained");
                if (mountOf(parent.get()) != sourceMount) invalid("mount changed");
                checkMount(parent.get(), name, sourceMount);
                const auto id = atStat(parent.get(), name);
                if (!id.exists || !same(it->st, id.status)) invalid("source changed; original retained");
                const bool dir = S_ISDIR(it->st.st_mode);
                const auto inode = std::make_pair(it->st.st_dev, it->st.st_ino);
                const auto prior = remainingLinks.find(inode);
                const auto &expected = prior == remainingLinks.end() ? it->st : prior->second;
                if (!dir && !unchanged(expected, id.status)) invalid("source changed; original retained");
                // Hold a no-follow handle only for multiply linked files, so
                // the next link is compared with the metadata after OUR unlink.
                Fd handle;
                if (!dir && id.status.st_nlink > 1) handle = openObject(parent.get(), name, id.status, O_PATH);
                if (::unlinkat(parent.get(), name.c_str(), dir ? AT_REMOVEDIR : 0))
                    fail(dir ? "remove directory" : "remove file");
                if (handle.get() >= 0) {
                    const auto after = fdStat(handle.get());
                    if (!same(id.status, after) || id.status.st_nlink != after.st_nlink + 1
                        || id.status.st_mode != after.st_mode || id.status.st_size != after.st_size
                        || !equalTime(id.status.st_mtim, after.st_mtim))
                        invalid("source changed; original retained");
                    remainingLinks[inode] = after;
                }
            }
        } catch (...) {
            throw Error("destination copied; source/recovery retained at", 0,
                                     (fs::path(dst.path).parent_path() / stage.name).string());
        }
    }
    try { stage.cleanup(); }
    catch (...) {
        throw Error("destination published; recovery retained at", 0,
                                 (fs::path(dst.path).parent_path() / stage.name).string());
    }
    return {true, skipped};
}
void remove(const std::string &path, const Cancel &cancel, bool makeWritable)
{
    auto e = entry(path);
    requirePresent(e);
    const auto mount = mountOf(e.parent.get());
    scan(e.parent.get(), e.name, mount, cancel, e.path, true);
    unlinkNode(e.parent.get(), e.name, mount, cancel, makeWritable);
}

bool sameMount(const std::string &a, const std::string &b)
{
    try { return mountOf(openDirectory(a).get()) == mountOf(openDirectory(b).get()); }
    catch (...) { return false; }
}
bool privateDirectory(const std::string &path)
{
    try {
        if (canonicalDirectory(path) != path) return false;
        auto fd = openDirectory(path);
        const auto st = fdStat(fd.get());
        return st.st_uid == ::geteuid() && (st.st_mode & 0777) == 0700;
    } catch (...) { return false; }
}
bool stickyDirectory(const std::string &path)
{
    try {
        if (canonicalDirectory(path) != path) return false;
        const auto st = fdStat(openDirectory(path).get());
        return S_ISDIR(st.st_mode) && (st.st_mode & S_ISVTX);
    } catch (...) { return false; }
}
void ensureDirectories(const std::string &path)
{
    validateAbsolute(path);
    Fd fd = checked(::open("/", O_RDONLY | O_DIRECTORY | O_CLOEXEC), "open root");
    for (const auto &part : fs::path(path).relative_path()) {
        if (part.empty()) continue;
        const auto id = atStat(fd.get(), part.string());
        if (!id.exists && ::mkdirat(fd.get(), part.c_str(), 0700) && errno != EEXIST)
            fail("create parent directory");
        fd = checked(::openat(fd.get(), part.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC),
                     "open restore parent");
    }
}
void initializeTrash(const std::string &path, bool createRoot)
{
    auto e = entry(path);
    if (e.path != path) invalid("unsafe trash directory parent");
    if (!e.id.exists) {
        if (!createRoot) invalid("trash directory missing");
        if (::mkdirat(e.parent.get(), e.name.c_str(), 0700) && errno != EEXIST)
            fail("create trash directory");
        e.id = atStat(e.parent.get(), e.name);
    }
    if (!directory(e.id) || e.id.status.st_uid != ::geteuid()
        || (e.id.status.st_mode & 0022))
        invalid("unsafe trash directory permissions or symlink");

    // Anchor all checks and chmods to the same opened directory. In
    // particular, do not resolve a child path again through a symlink.
    auto root = openObject(e.parent.get(), e.name, e.id.status, O_RDONLY | O_DIRECTORY);
    const auto rootStat = fdStat(root.get());
    const auto rootMount = mountOf(root.get());
    if (rootMount != mountOf(e.parent.get()))
        invalid("unsafe trash mount boundary");
    if (rootStat.st_uid != ::geteuid() || (rootStat.st_mode & 0022))
        invalid("unsafe trash directory permissions or symlink");
    const bool wasPrivate = (rootStat.st_mode & 0777) == 0700;

    const auto openChild = [&](const char *name, bool allowWritable) -> Fd {
        const auto id = atStat(root.get(), name);
        if (!id.exists) return Fd{};
        // A writable child is migratable only behind an already private
        // root. Never relax ownership, type or mount checks.
        if (!directory(id) || id.status.st_uid != ::geteuid()
            || (!allowWritable && (id.status.st_mode & 0022)))
            invalid("unsafe trash child directory");
        auto fd = openObject(root.get(), name, id.status, O_RDONLY | O_DIRECTORY);
        const auto st = fdStat(fd.get());
        if (st.st_uid != ::geteuid() || (!allowWritable && (st.st_mode & 0022)))
            invalid("unsafe trash child directory");
        if (mountOf(fd.get()) != rootMount || st.st_dev != rootStat.st_dev)
            invalid("unsafe trash mount boundary");
        return fd;
    };
    // Validate both existing children before tightening any permissions.
    // An invalid info directory must not cause a chmod of files, or vice versa.
    auto files = openChild("files", wasPrivate);
    auto info = openChild("info", wasPrivate);

    const auto verifyRoot = [&] (bool requirePrivate) {
        const auto st = fdStat(root.get());
        const auto named = atStat(e.parent.get(), e.name);
        if (!named.exists || !same(st, named.status) || st.st_uid != ::geteuid()
            || (st.st_mode & 0022) || (requirePrivate && (st.st_mode & 0777) != 0700)
            || mountOf(root.get()) != rootMount)
            invalid("unsafe trash directory permissions or symlink");
    };
    verifyRoot(false);
    if ((fdStat(root.get()).st_mode & 07777) != 0700 && ::fchmod(root.get(), 0700))
        fail("secure trash directory");
    verifyRoot(true);

    const auto secureChild = [&](const char *name, Fd &fd) {
        verifyRoot(true);
        if (fd.get() < 0) {
            if (::mkdirat(root.get(), name, 0700) && errno != EEXIST)
                fail("create trash directory");
            fd = openChild(name, wasPrivate);
            if (fd.get() < 0) invalid("unsafe trash child directory");
        }
        const auto verifyChild = [&] (bool requirePrivate) {
            const auto st = fdStat(fd.get());
            const auto named = atStat(root.get(), name);
            if (!named.exists || !same(st, named.status) || st.st_uid != ::geteuid()
                || (!wasPrivate && (st.st_mode & 0022))
                || (requirePrivate && (st.st_mode & 07777) != 0700))
                invalid("unsafe trash child directory");
            if (mountOf(fd.get()) != rootMount || st.st_dev != rootStat.st_dev)
                invalid("unsafe trash mount boundary");
        };
        verifyChild(false);
        if ((fdStat(fd.get()).st_mode & 07777) != 0700 && ::fchmod(fd.get(), 0700))
            fail("secure trash directory");
        verifyChild(true);
        verifyRoot(true);
    };
    secureChild("files", files);
    secureChild("info", info);
}
bool trashMember(const std::string &filesDir, const std::string &path, bool topOnly)
{
    try {
        if (!privateDirectory(filesDir) || path == filesDir || !within(path, filesDir))
            return false;
        validateAbsolute(path);
        if (canonicalEntry(path) != path) return false;
        const auto relative = fs::path(path).lexically_relative(filesDir);
        auto fd = openDirectory(filesDir);
        const auto mount = mountOf(fd.get());
        auto it = relative.begin();
        for (; it != relative.end(); ++it) {
            const std::string part = it->string();
            if (!validName(part)) return false;
            checkMount(fd.get(), part, mount);
            auto next = it; ++next;
            if (next == relative.end()) return atStat(fd.get(), part).exists;
            if (topOnly) return false;
            fd = checked(::openat(fd.get(), part.c_str(), O_RDONLY | O_DIRECTORY | O_NOFOLLOW | O_CLOEXEC),
                         "open trash member");
            if (mountOf(fd.get()) != mount) return false;
        }
        return false;
    } catch (...) { return false; }
}
std::string readPrivateFile(const std::string &path, std::size_t maxBytes)
{
    auto e = entry(path);
    requirePresent(e);
    if (e.path != path || !privateDirectory(fs::path(path).parent_path().string())
        || !S_ISREG(e.id.status.st_mode) || e.id.status.st_uid != ::geteuid()
        || e.id.status.st_nlink != 1 || (e.id.status.st_mode & 0022)
        || static_cast<std::uint64_t>(e.id.status.st_size) > maxBytes)
        invalid("unsafe trash record");
    auto fd = openObject(e.parent.get(), e.name, e.id.status, O_RDONLY);
    std::string data;
    char buf[4096];
    for (;;) {
        const auto n = ::read(fd.get(), buf, sizeof buf);
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) fail("read trash record");
        if (!n) break;
        data.append(buf, n);
        if (data.size() > maxBytes) invalid("trash record too large");
    }
    return data;
}
void writePrivateFile(const std::string &path, const std::string &data)
{
    auto e = entry(path);
    if (e.path != path || !privateDirectory(fs::path(path).parent_path().string()))
        invalid("unsafe trash records directory");
    auto fd = checked(::openat(e.parent.get(), e.name.c_str(), O_WRONLY | O_CREAT | O_EXCL | O_NOFOLLOW | O_CLOEXEC,
                               0600), "create trash record");
    try { writeAll(fd.get(), data.data(), data.size()); syncFd(fd.get()); syncFd(e.parent.get()); }
    catch (...) { ::unlinkat(e.parent.get(), e.name.c_str(), 0); throw; }
}
void unlinkRegular(const std::string &path)
{
    auto e = entry(path);
    if (e.path != path || !privateDirectory(fs::path(path).parent_path().string()))
        invalid("unsafe trash records directory");
    if (!e.id.exists) return;
    if (!S_ISREG(e.id.status.st_mode) || e.id.status.st_uid != ::geteuid() || e.id.status.st_nlink != 1)
        invalid("unsafe trash record");
    if (::unlinkat(e.parent.get(), e.name.c_str(), 0)) fail("remove trash record");
    syncFd(e.parent.get());
}
} // namespace SafeFiles
