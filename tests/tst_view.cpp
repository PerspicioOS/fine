#include "filemodel.h"
#include "draghelper.h"
#include "iconprovider.h"
#include "tabmanager.h"
#include "places.h"
#include "fileoperations.h"
#include "devices.h"
#include "preferences.h"
#include "apps.h"
#include "terminallauncher.h"
#include "thumbnails.h"
#include "fileproperties.h"
#include <QClipboard>
#include <QElapsedTimer>
#include <QDir>
#include <QFile>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QJSValue>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QtTest>
#include <sys/stat.h>

class ViewTest : public QObject {
    Q_OBJECT
private slots:
    void initTestCase() {
        qmlRegisterType<DragHelper>("Fine", 1, 0, "DragHelper");
        qmlRegisterType<FileModel>("Fine", 1, 0, "FileModel");
        qmlRegisterType<TabManager>("Fine", 1, 0, "TabManager");
        qmlRegisterType<Places>("Fine", 1, 0, "Places");
        qmlRegisterType<FileOperations>("Fine", 1, 0, "FileOperations");
        qmlRegisterType<Devices>("Fine", 1, 0, "Devices");
        qmlRegisterType<Preferences>("Fine", 1, 0, "Preferences");
        qmlRegisterType<Apps>("Fine", 1, 0, "Apps");
        qmlRegisterType<TerminalLauncher>("Fine", 1, 0, "TerminalLauncher");
        qmlRegisterType<ThumbnailService>("Fine", 1, 0, "ThumbnailService");
        qmlRegisterType<ThumbnailItem>("Fine", 1, 0, "ThumbnailItem");
        qmlRegisterType<FileProperties>("Fine", 1, 0, "FileProperties");
    }
    // fine --select: a janela abre na pasta, com o item escolhido e à vista
    void startSelection_data() {
        QTest::addColumn<QString>("folder");
        QTest::addColumn<QString>("name");
        QTest::addColumn<bool>("found");
        QTest::newRow("last of many") << "/many" << "z \"last\" $(x) %f 'é'.txt" << true;
        QTest::newRow("home folder") << "" << "sample.txt" << true;
        QTest::newRow("folder") << "" << "many" << true;
        QTest::newRow("missing") << "/many" << "gone.txt" << false;
        QTest::newRow("hidden") << "/many" << ".hidden" << false;
    }
    void startSelection() {
        QFETCH(QString, folder); QFETCH(QString, name); QFETCH(bool, found);
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto home = d.filePath("home");
        QVERIFY(QDir().mkpath(home + "/many"));
        const auto touch = [](const QString &path) { QFile f(path); return f.open(QIODevice::WriteOnly); };
        for (int i = 0; i < 400; ++i) QVERIFY(touch(home + QStringLiteral("/many/file %1.txt").arg(i)));
        QVERIFY(touch(home + "/many/z \"last\" $(x) %f 'é'.txt") && touch(home + "/many/.hidden") && touch(home + "/sample.txt"));
        qputenv("HOME", QFile::encodeName(home));
        qputenv("XDG_DATA_HOME", QFile::encodeName(d.filePath("data")));
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(d.filePath("config")));
        QQmlEngine engine;
        auto imports = engine.importPathList();
        imports.removeAll(QCoreApplication::applicationDirPath());
        engine.setImportPathList(imports);
        auto *icons = new IconProvider;
        engine.addImageProvider("icon", icons);
        engine.rootContext()->setContextProperty("fineIcons", icons);
        engine.rootContext()->setContextProperty("startPath", home + folder);
        engine.rootContext()->setContextProperty("startSelection", home + folder + u'/' + name);
        QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(FINE_QML_DIR "/Main.qml")));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        auto *model = root->findChild<TabManager *>()->current();
        auto *view = root->findChild<QObject *>("fineFileView"); QVERIFY(view);
        QTRY_VERIFY_WITH_TIMEOUT(!model->loading() && model->rowCount() > 0, 10000);
        QTRY_COMPARE(root->property("pendingFolder").toString(), QString());
        QCOMPARE(model->path(), home + folder);
        const int row = model->indexOfPath(home + folder + u'/' + name);
        const auto selection = view->property("selection").toList();
        QCOMPARE(row >= 0, found);
        if (!found) { QVERIFY(selection.isEmpty()); return; }
        QCOMPARE(selection, QVariantList{row});
        auto *list = view->property("activeView").value<QQuickItem *>(); QVERIFY(list);
        const auto visible = [&] {
            QQuickItem *item = nullptr;
            QMetaObject::invokeMethod(list, "itemAtIndex", Q_RETURN_ARG(QQuickItem *, item), Q_ARG(int, row));
            const qreal y = list->property("contentY").toReal();
            return item && item->y() >= y - 1 && item->y() + item->height() <= y + list->height() + 1;
        };
        QTRY_VERIFY(visible());
    }
    void mainWindowTabsAndLocation() {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto home = d.filePath("home"), nested = home + "/nested";
        QVERIFY(QDir().mkpath(nested));
        QFile f(home + "/sample.txt"); QVERIFY(f.open(QIODevice::WriteOnly)); f.close();
        qputenv("HOME", QFile::encodeName(home));
        qputenv("XDG_DATA_HOME", QFile::encodeName(d.filePath("data")));
        qputenv("XDG_CONFIG_HOME", QFile::encodeName(d.filePath("config")));
        QQmlEngine engine;
        auto imports = engine.importPathList();
        imports.removeAll(QCoreApplication::applicationDirPath());
        engine.setImportPathList(imports);
        auto *icons = new IconProvider;
        engine.addImageProvider("icon", icons);
        engine.rootContext()->setContextProperty("fineIcons", icons);
        engine.rootContext()->setContextProperty("startPath", home);
        engine.rootContext()->setContextProperty("startSelection", QString());
        QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(FINE_QML_DIR "/Main.qml")));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        auto *window = qobject_cast<QQuickWindow *>(root.get()); QVERIFY(window);
        auto *tabs = root->findChild<TabManager *>(); QVERIFY(tabs);
        auto *view = root->findChild<QObject *>("fineFileView"); QVERIFY(view);
        auto *location = root->findChild<QObject *>("fineLocation"); QVERIFY(location);
        auto *first = tabs->current();
        QTRY_VERIFY_WITH_TIMEOUT(!first->loading(), 10000);
        QCOMPARE(first->path(), home);

        // The breadcrumb bar and its editor must use the same search-field
        // dimensions, radius and translucent colors in both UI schemes.
        auto *search = root->findChild<QQuickItem *>("fineSearch"); QVERIFY(search);
        auto *editor = location->findChild<QQuickItem *>("fineLocationEditor"); QVERIFY(editor);
        auto *theme = engine.singletonInstance<QObject *>("Perspicio.UI", "Theme"); QVERIFY(theme);
        const auto background = [](QObject *field) { return field->property("background").value<QObject *>(); };
        QVERIFY(background(search)); QVERIFY(background(editor));
        for (const auto &scheme : {QStringLiteral("light"), QStringLiteral("dark")}) {
            QVERIFY(theme->setProperty("scheme", scheme));
            QTRY_COMPARE(location->property("height").toReal(), search->height());
            QCOMPARE(location->property("radius").toReal(), background(search)->property("radius").toReal());
            QCOMPARE(location->property("color").value<QColor>(), background(search)->property("color").value<QColor>());
            QCOMPARE(background(editor)->property("radius").toReal(), background(search)->property("radius").toReal());
            QCOMPARE(background(editor)->property("color").value<QColor>(), background(search)->property("color").value<QColor>());
        }
        QVERIFY(theme->setProperty("scheme", QStringLiteral("system")));

        // Click the restored toolbar button in both directions.
        auto *toggle = root->findChild<QQuickItem *>("fineViewModeToggle"); QVERIFY(toggle);
        QTRY_VERIFY(toggle->isVisible() && toggle->width() > 0);
        const bool wasGrid = view->property("gridMode").toBool();
        QCOMPARE(toggle->property("glyph").toString(), wasGrid ? QStringLiteral("☰") : QStringLiteral("▦"));
        auto clickItem = [window](QQuickItem *item) {
            const auto center = item->mapToScene(QPointF(item->width()/2, item->height()/2));
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center.toPoint());
        };
        clickItem(toggle);
        QTRY_COMPARE(view->property("gridMode").toBool(), !wasGrid);
        QCOMPARE(toggle->property("glyph").toString(), wasGrid ? QStringLiteral("▦") : QStringLiteral("☰"));
        clickItem(toggle);
        QTRY_COMPARE(view->property("gridMode").toBool(), wasGrid);

        // Navigate by clicking the parent segment, not by calling the model.
        QVERIFY(first->navigateAddress(nested));
        QTRY_VERIFY_WITH_TIMEOUT(!first->loading(), 10000);
        const auto locateSegment = [&]() -> QQuickItem * {
            QList<QQuickItem *> items{qobject_cast<QQuickItem *>(location)};
            while (!items.isEmpty()) {
                auto *item = items.takeLast();
                if (item->objectName() == "finePathSegment" && item->property("address").toString() == home)
                    return item;
                items.append(item->childItems());
            }
            return nullptr;
        };
        QTRY_VERIFY(locateSegment());
        QTest::qWait(80); // allow the scroll-to-end call to position breadcrumbs
        clickItem(locateSegment());
        QTRY_COMPARE(first->path(), home);
        QTRY_VERIFY_WITH_TIMEOUT(!first->loading(), 10000);
        // A free area of the address bar opens the same editor as Ctrl+L.
        window->resize(1280, 660);
        QTest::qWait(80);
        const auto *bar = qobject_cast<QQuickItem *>(location);
        QVERIFY(bar);
        QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                           bar->mapToScene(QPointF(bar->width()-12, bar->height()/2)).toPoint());
        QTRY_VERIFY(location->property("editing").toBool());
        QTRY_VERIFY(editor->hasActiveFocus());
        QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
        QTRY_COMPARE(editor->property("selectedText").toString(), home);
        QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier);
        QTRY_COMPARE(QGuiApplication::clipboard()->text(), home);
        QTest::keyClick(window, Qt::Key_X, Qt::ControlModifier);
        QTRY_COMPARE(editor->property("text").toString(), QString());
        QTest::keyClick(window, Qt::Key_V, Qt::ControlModifier);
        QTRY_COMPARE(editor->property("text").toString(), home);
        auto *addressMenu = location->findChild<QObject *>("fineAddressMenu"); QVERIFY(addressMenu);
        QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier,
                           editor->mapToScene(QPointF(editor->width()/2, editor->height()/2)).toPoint());
        QTRY_VERIFY(addressMenu->property("opened").toBool());
        QVERIFY(QMetaObject::invokeMethod(addressMenu, "close"));
        QTRY_VERIFY(!addressMenu->property("opened").toBool());
        QGuiApplication::clipboard()->setText(nested);
        QTest::keyClick(window, Qt::Key_A, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_V, Qt::ControlModifier);
        QTest::keyClick(window, Qt::Key_Return);
        QTRY_COMPARE(first->path(), nested);
        QTRY_VERIFY(!location->property("editing").toBool());
        QVERIFY(first->navigateAddress(home));
        QTRY_VERIFY_WITH_TIMEOUT(!first->loading(), 10000);
        first->setFilter("sample");
        QVERIFY(view->setProperty("selection", QVariantList{0}));
        auto *status = root->findChild<QObject *>("fineStatusBar"); QVERIFY(status);
        QTRY_COMPARE(first->selectionSummary({0}).value("count").toInt(), 1);
        auto summary = [](QObject *object, const char *key) {
            const QVariant value = object->property(key);
            return value.canConvert<QJSValue>() ? value.value<QJSValue>().toVariant().toMap() : value.toMap();
        };
        QTRY_COMPARE(summary(status, "selected").value("count").toInt(), 1);
        QTest::keyClick(window, Qt::Key_Return, Qt::AltModifier);
        auto *properties = root->findChild<QObject *>("fineProperties"); QVERIFY(properties);
        QTRY_VERIFY(properties->property("opened").toBool());
        QTRY_VERIFY(!properties->property("loading").toBool());
        QCOMPARE(properties->property("details").toMap().value("name").toString(), QString("sample.txt"));
        QVERIFY(QMetaObject::invokeMethod(properties, "close"));
        QTRY_VERIFY(!properties->property("opened").toBool());
        auto *prefs = root->findChild<Preferences *>(); QVERIFY(prefs);
        auto *thumbnailsToggle = root->findChild<QObject *>("fineThumbnailToggle"); QVERIFY(thumbnailsToggle);
        const bool oldPreview = prefs->showThumbnails();
        QVERIFY(QMetaObject::invokeMethod(thumbnailsToggle, "triggered"));
        QTRY_COMPARE(prefs->showThumbnails(), !oldPreview);
        Preferences saved;
        QCOMPARE(saved.showThumbnails(), !oldPreview);
        QVERIFY(QMetaObject::invokeMethod(thumbnailsToggle, "triggered"));
        QTRY_COMPARE(prefs->showThumbnails(), oldPreview);
        QTest::keyClick(window, Qt::Key_T, Qt::ControlModifier);
        QTRY_COMPARE(tabs->count(), 2);
        auto *second = tabs->current();
        QVERIFY(second != first);
        QCOMPARE(second->filter(), QString());
        QVERIFY(second->navigateAddress(nested));
        QTRY_VERIFY_WITH_TIMEOUT(!second->loading(), 10000);
        QTest::keyClick(window, Qt::Key_Tab, Qt::ControlModifier);
        QTRY_COMPARE(tabs->current(), first);
        QTRY_COMPARE(first->filter(), QString("sample"));
        QTRY_COMPARE(view->property("selection").toList(), QVariantList{0});
        QTest::keyClick(window, Qt::Key_L, Qt::ControlModifier);
        QTRY_VERIFY(location->property("editing").toBool());
        QTRY_VERIFY(editor->hasActiveFocus());

        QCOMPARE(editor->height(), search->height());
        QCOMPARE(editor->property("text").toString(), home);
        QTest::keyClick(window, Qt::Key_Escape);
        QTRY_VERIFY(!location->property("editing").toBool());
        auto *picker = root->findChild<QObject *>("fineDirectoryPicker"); QVERIFY(picker);
        QVERIFY(QMetaObject::invokeMethod(root.get(), "startPicker", Q_ARG(QVariant, QVariant("copy"))));
        QTRY_VERIFY(picker->property("opened").toBool());
        QCOMPARE(picker->property("folder").toString(), home);
        QVERIFY(QMetaObject::invokeMethod(picker, "close"));
        QTRY_VERIFY(!picker->property("opened").toBool());
        auto *about = root->findChild<QObject *>("fineAbout"); QVERIFY(about);
        QVERIFY(QMetaObject::invokeMethod(about, "open"));
        QTRY_VERIFY(about->property("opened").toBool());
        QVERIFY(QMetaObject::invokeMethod(about, "close"));
        QTRY_VERIFY(!about->property("opened").toBool());
        auto *special = root->findChild<QObject *>("fineSpecialDialog"); QVERIFY(special);
        auto *result = root->findChild<QObject *>("fineOperationResult"); QVERIFY(result);
        auto *ops = root->findChild<FileOperations *>(); QVERIFY(ops);
        const auto pipe = home + "/pipe";
        QVERIFY(::mkfifo(QFile::encodeName(pipe).constData(), 0600) == 0);
        ops->copyTo({pipe}, nested);
        QTRY_VERIFY(special->property("opened").toBool());
        QCOMPARE(special->property("path").toString(), pipe);
        QVERIFY(special->property("kind").toString().contains("FIFO"));
        QVERIFY(QMetaObject::invokeMethod(special, "choose", Q_ARG(QVariant, QVariant("skip"))));
        QTRY_VERIFY_WITH_TIMEOUT(!ops->busy(), 10000);
        QTRY_VERIFY(result->property("opened").toBool());
        QVERIFY(result->property("message").toString().contains(pipe));
        QVERIFY(QMetaObject::invokeMethod(result, "close"));
        QTRY_VERIFY(!result->property("opened").toBool());
        QTest::keyClick(window, Qt::Key_W, Qt::ControlModifier);
        QTRY_COMPARE(tabs->count(), 1);
        QCOMPARE(tabs->current()->path(), nested);
    }
    void thumbnailsPrioritizeVisibleDelegates() {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto dir = d.filePath("pictures"); QVERIFY(QDir().mkpath(dir));
        QImage sample(64, 64, QImage::Format_RGB32); sample.fill(Qt::red);
        const auto seed = d.filePath("seed.png"); QVERIFY(sample.save(seed));
        for (int i = 0; i < 1000; ++i)
            QVERIFY(QFile::copy(seed, dir + QStringLiteral("/image_%1.png").arg(i, 4, 10, QLatin1Char('0'))));
        qputenv("XDG_DATA_HOME", QFile::encodeName(d.filePath("data")));
        FileModel model; model.setPath(dir); QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 10000);
        QCOMPARE(model.rowCount(), 1000);
        ThumbnailService service;
        QQmlEngine engine;
        auto imports = engine.importPathList();
        imports.removeAll(QCoreApplication::applicationDirPath());
        engine.setImportPathList(imports);
        auto *icons = new IconProvider;
        engine.addImageProvider("icon", icons);
        engine.rootContext()->setContextProperty("fineIcons", icons);
        QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(FINE_QML_DIR "/FileView.qml")));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> root(component.createWithInitialProperties({
            {"model", QVariant::fromValue(&model)}, {"thumbnailService", QVariant::fromValue(&service)},
            {"showThumbnails", true}, {"gridMode", true}
        }));
        QVERIFY2(root, qPrintable(component.errorString()));
        QQuickWindow window;
        window.resize(650, 420);
        auto *item = qobject_cast<QQuickItem *>(root.get()); QVERIFY(item);
        item->setParentItem(window.contentItem()); item->setSize(QSizeF(650, 420));
        QElapsedTimer timer; timer.start(); window.show();
        QTRY_VERIFY_WITH_TIMEOUT(service.decodeCount() > 0, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(service.pendingCount() == 0 && service.runningCount() == 0, 10000);
        const auto first = service.decodeCount();
        QVERIFY2(first < 100, qPrintable(QString::number(first)));
        qInfo() << "1000-image grid initial visible decodes:" << first << "elapsed ms:" << timer.elapsed();
        auto *grid = root->findChild<QObject *>("fineGrid"); QVERIFY(grid);
        QVERIFY(QMetaObject::invokeMethod(grid, "positionViewAtEnd"));
        QTRY_VERIFY_WITH_TIMEOUT(service.decodeCount() > first, 10000);
        QTRY_VERIFY_WITH_TIMEOUT(service.pendingCount() == 0 && service.runningCount() == 0, 10000);
        QVERIFY(service.decodeCount() < 200);
        QVERIFY(root->setProperty("showThumbnails", false));
        QTRY_COMPARE(service.pendingCount(), 0);
        const auto count = service.decodeCount();
        QVERIFY(QMetaObject::invokeMethod(grid, "positionViewAtBeginning"));
        QTest::qWait(100);
        QCOMPARE(service.decodeCount(), count);
        QVERIFY(root->setProperty("gridMode", false));
        QTRY_VERIFY(root->findChild<QObject *>("fineList"));
        QVERIFY(root->setProperty("showThumbnails", true));
        QTRY_VERIFY_WITH_TIMEOUT(([&] {
            QList<QQuickItem *> items{qobject_cast<QQuickItem *>(root.get())};
            while (!items.isEmpty()) {
                auto *item=items.takeLast();
                if (auto *thumb=qobject_cast<ThumbnailItem *>(item); thumb && thumb->ready()) return true;
                items.append(item->childItems());
            }
            return false;
        }()),10000);
        QTRY_VERIFY_WITH_TIMEOUT(service.pendingCount() == 0 && service.runningCount() == 0, 10000);
        QVERIFY(service.decodeCount() - count < 100);
        item->setParentItem(nullptr);
    }
    void thumbnailMemoryCycles() {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto home=d.filePath("home"), first=d.filePath("first"), second=d.filePath("second");
        QVERIFY(QDir().mkpath(home)); QVERIFY(QDir().mkpath(first)); QVERIFY(QDir().mkpath(second));
        QImage pattern(3000,2000,QImage::Format_RGB32);
        for(int y=0;y<pattern.height();++y) {
            auto *line=reinterpret_cast<QRgb *>(pattern.scanLine(y));
            for(int x=0;x<pattern.width();++x) line[x]=qRgb(y%256,x%256,(y+x)%256);
        }
        const auto jpeg=d.filePath("seed.jpg"), png=d.filePath("seed.png");
        QVERIFY(pattern.save(jpeg,"JPEG",92)); QVERIFY(pattern.save(png,"PNG"));
        pattern=QImage();
        for(const auto &dir:{first,second}) for (int i=0;i<200;++i)
            QVERIFY(QFile::copy(i%2?png:jpeg,dir+QStringLiteral("/%1%2").arg(i,4,10,QLatin1Char('0')).arg(i%2?".png":".jpg")));
        qputenv("HOME",QFile::encodeName(home));
        qputenv("XDG_DATA_HOME",QFile::encodeName(d.filePath("data")));
        qputenv("XDG_CONFIG_HOME",QFile::encodeName(d.filePath("config")));
        auto pss=[] {
            QFile f("/proc/self/smaps_rollup");
            if (!f.open(QIODevice::ReadOnly)) return -1.0;
            const auto lines=f.readAll().split('\n');
            for (const auto &line:lines)
                if (line.startsWith("Pss:")) return line.simplified().split(' ').at(1).toDouble()/1024.;
            return -1.0;
        };
        QQmlEngine engine;
        auto imports=engine.importPathList(); imports.removeAll(QCoreApplication::applicationDirPath()); engine.setImportPathList(imports);
        auto *icons=new IconProvider;
        engine.addImageProvider("icon",icons);
        engine.rootContext()->setContextProperty("fineIcons",icons);
        engine.rootContext()->setContextProperty("startPath",home);
        QQmlComponent component(&engine,QUrl::fromLocalFile(QStringLiteral(FINE_QML_DIR "/Main.qml")));
        QVERIFY2(component.isReady(),qPrintable(component.errorString()));
        std::unique_ptr<QObject> root(component.create()); QVERIFY2(root,qPrintable(component.errorString()));
        auto *window=qobject_cast<QQuickWindow *>(root.get()); QVERIFY(window);
        window->resize(1040,660);
        auto *tabs=root->findChild<TabManager *>(); QVERIFY(tabs);
        auto *prefs=root->findChild<Preferences *>(); QVERIFY(prefs);
        auto *service=root->findChild<ThumbnailService *>(); QVERIFY(service);
        auto *view=root->findChild<QQuickItem *>("fineFileView"); QVERIFY(view);
        prefs->setGridMode(true); prefs->setIconSize(60); prefs->setShowThumbnails(false);
        auto *model=tabs->current(); QVERIFY(model->navigateAddress(first)); QTRY_VERIFY(!model->loading());
        QTest::qWait(1800);
        QVERIFY2(pss()>0,"/proc/self/smaps_rollup PSS unavailable");
        qInfo() << "thumbnail cycle PSS disabled MiB" << pss();
        const auto ready=[&] {
            int n=0;
            QList<QQuickItem *> items{view};
            while (!items.isEmpty()) {
                auto *item=items.takeLast();
                if (auto *thumb=qobject_cast<ThumbnailItem *>(item); thumb && thumb->ready()) ++n;
                items.append(item->childItems());
            }
            return n;
        };
        QElapsedTimer timer; timer.start();
        prefs->setShowThumbnails(true);
        QTRY_VERIFY_WITH_TIMEOUT(ready()>0 && service->runningCount()==0 && service->pendingCount()==0,20000);
        qInfo() << "thumbnail cycle initial visible ms" << timer.elapsed() << "ready" << ready()
                << "decodes" << service->decodeCount();
        QTest::qWait(1800);
        qInfo() << "thumbnail cycle enabled MiB" << pss();
        quint64 warm=0;
        for (int cycle=0;cycle<8;++cycle) {
            QVERIFY(model->navigateAddress(cycle%2?first:second)); QTRY_VERIFY(!model->loading());
            auto *grid=view->findChild<QObject *>("fineGrid"); QVERIFY(grid);
            QTest::qWait(100);
            QVERIFY(QMetaObject::invokeMethod(grid,"positionViewAtEnd"));
            QTest::qWait(150);
            QTRY_VERIFY_WITH_TIMEOUT(ready()>0 && service->runningCount()==0 && service->pendingCount()==0,20000);
            QVERIFY(QMetaObject::invokeMethod(grid,"positionViewAtBeginning"));
            QTest::qWait(150);
            QTRY_VERIFY_WITH_TIMEOUT(ready()>0 && service->runningCount()==0 && service->pendingCount()==0,20000);
            QTest::qWait(1800);
            qInfo() << "thumbnail cycle" << cycle+1 << "PSS MiB" << pss()
                    << "cache KiB" << service->cacheCostKiB() << "decodes" << service->decodeCount();
            if (cycle==3) warm=service->decodeCount();
        }
        // Repeatedly visiting the same visible positions should be warm.
        QCOMPARE(service->decodeCount(),warm);
        prefs->setShowThumbnails(false);
        QTRY_COMPARE(ready(),0); QTest::qWait(1800);
        qInfo() << "thumbnail cycle disabled after MiB" << pss() << "cache KiB" << service->cacheCostKiB();
    }
    void singleViewAndSelection() {
        QTemporaryDir d; QVERIFY(d.isValid());
        QVERIFY(QDir().mkpath(d.filePath("home")));
        qputenv("HOME", QFile::encodeName(d.filePath("home")));
        qputenv("XDG_DATA_HOME", QFile::encodeName(d.filePath("data")));
        const auto folder = d.filePath("folder");
        QVERIFY(QDir().mkpath(folder));
        for (int i = 0; i < 1000; ++i) {
            QFile f(folder + QStringLiteral("/file_%1.txt").arg(i, 4, 10, QLatin1Char('0')));
            QVERIFY(f.open(QIODevice::WriteOnly));
        }
        const QString literalName = "<b>literal.txt";
        QFile literal(folder + "/" + literalName); QVERIFY(literal.open(QIODevice::WriteOnly)); literal.close();
        FileModel model;
        model.setPath(folder);
        QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 10000);
        QQmlEngine engine;
        // The real application has compiled resources. This test loads the
        // same QML files directly; ignore the main build's resource qmldir.
        auto imports = engine.importPathList();
        imports.removeAll(QCoreApplication::applicationDirPath());
        engine.setImportPathList(imports);
        auto *icons = new IconProvider;
        engine.addImageProvider("icon", icons);
        engine.rootContext()->setContextProperty("fineIcons", icons);
        QQmlComponent component(&engine, QUrl::fromLocalFile(QStringLiteral(FINE_QML_DIR "/FileView.qml")));
        QVERIFY2(component.isReady(), qPrintable(component.errorString()));
        std::unique_ptr<QObject> root(component.createWithInitialProperties({
            {"model", QVariant::fromValue(&model)}, {"gridMode", true}
        }));
        QVERIFY2(root, qPrintable(component.errorString()));
        QQuickWindow window;
        window.resize(800, 600);
        auto *item = qobject_cast<QQuickItem *>(root.get());
        QVERIFY(item);
        item->setParentItem(window.contentItem());
        item->setSize(QSizeF(800, 600));
        window.show();
        auto literalLabel = [&]() -> QObject * {
            QList<QQuickItem *> items{item};
            while (!items.isEmpty()) {
                auto *child = items.takeLast();
                if (child->property("text").toString() == literalName
                    && child->property("textFormat").isValid()) return child;
                items.append(child->childItems());
            }
            return nullptr;
        };
        QTRY_VERIFY(root->findChild<QObject *>("fineGrid"));
        QVERIFY(!root->findChild<QObject *>("fineList"));
        QTRY_VERIFY(literalLabel());
        QCOMPARE(literalLabel()->property("textFormat").toInt(), int(Qt::PlainText));
        QVERIFY(root->setProperty("gridMode", false));
        QTRY_VERIFY(root->findChild<QObject *>("fineList"));
        QTRY_VERIFY(!root->findChild<QObject *>("fineGrid"));
        auto *list = root->findChild<QObject *>("fineList");
        QTRY_VERIFY(literalLabel());
        QCOMPARE(literalLabel()->property("textFormat").toInt(), int(Qt::PlainText));
        // Scroll into the middle. The top visible path should remain in view
        // when an entry sorting before it is inserted.
        QVERIFY(list->setProperty("contentY", 500 * 46.0));
        QTest::qWait(100);
        const auto beforeY = list->property("contentY").toDouble();
        QVERIFY(beforeY > 1000);
        auto viewport = [&]() {
            QVariant output;
            if (!QMetaObject::invokeMethod(root.get(), "rememberViewport",
                Q_RETURN_ARG(QVariant, output), Q_ARG(QVariant, QVariant::fromValue(list))))
                return QVariantMap{};
            return output.canConvert<QJSValue>() ? output.value<QJSValue>().toVariant().toMap() : output.toMap();
        };
        const auto originalViewport = viewport();
        QVERIFY(!originalViewport.value("path").toString().isEmpty());
        const QString selected = model.pathAt(510);
        const QString anchor = model.pathAt(511);
        QVERIFY(root->setProperty("selection", QVariantList{510, 511}));
        QVERIFY(root->setProperty("anchorRow", 511));
        QFile added(folder + "/aaa.txt"); QVERIFY(added.open(QIODevice::WriteOnly)); added.close();
        model.refresh();
        QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 10000);
        QCOMPARE(model.pathsAt(root->property("selection").toList()), QStringList({selected, anchor}));
        QCOMPARE(model.pathAt(root->property("anchorRow").toInt()), anchor);
        QVERIFY(qAbs(list->property("contentY").toDouble() - beforeY) < 150);
        const auto updatedViewport = viewport();
        QCOMPARE(updatedViewport.value("path"), originalViewport.value("path"));
        QVERIFY(qAbs(updatedViewport.value("offset").toDouble() - originalViewport.value("offset").toDouble()) < 2.0);
        QVERIFY(root->setProperty("gridMode", true));
        QTRY_VERIFY(root->findChild<QObject *>("fineGrid"));
        QTRY_VERIFY(!root->findChild<QObject *>("fineList"));
        QCOMPARE(model.pathsAt(root->property("selection").toList()), QStringList({selected, anchor}));
        model.setSort(DirectoryReader::Name, true);
        QCOMPARE(model.pathsAt(root->property("selection").toList()), QStringList({selected, anchor}));
        // Keyboard interaction with the actual QML view.
        item->forceActiveFocus();
        QTest::keyClick(&window, Qt::Key_Home);
        QCOMPARE(root->property("selection").toList(), QVariantList{0});
        QTest::keyClick(&window, Qt::Key_Right, Qt::ShiftModifier);
        QCOMPARE(root->property("selection").toList(), (QVariantList{0,1}));
        QTest::keyClick(&window, Qt::Key_End);
        QCOMPARE(root->property("selection").toList(), QVariantList{model.rowCount()-1});
        item->setParentItem(nullptr);
    }
};
QTEST_MAIN(ViewTest)
#include "tst_view.moc"
