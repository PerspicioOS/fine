#include "filemodel.h"
#include "fileoperations.h"
#include "apps.h"
#include "iconprovider.h"
#include "safefiles.h"
#include "tabmanager.h"
#include "places.h"
#include <fcntl.h>

#include <QAbstractItemModelTester>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>
#include <sys/stat.h>

namespace {
void write(const QString &path, const QByteArray &data = "data") {
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate) || file.write(data) != data.size())
        qFatal("fixture write failed");
}
QString name(int i) { return QStringLiteral("file_%1.txt").arg(i, 5, 10, QLatin1Char('0')); }
void files(const QString &dir, int count) {
    if (!QDir().mkpath(dir)) qFatal("fixture mkdir failed");
    for (int i = 0; i < count; ++i) write(QDir(dir).filePath(name(i)));
}
void waitReady(FileModel &model) {
    QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 15000);
}
}

class ModelTest : public QObject {
    Q_OBJECT
    QTemporaryDir m_home;
private slots:
    void initTestCase() {
        QVERIFY(m_home.isValid());
        qputenv("HOME", QFile::encodeName(m_home.path()));
        qputenv("XDG_DATA_HOME", QFile::encodeName(m_home.filePath("data")));
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(m_home.filePath("config")));
        qputenv("XDG_DATA_DIRS", QFile::encodeName(m_home.filePath("system-data")));
        qputenv("XDG_CONFIG_DIRS", QFile::encodeName(m_home.filePath("system-config")));
        // Use the real MIME database, not the host's installed applications.
        QVERIFY(QDir().mkpath(m_home.filePath("system-data")));
        QVERIFY(QFile::link("/usr/share/mime", m_home.filePath("system-data/mime")));
    }

    void sortingAndTabHistory() {
        QTemporaryDir d; QVERIFY(d.isValid());
        QVERIFY(QDir().mkdir(d.filePath("folder")));
        write(d.filePath("a.txt"), "11111111");
        write(d.filePath("b.png"), "1");
        write(d.filePath("c.txt"), "111");
        const timespec old[] = {{1000000000,0},{1000000000,0}};
        QVERIFY(::utimensat(AT_FDCWD, QFile::encodeName(d.filePath("c.txt")).constData(), old, 0) == 0);
        TabManager tabs;
        QVERIFY(tabs.current()->navigateAddress(d.path()));
        auto *first = tabs.current(); waitReady(*first);
        QAbstractItemModelTester tester(first, QAbstractItemModelTester::FailureReportingMode::QtTest);
        first->setSort(DirectoryReader::Size, false);
        QCOMPARE(first->nameAt(0), QString("folder"));
        QCOMPARE(first->nameAt(1), QString("b.png"));
        QCOMPARE(first->nameAt(3), QString("a.txt"));
        first->setSort(DirectoryReader::Size, true);
        QCOMPARE(first->nameAt(1), QString("a.txt"));
        first->setSort(DirectoryReader::Type, false);
        QCOMPARE(first->nameAt(1), QString("b.png"));
        first->setSort(DirectoryReader::Date, false);
        QCOMPARE(first->nameAt(1), QString("c.txt"));
        first->setFilter("txt");
        QCOMPARE(first->rowCount(), 2);
        tabs.saveState({{"selection", QStringList{d.filePath("c.txt")}}});
        QVERIFY(tabs.addTab(d.filePath("folder")));
        auto *second = tabs.current(); waitReady(*second);
        QVERIFY(second != first); QCOMPARE(second->filter(), QString());
        QCOMPARE(second->sortKey(), int(DirectoryReader::Name));
        QVERIFY(second->navigateAddress("..")); waitReady(*second);
        second->goBack(); waitReady(*second);
        QCOMPARE(second->path(), d.filePath("folder"));
        tabs.activate(0); waitReady(*first);
        QCOMPARE(first->path(), d.path()); QCOMPARE(first->filter(), QString("txt"));
        QCOMPARE(first->sortKey(), int(DirectoryReader::Date));
        QCOMPARE(tabs.state().value("selection").toStringList(), QStringList{d.filePath("c.txt")});
        QVERIFY(!first->navigateAddress(d.filePath("missing")));
        QCOMPARE(first->path(), d.path());
        tabs.closeTab(1); QCOMPARE(tabs.count(),1);
        tabs.closeTab(0); QCOMPARE(tabs.count(),1);
        Places places; QVERIFY(places.toggleFavorite(d.path()));
        QCOMPARE(places.favorites().size(), 1);
        Places reopened; QVERIFY(reopened.isFavorite(d.path()));
        reopened.removeFavorite(d.path()); QVERIFY(reopened.favorites().isEmpty());
    }
    void statusSummaryUsesVisibleMetadata() {
        QTemporaryDir d; QVERIFY(d.isValid());
        QVERIFY(QDir().mkdir(d.filePath("folder")));
        write(d.filePath("folder/ignored"), QByteArray(10000, 'x'));
        write(d.filePath("a.txt"), "abc");
        write(d.filePath("b.png"), "12345");
        FileModel model; model.setPath(d.path()); waitReady(model);
        auto totals = model.directorySummary();
        QCOMPARE(totals.value("files").toInt(), 2);
        QCOMPARE(totals.value("folders").toInt(), 1);
        QCOMPARE(totals.value("bytes").toULongLong(), 8ULL);
        const int a = model.indexOfPath(d.filePath("a.txt"));
        const int folder = model.indexOfPath(d.filePath("folder"));
        auto selected = model.selectionSummary({a, folder, a, -1, 99999});
        QCOMPARE(selected.value("count").toInt(), 2);
        QCOMPARE(selected.value("known").toInt(), 1);
        QCOMPARE(selected.value("bytes").toULongLong(), 3ULL);
        model.setFilter("a.txt");
        QCOMPARE(model.directorySummary().value("files").toInt(), 1);
        QCOMPARE(model.directorySummary().value("folders").toInt(), 0);
        QCOMPARE(model.directorySummary().value("bytes").toULongLong(), 3ULL);
        model.setFilter("");
        write(d.filePath("a.txt"), "123456789");
        model.refresh(); waitReady(model);
        QCOMPARE(model.directorySummary().value("bytes").toULongLong(), 14ULL);
    }
    void loadAndSearch_data() {
        QTest::addColumn<int>("count");
        QTest::newRow("1000") << 1000;
        QTest::newRow("10000") << 10000;
    }
    void loadAndSearch() {
        QFETCH(int, count);
        QTemporaryDir d; QVERIFY(d.isValid());
        files(d.path(), count);
        QVERIFY(QDir(d.path()).mkdir("folder"));
        write(d.filePath(".hidden"));
        FileModel model; waitReady(model);
        QSignalSpy insertions(&model, &QAbstractItemModel::rowsInserted);
        QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
        QSignalSpy loading(&model, &FileModel::loadingChanged);
        int first = -1, beats = 0;
        QTimer heartbeat;
        heartbeat.setInterval(1);
        connect(&heartbeat, &QTimer::timeout, &model, [&] { ++beats; });
        connect(&model, &FileModel::countChanged, &model, [&] {
            if (model.rowCount() > 0 && first < 0) first = model.rowCount();
        });
        heartbeat.start();
        QElapsedTimer timer; timer.start();
        model.setPath(d.path());
        const auto requestMs = timer.nsecsElapsed() / 1000000.0;
        QVERIFY(model.loading());
        QCOMPARE(model.rowCount(), 0);
        waitReady(model);
        QCOMPARE(model.rowCount(), count + 1);
        QCOMPARE(model.directorySummary().value("files").toInt(), count);
        QCOMPARE(model.directorySummary().value("bytes").toULongLong(), quint64(count)*4);
        QCOMPARE(model.nameAt(0), QString("folder"));
        QVERIFY(first > 0 && first < count);
        QVERIFY(insertions.count() > 1);
        QVERIFY(beats > 0);
        QCOMPARE(resets.count(), 1);
        qInfo() << "directory" << count << "request ms" << requestMs
                << "complete (QtTest polling) ms" << timer.elapsed() << "first batch" << first;
        loading.clear(); resets.clear();
        timer.restart();
        model.setFilter("file_000");
        QCOMPARE(model.rowCount(), 100);
        model.setFilter("FILE_00010");
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(model.nameAt(0), name(10));
        model.setFilter("");
        QCOMPARE(model.rowCount(), count + 1);
        qInfo() << "three filters ms" << timer.nsecsElapsed() / 1000000.0;
        QCOMPARE(loading.count(), 0);
        QCOMPARE(resets.count(), 0);
        model.setShowHidden(true);
        QCOMPARE(model.rowCount(), count + 2);
        QVERIFY(model.indexOfPath(d.filePath(".hidden")) >= 0);
        model.setShowHidden(false);
        QCOMPARE(model.rowCount(), count + 1);
        model.setSort(DirectoryReader::Name, true);
        QCOMPARE(model.nameAt(1), name(count-1));
        QCOMPARE(model.indexOfPath(d.filePath(name(10))), count-10);
        model.setSort(DirectoryReader::Name, false);
        // Editing the filter reads the snapshot, not a newly-created file.
        write(d.filePath("fresh.txt"));
        model.setFilter("fresh");
        QCOMPARE(model.rowCount(), 0);
        QVERIFY(!model.loading());
        model.refresh();
        waitReady(model);
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(model.pathAt(0), d.filePath("fresh.txt"));
    }

    void navigationCancelsStaleBatches_data() {
        QTest::addColumn<int>("count");
        QTest::newRow("1000") << 1000;
        QTest::newRow("10000") << 10000;
    }
    void navigationCancelsStaleBatches() {
        QFETCH(int, count);
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto a = d.filePath("a"), b = d.filePath("b"), c = d.filePath("c");
        files(a, count); files(b, 50); files(c, 73);
        FileModel model; waitReady(model);
        bool stale = false;
        connect(&model, &QAbstractItemModel::rowsInserted, &model, [&](const QModelIndex &, int first, int last) {
            for (int row = first; row <= last; ++row)
                if (!model.pathAt(row).startsWith(model.path() + "/")) stale = true;
        });
        for (int i = 0; i < 30; ++i) {
            model.setPath(a);
            QCoreApplication::processEvents();
            model.setPath(b);
        }
        model.setPath(c);
        model.setFilter("0001");
        waitReady(model);
        QCOMPARE(model.path(), c);
        int matching = 0;
        for (int i = 0; i < 73; ++i) if (name(i).contains("0001")) ++matching;
        QCOMPARE(model.rowCount(), matching);
        QVERIFY(!stale);
        for (int i = 0; i < model.rowCount(); ++i) QVERIFY(model.pathAt(i).startsWith(c + "/"));
        model.setFilter("");
        QCOMPARE(model.rowCount(), 73);
        model.goBack();
        waitReady(model);
        QCOMPARE(model.path(), b);
        QCOMPARE(model.rowCount(), 50);
        model.goForward();
        waitReady(model);
        QCOMPARE(model.path(), c);
        QCOMPARE(model.rowCount(), 73);
    }

    void incrementalRefresh() {
        QTemporaryDir d; QVERIFY(d.isValid());
        files(d.path(), 50);
        FileModel model; waitReady(model);
        QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
        model.setPath(d.path()); waitReady(model);
        QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
        QSignalSpy inserts(&model, &QAbstractItemModel::rowsInserted);
        QSignalSpy removes(&model, &QAbstractItemModel::rowsRemoved);
        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        const QString kept = d.filePath(name(20));
        QPersistentModelIndex selected(model.index(model.indexOfPath(kept)));
        write(d.filePath("aaa.txt"));
        QVERIFY(QFile::remove(d.filePath(name(30))));
        write(kept, QByteArray(100, 'x'));
        QTRY_VERIFY_WITH_TIMEOUT(model.indexOfPath(d.filePath("aaa.txt")) >= 0, 10000);
        waitReady(model);
        QCOMPARE(model.rowCount(), 50);
        QVERIFY(selected.isValid());
        QCOMPARE(selected.data(FileModel::PathRole).toString(), kept);
        QCOMPARE(model.indexOfPath(kept), selected.row());
        QCOMPARE(inserts.count(), 1);
        QCOMPARE(removes.count(), 1);
        QVERIFY(changed.count() >= 1);
        QCOMPARE(resets.count(), 0);
        inserts.clear(); removes.clear(); changed.clear();
        model.refresh(); waitReady(model);
        QCOMPARE(inserts.count(), 0);
        QCOMPARE(removes.count(), 0);
        QCOMPARE(changed.count(), 0);
        QCOMPARE(resets.count(), 0);
        // Refresh request while a scan is active must not be lost.
        model.refresh();
        write(d.filePath("last.txt"));
        model.refresh(); waitReady(model);
        QVERIFY(model.indexOfPath(d.filePath("last.txt")) >= 0);
        QCOMPARE(model.rowCount(), 51);
    }

    void destructionWhileLoading() {
        QTemporaryDir d; QVERIFY(d.isValid());
        files(d.path(), 10000);
        auto model = std::make_unique<FileModel>();
        model->setPath(d.path());
        QVERIFY(model->loading());
        QElapsedTimer timer; timer.start();
        model.reset();
        QVERIFY(timer.elapsed() < 5000);
    }

    void sameMountMoveRetainsValidation() {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto source = d.filePath("source"), dest = d.filePath("dest");
        files(source, 1000); QVERIFY(QDir().mkdir(dest));
        const auto before = SafeFiles::identity(QFile::encodeName(source).toStdString());
        FileOperations ops;
        QSignalSpy done(&ops, &FileOperations::finished);
        QSignalSpy errors(&ops, &FileOperations::errorOccurred);
        const auto fifo = source + "/fifo";
        QVERIFY(::mkfifo(QFile::encodeName(fifo).constData(), 0600) == 0);
        ops.moveTo({source}, dest);
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 1, 10000);
        QVERIFY(!errors.isEmpty());
        QVERIFY(QFileInfo::exists(source));
        QVERIFY(!QFileInfo::exists(dest + "/source"));
        QVERIFY(QFile::remove(fifo));
        QVERIFY(QFile::link(source + "/" + name(1), source + "/link"));
        errors.clear();
        ops.moveTo({source}, dest);
        QTRY_COMPARE_WITH_TIMEOUT(done.count(), 2, 10000);
        QVERIFY(errors.isEmpty());
        QVERIFY(!QFileInfo::exists(source));
        QVERIFY(QFileInfo(dest + "/source/link").isSymLink());
        QVERIFY(SafeFiles::sameObject(before, SafeFiles::identity(QFile::encodeName(dest + "/source").toStdString())));
    }

    void boundedAndInvalidatedCaches() {
        const auto applications = m_home.filePath("data/applications");
        QVERIFY(QDir().mkpath(applications));
        const auto desktop = applications + "/fine-test.desktop";
        const QByteArray base = "[Desktop Entry]\nType=Application\nName=";
        write(desktop, base + "Test A\nExec=/bin/true %f\nMimeType=text/plain;\n");
        Apps apps;
        QCOMPARE(apps.allApps().size(), 1);
        QCOMPARE(apps.allApps().first().toMap().value("name").toString(), QString("Test A"));
        const auto txt = m_home.filePath("text.txt");
        write(txt);
        QCOMPARE(apps.appsFor(txt).size(), 1);
        write(desktop, base + "Test B\nExec=/bin/true %f\nMimeType=text/plain;\n");
        QTRY_COMPARE_WITH_TIMEOUT(apps.allApps().first().toMap().value("name").toString(),
                                  QString("Test B"), 3000);
        QCOMPARE(apps.appsFor(txt).first().toMap().value("name").toString(), QString("Test B"));
        QVERIFY(QFile::remove(desktop));
        QTRY_COMPARE_WITH_TIMEOUT(apps.allApps().size(), 0, 3000);
        QCOMPARE(apps.appsFor(txt).size(), 0);

        // The mock exercises cache/query counts without changing real MIME defaults.
        const auto configDir = m_home.filePath("config");
        QVERIFY(QDir().mkpath(configDir));
        const auto fakeBin = m_home.filePath("bin");
        QVERIFY(QDir().mkpath(fakeBin));
        const auto executable = fakeBin + "/xdg-mime";
        write(executable, "#!/bin/sh\nprintf x >> \"$HOME/query-count\"\ncat \"$XDG_CONFIG_HOME/mimeapps.list\"\n");
        QVERIFY(QFile::setPermissions(executable, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
        const auto pathBefore = qgetenv("PATH");
        qputenv("PATH", QFile::encodeName(fakeBin) + ":" + pathBefore);
        write(configDir + "/mimeapps.list", "a.desktop\n");
        QCOMPARE(Apps::defaultAppId("text/plain"), QString("a.desktop"));
        QCOMPARE(Apps::defaultAppId("text/plain"), QString("a.desktop"));
        QCOMPARE(QFileInfo(m_home.filePath("query-count")).size(), 1);
        write(configDir + "/mimeapps.list", "b.desktop\n");
        QTRY_COMPARE_WITH_TIMEOUT(Apps::defaultAppId("text/plain"), QString("b.desktop"), 3000);
        QVERIFY(QFileInfo(m_home.filePath("query-count")).size() >= 2);
        qputenv("PATH", pathBefore);

        IconProvider icons;
        QSize actual;
        for (int i = 0; i < 400; ++i) {
            const auto pix = icons.requestPixmap(QStringLiteral("missing-%1").arg(i), &actual, QSize(144, 144));
            QVERIFY(!pix.isNull());
        }
        QVERIFY(icons.cacheCost() > 0);
        QVERIFY(icons.cacheCost() <= 6144);
        const auto revision = icons.revision();
        QEvent event(QEvent::ThemeChange);
        QCoreApplication::sendEvent(qApp, &event);
        QVERIFY(icons.revision() > revision);
        QCOMPARE(icons.cacheCost(), qsizetype(0));
    }
};
QTEST_MAIN(ModelTest)
#include "tst_model.moc"
