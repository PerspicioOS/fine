#include "safefiles.h"
#include "safetyerrors.h"
#include "trashstore.h"
#include "fileoperations.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTranslator>
#include <QClipboard>
#include <QMimeData>
#include <QProcess>
#include <QStandardPaths>
#include <cerrno>
#include <memory>
#include <QtTest>
#include <fcntl.h>
#include <sys/wait.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <cstring>
#include <unistd.h>

namespace {
std::string b(const QString &s) { return QFile::encodeName(s).toStdString(); }
void put(const QString &path, const QByteArray &data = "original")
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly) || file.write(data) != data.size())
        qFatal("could not create test file");
}
QByteArray get(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return {};
    return file.readAll();
}
const SafeFiles::Cancel never{false};
int modeOf(const QString &path)
{
    return int(SafeFiles::identity(b(path)).status.st_mode & 07777);
}
class DataHome {
    QByteArray old = qgetenv("XDG_DATA_HOME");
    bool wasSet = qEnvironmentVariableIsSet("XDG_DATA_HOME");
public:
    explicit DataHome(const QString &path) { qputenv("XDG_DATA_HOME", QFile::encodeName(path)); }
    ~DataHome() { if (wasSet) qputenv("XDG_DATA_HOME", old); else qunsetenv("XDG_DATA_HOME"); }
};
bool makeLegacyTrash(const QString &root, mode_t rootMode = 0700,
                     mode_t filesMode = 0775, mode_t infoMode = 0775)
{
    if (!QDir().mkpath(root + "/files") || !QDir().mkpath(root + "/info")) return false;
    return ::chmod(b(root).c_str(), rootMode) == 0
        && ::chmod(b(root + "/files").c_str(), filesMode) == 0
        && ::chmod(b(root + "/info").c_str(), infoMode) == 0;
}
}

class SafetyTest : public QObject
{
    Q_OBJECT
    QTemporaryDir m_isolatedData;
    std::unique_ptr<DataHome> m_home;
private slots:
    void initTestCase()
    {
        QVERIFY(m_isolatedData.isValid());
        m_home = std::make_unique<DataHome>(m_isolatedData.filePath("data"));
    }
    void cleanupTestCase() { m_home.reset(); }
    void rejectsRecursiveAndAliases()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto a = d.filePath("source");
        QVERIFY(QDir().mkdir(a));
        QVERIFY(QDir().mkdir(a + "/child"));
        put(a + "/file");
        QVERIFY(::symlink(b(a + "/child").c_str(), b(d.filePath("alias")).c_str()) == 0);
        QVERIFY_EXCEPTION_THROWN(SafeFiles::transfer(b(a), b(d.filePath("alias/new")), false, {}, never), std::runtime_error);
        QVERIFY_EXCEPTION_THROWN(SafeFiles::transfer(b(a + "/child"), b(a), false, SafeFiles::identity(b(a)), never), std::runtime_error);
        QVERIFY_EXCEPTION_THROWN(SafeFiles::transfer(b(a), b(a), false, SafeFiles::identity(b(a)), never), std::runtime_error);
        QVERIFY(::link(b(a + "/file").c_str(), b(d.filePath("hard")).c_str()) == 0);
        QVERIFY_EXCEPTION_THROWN(SafeFiles::transfer(b(a + "/file"), b(d.filePath("hard")), false,
                                  SafeFiles::identity(b(d.filePath("hard"))), never), std::runtime_error);
        QCOMPARE(get(a + "/file"), QByteArray("original"));
    }

    void preservesLinksPermissionsAndDates()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto src = d.filePath("source"), dst = d.filePath("dest");
        QVERIFY(QDir().mkdir(src));
        put(src + "/file");
        QVERIFY(::chmod(b(src + "/file").c_str(), 0640) == 0);
        const timespec times[] = {{1700000000, 123456789}, {1700000001, 123456789}};
        QVERIFY(::utimensat(AT_FDCWD, b(src + "/file").c_str(), times, 0) == 0);
        QVERIFY(::symlink("file", b(src + "/relative").c_str()) == 0);
        QVERIFY(::symlink("missing", b(src + "/dangling").c_str()) == 0);
        QVERIFY(::symlink(".", b(src + "/loop").c_str()) == 0);
        QVERIFY(::chmod(b(src).c_str(), 0750) == 0);
        SafeFiles::transfer(b(src), b(dst), false, {}, never);
        QCOMPARE(get(dst + "/file"), QByteArray("original"));
        const auto st = SafeFiles::identity(b(dst + "/file")).status;
        QCOMPARE(int(st.st_mode & 0777), 0640);
        QCOMPARE(st.st_mtim.tv_sec, times[1].tv_sec);
        QCOMPARE(st.st_mtim.tv_nsec, times[1].tv_nsec);
        QCOMPARE(int(SafeFiles::identity(b(dst)).status.st_mode & 0777), 0750);
        char buffer[32]{};
        QCOMPARE(::readlink(b(dst + "/relative").c_str(), buffer, sizeof buffer), ssize_t(4));
        QCOMPARE(QByteArray(buffer, 4), QByteArray("file"));
        QVERIFY(S_ISLNK(SafeFiles::identity(b(dst + "/dangling")).status.st_mode));
        QVERIFY(S_ISLNK(SafeFiles::identity(b(dst + "/loop")).status.st_mode));
    }

    void cancellationKeepsBothOriginals()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto src = d.filePath("source"), dst = d.filePath("target");
        const QByteArray data(3 * 1024 * 1024, 'a');
        put(src, data); put(dst, "old");
        SafeFiles::Cancel cancel{false};
        QVERIFY_EXCEPTION_THROWN(SafeFiles::transfer(b(src), b(dst), true, SafeFiles::identity(b(dst)), cancel,
            [&](std::uint64_t) { cancel = true; }), SafeFiles::Cancelled);
        QCOMPARE(get(src), data);
        QCOMPARE(get(dst), QByteArray("old"));
        QVERIFY(QDir(d.path()).entryList(QStringList{"*.fine-*", ".fine-transfer-*"}, QDir::AllEntries | QDir::Hidden).isEmpty());
        QVERIFY_EXCEPTION_THROWN(SafeFiles::measure(b(src), cancel), SafeFiles::Cancelled);
    }

    void interruptedReplacement()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto src = d.filePath("source"), dst = d.filePath("target");
        put(src, QByteArray(2 * 1024 * 1024, 'n')); put(dst, "old");
        // Simulate a process killed during I/O, without destructors or rollback.
        const pid_t pid = ::fork(); QVERIFY(pid >= 0);
        if (pid == 0) {
            try {
                SafeFiles::transfer(b(src), b(dst), false, SafeFiles::identity(b(dst)), never,
                                    [](std::uint64_t) { ::_exit(42); });
            } catch (...) { ::_exit(1); }
            ::_exit(2);
        }
        int status = 0; QCOMPARE(::waitpid(pid, &status, 0), pid);
        QVERIFY(WIFEXITED(status)); QCOMPARE(WEXITSTATUS(status), 42);
        QCOMPARE(get(dst), QByteArray("old"));
        QCOMPARE(get(src).size(), 2 * 1024 * 1024);
        // A later operation uses a new private stage, without touching or
        // interpreting stale temporary data from the interrupted process.
        SafeFiles::transfer(b(src), b(dst), false, SafeFiles::identity(b(dst)), never);
        QCOMPARE(get(dst), get(src));
    }

    void replacesSymlinkNotItsTarget()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        auto src = d.filePath("source"), dst = d.filePath("target"), other = d.filePath("other");
        put(src, "new"); put(other, "untouched");
        QVERIFY(::symlink(b(other).c_str(), b(dst).c_str()) == 0);
        SafeFiles::transfer(b(src), b(dst), false, SafeFiles::identity(b(dst)), never);
        QCOMPARE(get(dst), QByteArray("new")); QCOMPARE(get(other), QByteArray("untouched"));
        QVERIFY(!QFileInfo(dst).isSymLink());
    }

    void rejectsSpecialAndChangedDestination()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        auto src = d.filePath("source"), dst = d.filePath("target");
        QVERIFY(QDir().mkdir(src)); put(src + "/file");
        QVERIFY(::mkfifo(b(src + "/fifo").c_str(), 0600) == 0);
        put(dst, "old");
        QVERIFY_EXCEPTION_THROWN(SafeFiles::transfer(b(src), b(dst), true, SafeFiles::identity(b(dst)), never), std::runtime_error);
        QCOMPARE(get(dst), QByteArray("old"));
        QVERIFY(QFileInfo::exists(src + "/fifo"));
        const auto original = SafeFiles::identity(b(dst));
        QVERIFY(QFile::remove(dst)); put(dst, "changed");
        QVERIFY_EXCEPTION_THROWN(SafeFiles::transfer(b(src + "/file"), b(dst), false, original, never), std::runtime_error);
        QCOMPARE(get(dst), QByteArray("changed"));
        QVERIFY_EXCEPTION_THROWN(SafeFiles::transfer(b(src + "/file"), b(dst), false, {}, never), std::runtime_error);
    }

    void specialCopyChoices_data()
    {
        QTest::addColumn<QString>("action");
        QTest::newRow("skip") << QString("skip");
        QTest::newRow("skip-all") << QString("skipAll");
        QTest::newRow("cancel") << QString("cancel");
    }
    void specialCopyChoices()
    {
        QFETCH(QString, action);
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto src = d.filePath("source"), dst = d.filePath("dest");
        QVERIFY(QDir().mkpath(src + "/nested")); QVERIFY(QDir().mkdir(dst));
        put(src + "/file");
        const auto fifo = src + "/nested/fifo", socketPath = src + "/nested/socket";
        QVERIFY(::mkfifo(b(fifo).c_str(), 0600) == 0);
        const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
        if (fd < 0 && (errno == EPERM || errno == EACCES)) {
            // A sandbox may forbid opening AF_UNIX sockets; a socket inode still
            // exercises exactly the lstat type detection without connecting.
            QVERIFY(::mknod(b(socketPath).c_str(), S_IFSOCK | 0600, 0) == 0);
        } else {
            QVERIFY(fd >= 0);
            sockaddr_un addr{}; addr.sun_family = AF_UNIX;
            const auto raw = b(socketPath);
            QVERIFY(raw.size() < sizeof(addr.sun_path));
            std::memcpy(addr.sun_path, raw.c_str(), raw.size()+1);
            const int bound = ::bind(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr));
            ::close(fd);
            QCOMPARE(bound, 0);
        }
        FileOperations ops;
        QSignalSpy done(&ops, &FileOperations::finished), errors(&ops, &FileOperations::errorOccurred);
        QSignalSpy prompts(&ops, &FileOperations::specialFile);
        connect(&ops, &FileOperations::specialFile, &ops, [&](const QString &, const QString &) { ops.resolveSpecial(action); });
        ops.copyTo({src}, dst);
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 10000);
        QCOMPARE(prompts.count(), action == "skip" ? 2 : 1);
        for (const auto &args : prompts) {
            const auto path = args[0].toString(), type = args[1].toString();
            QVERIFY(path == fifo || path == socketPath);
            QVERIFY(type.contains(path == fifo ? "FIFO" : "Socket"));
        }
        QCOMPARE(errors.count(), 1);
        QVERIFY(errors.first().first().toString().contains("Cópia incompleta"));
        QVERIFY(S_ISFIFO(SafeFiles::identity(b(fifo)).status.st_mode));
        QVERIFY(S_ISSOCK(SafeFiles::identity(b(socketPath)).status.st_mode));
        QCOMPARE(get(src + "/file"), QByteArray("original"));
        if (action == "cancel") QVERIFY(!QFileInfo::exists(dst + "/source"));
        else {
            QCOMPARE(get(dst + "/source/file"), QByteArray("original"));
            QVERIFY(!SafeFiles::identity(b(dst + "/source/nested/fifo")).exists);
            QVERIFY(!SafeFiles::identity(b(dst + "/source/nested/socket")).exists);
        }
        // Ignore-all is reset at the end of every job.
        if (action == "skipAll") {
            prompts.clear(); done.clear();
            ops.copyTo({fifo}, dst);
            QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 10000);
            QCOMPARE(prompts.count(), 1);
            QVERIFY(!SafeFiles::identity(b(dst + "/fifo")).exists);
        }
    }
    void incompleteReplacementAndMove()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto src = d.filePath("source"), dst = d.filePath("destination");
        QVERIFY(QDir().mkdir(src)); QVERIFY(QDir().mkdir(dst));
        put(src + "/good"); put(dst + "/old", "old");
        QVERIFY(::mkfifo(b(src + "/pipe").c_str(), 0600) == 0);
        QVERIFY_EXCEPTION_THROWN(SafeFiles::transfer(b(src), b(dst), false, SafeFiles::identity(b(dst)), never,
            {}, [](const SafeFiles::SpecialFile &) { return true; }), SafeFiles::Error);
        QCOMPARE(get(dst + "/old"), QByteArray("old"));
        QVERIFY(!QFileInfo::exists(dst + "/good"));
        try {
            SafeFiles::transfer(b(src), b(d.filePath("move")), true, {}, never);
            QFAIL("special file move succeeded");
        } catch (const SafeFiles::SpecialFile &e) {
            QCOMPARE(e.detail(), b(src + "/pipe"));
            QVERIFY(S_ISFIFO(e.mode()));
        }
        QCOMPARE(get(src + "/good"), QByteArray("original"));
        QVERIFY(!QFileInfo::exists(d.filePath("move")));
        QVERIFY(SafetyErrors::specialType(S_IFCHR).contains("caracteres"));
        QVERIFY(SafetyErrors::specialType(S_IFBLK).contains("blocos"));
    }
    void inaccessibleDirectory()
    {
        if (::geteuid() == 0) QSKIP("requires unprivileged user");
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto src = d.filePath("source"), dst = d.filePath("dest"), inaccessible = src + "/private";
        QVERIFY(QDir().mkpath(inaccessible)); QVERIFY(QDir().mkdir(dst));
        put(src + "/good"); put(inaccessible + "/secret");
        QVERIFY(::chmod(b(inaccessible).c_str(), 0000) == 0);
        FileOperations ops;
        QSignalSpy errors(&ops, &FileOperations::errorOccurred), done(&ops, &FileOperations::finished);
        ops.copyTo({src}, dst);
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 10000);
        const bool copyAbsent = !QFileInfo::exists(dst + "/source");
        const bool denied = errors.count() == 1 && errors.first().first().toString().contains(inaccessible);
        done.clear(); errors.clear();
        ops.moveTo({src}, dst);
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 10000);
        const bool moveAbsent = !QFileInfo::exists(dst + "/source");
        const bool permissionUnchanged = modeOf(inaccessible) == 0000;
        QVERIFY(::chmod(b(inaccessible).c_str(), 0700) == 0);
        QVERIFY(copyAbsent); QVERIFY(denied); QVERIFY(moveAbsent); QVERIFY(permissionUnchanged);
        QCOMPARE(get(inaccessible + "/secret"), QByteArray("original"));
        QCOMPARE(get(src + "/good"), QByteArray("original"));
    }

    void movedTreeKeepsNewEntriesAndHardlinkContents()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto src = d.filePath("source"), dst = d.filePath("destination");
        QVERIFY(QDir().mkdir(src)); QVERIFY(QDir().mkdir(dst));
        put(src + "/file", QByteArray(1024*1024, 'x'));
        put(dst + "/old", "old");
        bool inserted = false;
        QVERIFY_EXCEPTION_THROWN(SafeFiles::transfer(b(src), b(dst), true, SafeFiles::identity(b(dst)), never,
            [&](std::uint64_t) { if (!inserted) { inserted = true; put(src + "/new", "new"); } }), SafeFiles::Error);
        QCOMPARE(get(src + "/new"), QByteArray("new"));
        QCOMPARE(get(dst + "/old"), QByteArray("old"));
        QVERIFY(::link(b(src + "/file").c_str(), b(src + "/link").c_str()) == 0);
        SafeFiles::transfer(b(src), b(dst), true, SafeFiles::identity(b(dst)), never);
        QVERIFY(!QFileInfo::exists(src));
        QCOMPARE(get(dst + "/file"), QByteArray(1024*1024, 'x'));
        QCOMPARE(get(dst + "/link"), QByteArray(1024*1024, 'x'));
        QCOMPARE(get(dst + "/new"), QByteArray("new"));
    }
    void movesWithoutOverwriting()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        auto src = d.filePath("source"), dst = d.filePath("target");
        put(src);
        const auto original = SafeFiles::identity(b(src));
        SafeFiles::transfer(b(src), b(dst), true, {}, never);
        QVERIFY(!QFileInfo::exists(src));
        QVERIFY(SafeFiles::sameObject(original, SafeFiles::identity(b(dst))));
        QCOMPARE(get(dst), QByteArray("original"));
    }

    void crossesFilesystemsSafely()
    {
        QTemporaryDir d, other("/dev/shm/fine-test-XXXXXX");
        if (!d.isValid() || !other.isValid()) QSKIP("second filesystem unavailable");
        auto src = d.filePath("source"), dst = other.filePath("target");
        if (SafeFiles::identity(b(d.path())).status.st_dev == SafeFiles::identity(b(other.path())).status.st_dev)
            QSKIP("second filesystem unavailable");
        put(src, "cross-device");
        SafeFiles::transfer(b(src), b(dst), true, {}, never);
        QVERIFY(!QFileInfo::exists(src)); QCOMPARE(get(dst), QByteArray("cross-device"));
    }

    void trashRejectsRedirectAndBadMetadata()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        DataHome home(d.filePath("data"));
        QVERIFY(TrashStore::initializeHome());
        const auto root = TrashStore::homeRoot();
        QVERIFY(TrashStore::validRoot(root));
        const auto outside = d.filePath("outside");
        QVERIFY(QDir().mkdir(outside)); put(outside + "/secret");
        QVERIFY(::symlink(b(outside).c_str(), b(root + "/files/redirect").c_str()) == 0);
        QVERIFY(SafeFiles::trashMember(b(root + "/files"), b(root + "/files/redirect"), true));
        QVERIFY(!SafeFiles::trashMember(b(root + "/files"), b(root + "/files/redirect/secret"), false));
        QVERIFY(TrashStore::memberRoot(root + "/files/redirect/secret", false).isEmpty());
        QCOMPARE(get(outside + "/secret"), QByteArray("original"));
        const auto record = TrashStore::infoPath(root, "redirect");
        SafeFiles::writePrivateFile(b(record), "[Trash Info]\nPath=/tmp/%2e%2e/unsafe\nDeletionDate=2026-12-27T12:00:00\n");
        QVERIFY_EXCEPTION_THROWN(TrashStore::restoreOrigin(root, "redirect"), std::runtime_error);
        SafeFiles::unlinkRegular(b(record));
        QVERIFY(::symlink(b(outside + "/secret").c_str(), b(record).c_str()) == 0);
        QVERIFY_EXCEPTION_THROWN(TrashStore::restoreOrigin(root, "redirect"), std::runtime_error);
        QVERIFY(::chmod(b(root + "/info").c_str(), 0777) == 0);
        QVERIFY(!TrashStore::validRoot(root));
        QVERIFY(::chmod(b(root + "/info").c_str(), 0700) == 0);
    }

    void trashRoundTripAndCollisions()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        DataHome home(d.filePath("data"));
        QVERIFY(TrashStore::initializeHome());
        const auto root = TrashStore::homeRoot();
        const auto src = d.filePath("nome % #.txt");
        put(src, "first");
        TrashStore::put(src, never);
        QVERIFY(!QFileInfo::exists(src));
        QCOMPARE(TrashStore::restoreOrigin(root, QFileInfo(src).fileName()), src);
        put(src, "second"); TrashStore::put(src, never);
        const auto name = QFileInfo(src).fileName();
        QCOMPARE(get(root + "/files/" + name), QByteArray("first"));
        QCOMPARE(get(root + "/files/" + name + ".2"), QByteArray("second"));
        const auto origin = TrashStore::restoreOrigin(root, name);
        SafeFiles::transfer(b(root + "/files/" + name), b(origin), true, {}, never);
        TrashStore::removeRecord(root, name);
        QCOMPARE(get(src), QByteArray("first"));
        QVERIFY(!QFileInfo::exists(TrashStore::infoPath(root, name)));
    }

    void legacyTrashPermissions_data()
    {
        QTest::addColumn<QString>("entryPoint");
        QTest::newRow("startup") << QString("startup");
        QTest::newRow("first-delete") << QString("delete");
        QTest::newRow("discovery") << QString("discovery");
    }

    void legacyTrashPermissions()
    {
        QFETCH(QString, entryPoint);
        QTemporaryDir d; QVERIFY(d.isValid());
        DataHome home(d.filePath("data"));
        const auto root = TrashStore::homeRoot();
        QVERIFY(makeLegacyTrash(root)); // Exactly 0700 / 0775 / 0775.
        QCOMPARE(modeOf(root), 0700);
        QCOMPARE(modeOf(root + "/files"), 0775);
        QCOMPARE(modeOf(root + "/info"), 0775);
        for (const auto &path : QStringList{root, root + "/files", root + "/info"}) {
            QCOMPARE(SafeFiles::identity(b(path)).status.st_uid, ::geteuid());
            QVERIFY(SafeFiles::sameMount(b(root), b(path)));
        }
        QVERIFY(SafeFiles::sameMount(b(d.path()), b(root)));
        QVERIFY(!TrashStore::validRoot(root)); // Strict validation stays strict.

        // Existing trash data and its permissions must remain untouched.
        QVERIFY(QDir().mkdir(root + "/files/old-folder"));
        put(root + "/files/old-folder/old-file", "old content");
        QVERIFY(::chmod(b(root + "/files/old-folder").c_str(), 0775) == 0);
        QVERIFY(::chmod(b(root + "/files/old-folder/old-file").c_str(), 0664) == 0);
        const auto oldOrigin = d.filePath("old-folder");
        const auto oldRecord = root + "/info/old-folder.trashinfo";
        const QByteArray metadata = "[Trash Info]\nPath=" + QFile::encodeName(oldOrigin).toPercentEncoding("/")
            + "\nDeletionDate=2026-12-27T12:00:00\n";
        put(oldRecord, metadata);
        QVERIFY(::chmod(b(oldRecord).c_str(), 0644) == 0);

        if (entryPoint == "startup") QVERIFY(TrashStore::initializeHome());
        if (entryPoint == "discovery") QVERIFY(TrashStore::roots().contains(root));

        const auto source = d.filePath("new-file.txt");
        put(source, "new content");
        FileOperations ops;
        QSignalSpy finish(&ops, &FileOperations::finished);
        QSignalSpy errors(&ops, &FileOperations::errorOccurred);
        ops.trash({source});
        QTRY_COMPARE_WITH_TIMEOUT(finish.count(), 1, 10000);
        QVERIFY2(errors.isEmpty(), errors.isEmpty() ? "" : qPrintable(errors.first().first().toString()));
        QVERIFY(!QFileInfo::exists(source));
        const auto trashed = root + "/files/new-file.txt";
        QCOMPARE(get(trashed), QByteArray("new content"));
        QCOMPARE(TrashStore::restoreOrigin(root, "new-file.txt"), source);
        QVERIFY(TrashStore::validRoot(root));
        QCOMPARE(modeOf(root), 0700);
        QCOMPARE(modeOf(root + "/files"), 0700);
        QCOMPARE(modeOf(root + "/info"), 0700);
        QCOMPARE(modeOf(root + "/files/old-folder"), 0775);
        QCOMPARE(modeOf(root + "/files/old-folder/old-file"), 0664);
        QCOMPARE(get(root + "/files/old-folder/old-file"), QByteArray("old content"));
        QCOMPARE(modeOf(oldRecord), 0644);
        QCOMPARE(get(oldRecord), metadata);
        QCOMPARE(TrashStore::restoreOrigin(root, "old-folder"), oldOrigin);

        // Restoration and subsequent permanent deletion continue to work.
        ops.restore({trashed});
        QTRY_COMPARE_WITH_TIMEOUT(finish.count(), 2, 10000);
        QVERIFY(errors.isEmpty());
        QCOMPARE(get(source), QByteArray("new content"));
        QVERIFY(!QFileInfo::exists(root + "/info/new-file.txt.trashinfo"));
        ops.trash({source});
        QTRY_COMPARE_WITH_TIMEOUT(finish.count(), 3, 10000);
        QVERIFY(errors.isEmpty());
        ops.deletePermanently({trashed});
        QTRY_COMPARE_WITH_TIMEOUT(finish.count(), 4, 10000);
        QVERIFY(errors.isEmpty());
        QVERIFY(!QFileInfo::exists(trashed));
        QVERIFY(!QFileInfo::exists(root + "/info/new-file.txt.trashinfo"));
        QVERIFY(TrashStore::initializeHome()); // Idempotent.
        QCOMPARE(get(oldRecord), metadata);
    }

    void legacyTrashRejectsNonprivateRoot_data()
    {
        QTest::addColumn<int>("rootMode");
        QTest::newRow("group-writable") << 0775;
        QTest::newRow("world-writable") << 0777;
        QTest::newRow("public-readable-with-writable-children") << 0755;
    }
    void legacyTrashRejectsNonprivateRoot()
    {
        QFETCH(int, rootMode);
        QTemporaryDir d; QVERIFY(d.isValid());
        DataHome home(d.filePath("data"));
        const auto root = TrashStore::homeRoot();
        QVERIFY(makeLegacyTrash(root, mode_t(rootMode)));
        QVERIFY(!TrashStore::initializeHome());
        QVERIFY(!TrashStore::roots().contains(root));
        QCOMPARE(modeOf(root), rootMode);
        QCOMPARE(modeOf(root + "/files"), 0775);
        QCOMPARE(modeOf(root + "/info"), 0775);
    }

    void legacyTrashRejectsRedirectedDirectories_data()
    {
        QTest::addColumn<QString>("child");
        QTest::newRow("files-symlink") << QString("files");
        QTest::newRow("info-symlink") << QString("info");
        QTest::newRow("root-symlink") << QString("root");
    }
    void legacyTrashRejectsRedirectedDirectories()
    {
        QFETCH(QString, child);
        QTemporaryDir d; QVERIFY(d.isValid());
        DataHome home(d.filePath("data"));
        const auto root = TrashStore::homeRoot();
        QVERIFY(makeLegacyTrash(root));
        const auto outside = d.filePath("outside");
        if (child == "root") {
            QVERIFY(QDir().rename(root, outside));
            QVERIFY(::symlink(b(outside).c_str(), b(root).c_str()) == 0);
        } else {
            QVERIFY(QDir().mkdir(outside));
            QVERIFY(::chmod(b(outside).c_str(), 0775) == 0);
            QVERIFY(QDir().rmdir(root + "/" + child));
            QVERIFY(::symlink(b(outside).c_str(), b(root + "/" + child).c_str()) == 0);
        }
        const auto modeBefore = modeOf(outside);
        put(outside + "/sentinel", "untouched");
        QVERIFY(!TrashStore::initializeHome());
        QVERIFY(!TrashStore::roots().contains(root));
        QCOMPARE(modeOf(outside), modeBefore);
        QCOMPARE(get(outside + "/sentinel"), QByteArray("untouched"));
        if (child == "root") {
            QCOMPARE(modeOf(outside + "/files"), 0775);
            QCOMPARE(modeOf(outside + "/info"), 0775);
        } else {
            QCOMPARE(modeOf(root + (child == "files" ? "/info" : "/files")), 0775);
        }
    }

    void legacyTrashRejectsOrdinaryFile()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        DataHome home(d.filePath("data"));
        const auto root = TrashStore::homeRoot();
        QVERIFY(makeLegacyTrash(root));
        QVERIFY(QDir().rmdir(root + "/info"));
        put(root + "/info", "not a directory");
        QVERIFY(::chmod(b(root + "/info").c_str(), 0664) == 0);
        QVERIFY(!TrashStore::initializeHome());
        QVERIFY(!TrashStore::roots().contains(root));
        QCOMPARE(modeOf(root + "/files"), 0775);
        QCOMPARE(modeOf(root + "/info"), 0664);
        QCOMPARE(get(root + "/info"), QByteArray("not a directory"));
    }

    void legacyTrashDiscoversWithoutCreating()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        DataHome home(d.filePath("data"));
        QVERIFY(QDir().mkpath(d.filePath("data")));
        const auto root = TrashStore::homeRoot();
        QVERIFY(!TrashStore::roots().contains(root));
        QVERIFY(!QFileInfo::exists(root));
        QVERIFY_EXCEPTION_THROWN(SafeFiles::initializeTrash(b(root), false), SafeFiles::Error);
        QVERIFY(!QFileInfo::exists(root));
        // Compatibility with the previous migration policy: 0755 children
        // behind a 0755 root are safe to tighten, unlike writable children.
        QVERIFY(makeLegacyTrash(root, 0755, 0755, 0755));
        QVERIFY(TrashStore::roots().contains(root));
        QCOMPARE(modeOf(root), 0700);
        QCOMPARE(modeOf(root + "/files"), 0700);
        QCOMPARE(modeOf(root + "/info"), 0700);
    }

    void localizedErrors()
    {
        const SafeFiles::Error trash("no secure trash on source volume");
        const SafeFiles::Error access("secure trash directory", EACCES, "Permission denied");
        const SafeFiles::Error recovery("destination published; recovery retained at", 0, "/tmp/recovery");
        QCOMPARE(SafetyErrors::message(trash), QStringLiteral("Não foi encontrada uma lixeira segura no volume de origem."));
        QVERIFY(SafetyErrors::message(access).contains(QStringLiteral("Acesso negado.")));
        QVERIFY(SafetyErrors::message(recovery).contains(QStringLiteral("/tmp/recovery")));
        QTranslator translator;
        QVERIFY(translator.load(QStringLiteral(FINE_EN_QM)));
        QVERIFY(QCoreApplication::installTranslator(&translator));
        QCOMPARE(SafetyErrors::message(trash), QStringLiteral("No secure trash was found on the source volume."));
        QVERIFY(SafetyErrors::message(access).contains(QStringLiteral("Access denied.")));
        QVERIFY(SafetyErrors::message(recovery).contains(QStringLiteral("recovery data was retained")));
        QVERIFY(SafetyErrors::message(SafeFiles::SpecialFile("/tmp/fifo", S_IFIFO)).contains("Unsupported special file: /tmp/fifo (FIFO (named pipe))"));
        // Verify the worker reports localized details, not the internal key.
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto src = d.filePath("source");
        QVERIFY(QDir().mkdir(src));
        QVERIFY(QDir().mkdir(src + "/child"));
        FileOperations ops;
        QSignalSpy finish(&ops, &FileOperations::finished);
        QSignalSpy errors(&ops, &FileOperations::errorOccurred);
        ops.copyTo({src}, src + "/child");
        QTRY_COMPARE_WITH_TIMEOUT(finish.count(), 1, 10000);
        QCOMPARE(errors.size(), 1);
        const auto message = errors.first().first().toString();
        QVERIFY2(message.contains(QStringLiteral("Cannot put a folder inside itself.")), qPrintable(message));
        QVERIFY(!message.contains("destination is inside source"));
        QCoreApplication::removeTranslator(&translator);
    }

    void fileCommandsAndClipboard()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        FileOperations ops;
        QSignalSpy finish(&ops, &FileOperations::finished);
        QSignalSpy errors(&ops, &FileOperations::errorOccurred);
        const auto src = ops.createFolder(d.path(), "source");
        const auto dst = ops.createFolder(d.path(), "destination");
        QVERIFY(QFileInfo(src).isDir()); QVERIFY(QFileInfo(dst).isDir());
        const auto original = ops.createFile(src, "md");
        QVERIFY(QFileInfo(original).isFile());
        QVERIFY(ops.rename(original, "renamed.md"));
        const auto path = src + "/renamed.md";
        QVERIFY(QFileInfo::exists(path));
        ops.copy({path}); QVERIFY(ops.canPaste());
        ops.paste(dst);
        QTRY_COMPARE_WITH_TIMEOUT(finish.size(), 1, 10000);
        QVERIFY(errors.isEmpty());
        auto copied = dst + "/renamed.md";
        QCOMPARE(get(copied), get(path));
        QVERIFY(QFileInfo::exists(path));
        QVERIFY(ops.canPaste());
        const auto moved = src + "/move.md";
        put(moved, "move");
        ops.cut({moved}); ops.paste(dst);
        QTRY_COMPARE_WITH_TIMEOUT(finish.size(), 2, 10000);
        QVERIFY(errors.isEmpty());
        QVERIFY(!QFileInfo::exists(moved));
        QCOMPARE(get(dst + "/move.md"), QByteArray("move"));
        QVERIFY(!ops.canPaste());
        // A rename conflict must not replace an existing file.
        put(src + "/existing.md", "preserve");
        QVERIFY(!ops.rename(path, "existing.md"));
        QCOMPARE(get(src + "/existing.md"), QByteArray("preserve"));
        QVERIFY(QFileInfo::exists(path));
    }

    void archiveRoundTripAndTraversal()
    {
        const QString bsdtar = QStandardPaths::findExecutable("bsdtar");
        QVERIFY2(!bsdtar.isEmpty(), "Install libarchive-tools for the archive regression test");
        QTemporaryDir d; QVERIFY(d.isValid());
        // Com o PZip instalado e padrão, o Fine entrega o pedido a ele e abre uma janela. Aqui se testa o motor do
        // próprio Fine: só as ferramentas dele ficam à vista.
        QTemporaryDir tools; QVERIFY(tools.isValid());
        QVERIFY(QFile::link(bsdtar, tools.filePath("bsdtar")));
        QVERIFY(QFile::link(QStandardPaths::findExecutable("tar"), tools.filePath("tar")));
        const QByteArray path = qgetenv("PATH");
        const auto restorePath = qScopeGuard([&path] { qputenv("PATH", path); });
        qputenv("PATH", QFile::encodeName(tools.path()));
        const auto src = d.filePath("source");
        const auto dst = d.filePath("destination");
        QVERIFY(QDir().mkdir(src)); QVERIFY(QDir().mkdir(dst));
        put(src + "/-name.txt", "archive content");
        QVERIFY(::symlink("-name.txt", b(src + "/link").c_str()) == 0);
        FileOperations ops;
        QSignalSpy finish(&ops, &FileOperations::finished);
        QSignalSpy errors(&ops, &FileOperations::errorOccurred);
        ops.compress({src});
        QTRY_COMPARE_WITH_TIMEOUT(finish.size(), 1, 10000);
        QVERIFY2(errors.isEmpty(), errors.isEmpty() ? "" : qPrintable(errors.first().first().toString()));
        const auto archive = d.filePath("source.zip");
        QVERIFY(QFileInfo::exists(archive));
        ops.extract(archive, dst);
        QTRY_COMPARE_WITH_TIMEOUT(finish.size(), 2, 10000);
        QVERIFY2(errors.isEmpty(), errors.isEmpty() ? "" : qPrintable(errors.first().first().toString()));
        const auto extracted = dst + "/source/source";
        QCOMPARE(get(extracted + "/-name.txt"), QByteArray("archive content"));
        QVERIFY(QFileInfo(extracted + "/link").isSymLink());
        QCOMPARE(get(src + "/-name.txt"), QByteArray("archive content"));

        // Create a disposable tar member with a relative path escaping its
        // staging directory. No path outside this test directory is targeted.
        const auto bad = d.filePath("bad.tar");
        put(d.filePath("sentinel"), "must not escape");
        put(d.filePath("escape.txt"), "preserve");
        QProcess tar;
        tar.setWorkingDirectory(d.path());
        tar.start("tar", {"-cf", bad, "--transform=s|^sentinel$|../../../escape.txt|", "sentinel"});
        QVERIFY(tar.waitForFinished(10000)); QCOMPARE(tar.exitCode(), 0);
        ops.extract(bad, dst);
        QTRY_COMPARE_WITH_TIMEOUT(finish.size(), 3, 10000);
        QVERIFY(!errors.isEmpty());
        QCOMPARE(get(d.filePath("escape.txt")), QByteArray("preserve"));
        QVERIFY(!QFileInfo::exists(dst + "/bad"));
        QVERIFY(QDir(dst).entryList({".fine-archive-*"}, QDir::Dirs | QDir::Hidden).isEmpty());
    }

    void workerCancelsAndKeepsSource()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        auto src = d.filePath("source"), dst = d.filePath("dest");
        QVERIFY(QDir().mkdir(src)); QVERIFY(QDir().mkdir(dst));
        for (int i = 0; i < 1000; ++i) put(src + "/" + QString::number(i), "data");
        FileOperations ops;
        QSignalSpy finish(&ops, &FileOperations::finished);
        QSignalSpy errors(&ops, &FileOperations::errorOccurred);
        ops.moveTo({src}, dst);
        ops.cancel();
        QTRY_COMPARE_WITH_TIMEOUT(finish.count(), 1, 10000);
        QVERIFY(!ops.busy());
        QVERIFY(!errors.isEmpty());
        QVERIFY(QFileInfo::exists(src + "/0"));
        QVERIFY(!QFileInfo::exists(dst + "/source"));
    }
};

QTEST_MAIN(SafetyTest)
#include "tst_safety.moc"
