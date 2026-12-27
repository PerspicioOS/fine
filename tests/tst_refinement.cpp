#include "fileproperties.h"
#include "thumbnails.h"
#include "pngthumbnail.h"
#include <QImageReader>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QTemporaryDir>
#include <QQuickWindow>
#include <QtTest>
#include <unistd.h>
#include <sys/stat.h>
#include <memory>
#include <vector>

namespace {
void writeBytes(const QString &path, int size)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write(QByteArray(size, 'a')), qint64(size));
}
void png(const QString &path, QColor color, int side = 64)
{
    QImage image(side, side, QImage::Format_RGB32); image.fill(color);
    QVERIFY(image.save(path, "PNG"));
}
void configure(ThumbnailItem &item, ThumbnailService &service, const QString &path, int side = 64)
{
    item.setService(&service); item.setPath(path); item.setSide(side); item.setActive(true);
}
}
class RefinementTest : public QObject
{
    Q_OBJECT
private slots:
    void propertiesNoFollowAndCancellation()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        const QString src = d.filePath("source"), external = d.filePath("external");
        QVERIFY(QDir().mkpath(src + "/sub")); QVERIFY(QDir().mkpath(external));
        writeBytes(src+"/a", 120); writeBytes(src+"/sub/b", 80); writeBytes(external+"/ignored", 4096);
        QVERIFY(::symlink(QFile::encodeName(external).constData(), QFile::encodeName(src+"/alias").constData()) == 0);
        QVERIFY(::mkfifo(QFile::encodeName(src+"/pipe").constData(), 0600) == 0);
        FileProperties props;
        props.inspect({src});
        QTRY_VERIFY_WITH_TIMEOUT(!props.loading(), 10000);
        QCOMPARE(props.details().value("name").toString(), QString("source"));
        QCOMPARE(props.details().value("bytes").toULongLong(), 200ULL);
        QVERIFY(!props.details().value("partial").toBool());
        QVERIFY(!props.details().value("permissions").toString().isEmpty());
        QVERIFY(!props.details().value("modified").toString().isEmpty());
        props.inspect({src+"/alias"});
        QTRY_VERIFY(!props.loading());
        QCOMPARE(props.details().value("type").toString(), QString("Link simbólico"));
        QVERIFY(props.details().value("bytes").toULongLong() < 4096ULL);
        props.inspect({src+"/a",src+"/sub/b"});
        QTRY_VERIFY(!props.loading());
        QCOMPARE(props.details().value("bytes").toULongLong(), 200ULL);
        props.inspect({src});
        props.cancel();
        props.inspect({src+"/a"});
        QTRY_VERIFY(!props.loading());
        QCOMPARE(props.details().value("name").toString(), QString("a"));
        QCOMPARE(props.details().value("bytes").toULongLong(), 120ULL);
        props.inspect({src+"/missing"});
        QTRY_VERIFY(!props.loading());
        QVERIFY(!props.details().value("error").toString().isEmpty());
    }
    void propertiesLargeDirectory()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        for (int i=0; i<10000; ++i) writeBytes(d.filePath(QString::number(i)), 4);
        FileProperties props;
        QElapsedTimer timer; timer.start();
        props.inspect({d.path()});
        const auto requestMs = timer.nsecsElapsed() / 1000000.0;
        QVERIFY(props.loading());
        int beats = 0;
        QTimer heartbeat;
        connect(&heartbeat, &QTimer::timeout, &props, [&] { ++beats; });
        heartbeat.start(1);
        QTRY_VERIFY_WITH_TIMEOUT(!props.loading(), 10000);
        QCOMPARE(props.details().value("bytes").toULongLong(), 40000ULL);
        QVERIFY(beats > 0);
        qInfo() << "10000-file properties request ms:" << requestMs << "complete ms:" << timer.elapsed();
    }
    void propertiesInaccessible()
    {
        if (::geteuid() == 0) QSKIP("requires unprivileged account");
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto denied = d.filePath("private");
        QVERIFY(QDir().mkdir(denied)); writeBytes(denied+"/secret", 8192);
        writeBytes(d.filePath("public"), 9);
        QVERIFY(::chmod(QFile::encodeName(denied).constData(), 0000) == 0);
        FileProperties props; props.inspect({d.path()});
        QTRY_VERIFY_WITH_TIMEOUT(!props.loading(), 10000);
        QVERIFY(::chmod(QFile::encodeName(denied).constData(), 0700) == 0);
        QCOMPARE(props.details().value("bytes").toULongLong(), 9ULL);
        QVERIFY(props.details().value("partial").toBool());
        QCOMPARE(props.details().value("skipped").toULongLong(), 1ULL);
    }
    void thumbnailsCacheInvalidationAndFallback()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto file = d.filePath("photo.png");
        png(file, Qt::red);
        ThumbnailService service;
        ThumbnailItem thumb; configure(thumb, service, file);
        QTRY_VERIFY_WITH_TIMEOUT(thumb.ready(), 10000);
        QCOMPARE(thumb.image().pixelColor(0,0), QColor(Qt::red));
        const auto first = service.decodeCount();
        thumb.setActive(false); QTRY_VERIFY(!thumb.ready());
        thumb.setActive(true); QTRY_VERIFY(thumb.ready());
        QCOMPARE(service.decodeCount(), first); // warm in-memory cache
        png(file, Qt::blue);
        QTRY_VERIFY_WITH_TIMEOUT(thumb.ready() && thumb.image().pixelColor(0,0) == QColor(Qt::blue), 10000);
        QVERIFY(service.decodeCount() > first);
        const auto replacement = d.filePath("replacement.png");
        png(replacement, Qt::green);
        QVERIFY(::rename(QFile::encodeName(replacement).constData(), QFile::encodeName(file).constData()) == 0);
        QTRY_VERIFY_WITH_TIMEOUT(thumb.ready() && thumb.image().pixelColor(0,0) == QColor(Qt::green), 10000);
        const auto corrupt = d.filePath("corrupt.png"); writeBytes(corrupt, 15);
        thumb.setPath(corrupt); QTRY_VERIFY(!thumb.ready());
        QTest::qWait(50); // let the deferred request reach the worker
        QTRY_VERIFY_WITH_TIMEOUT(service.pendingCount()==0 && service.runningCount()==0, 10000);
        QVERIFY(!thumb.ready());
        const auto link = d.filePath("link.png");
        QVERIFY(::symlink(QFile::encodeName(file).constData(), QFile::encodeName(link).constData()) == 0);
        thumb.setPath(link); QTRY_VERIFY(!thumb.ready());
        QTest::qWait(50); // let the deferred request reach the worker
        QTRY_VERIFY_WITH_TIMEOUT(service.pendingCount()==0 && service.runningCount()==0, 10000);
        QVERIFY(!thumb.ready());
        const auto fifo = d.filePath("fifo.png"); QVERIFY(::mkfifo(QFile::encodeName(fifo).constData(), 0600)==0);
        thumb.setPath(fifo); QTRY_VERIFY(!thumb.ready());
        QTest::qWait(50); // let the deferred request reach the worker
        QTRY_VERIFY_WITH_TIMEOUT(service.pendingCount()==0 && service.runningCount()==0, 10000);
        QVERIFY(!thumb.ready());
    }
    void pngScanlineQualityAndFallback()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        QImage original(1600,1200,QImage::Format_ARGB32);
        for (int y=0;y<original.height();++y) {
            auto *line=reinterpret_cast<QRgb *>(original.scanLine(y));
            for (int x=0;x<original.width();++x)
                line[x]=qRgba(x%256,y%256,(x+y)%256,(x/6+y/5)%256);
        }
        const auto path=d.filePath("gradient.png");
        QVERIFY(original.save(path));
        QFile file(path); QVERIFY(file.open(QIODevice::ReadOnly));
        std::atomic_bool cancel{false};
        const QSize target(80,60);
        const auto result=ThumbnailDecode::pngThumbnail(file,original.size(),target,cancel);
        QVERIFY(result.handled); QCOMPARE(result.image.size(),target);
        QImageReader reader(path); reader.setScaledSize(target);
        const QImage reference=reader.read().convertToFormat(QImage::Format_ARGB32_Premultiplied);
        QCOMPARE(reference.size(),target);
        quint64 difference=0;
        int maxDifference=0;
        for (int y=0;y<target.height();++y) {
            for (int x=0;x<target.width();++x) {
                const auto a=result.image.pixel(x,y), b=reference.pixel(x,y);
                for (int shift:{0,8,16,24}) {
                    const auto diff=qAbs(int((a>>shift)&255)-int((b>>shift)&255));
                    difference+=diff; maxDifference=qMax(maxDifference,diff);
                }
                QVERIFY(qRed(a)<=qAlpha(a) && qGreen(a)<=qAlpha(a) && qBlue(a)<=qAlpha(a));
            }
        }
        const double mean=double(difference)/(4*target.width()*target.height());
        qInfo() << "PNG scanline mean/max premultiplied channel error vs Qt:" << mean << maxDifference;
        QVERIFY(mean<2.0); QVERIFY(maxDifference<=5);
        // Unusual precision retains Qt's existing interpretation.
        const auto high=d.filePath("16bit.png");
        QImage precise(1600,1200,QImage::Format_RGBA64); precise.fill(Qt::red); QVERIFY(precise.save(high));
        QFile highFile(high); QVERIFY(highFile.open(QIODevice::ReadOnly));
        QVERIFY(!ThumbnailDecode::pngThumbnail(highFile,precise.size(),target,cancel).handled);
        ThumbnailService fallbackService; ThumbnailItem fallback;
        configure(fallback,fallbackService,high,80);
        QTRY_VERIFY_WITH_TIMEOUT(fallback.ready(),10000);
        QCOMPARE(fallback.image().size(),target);
        QCOMPARE(fallback.image().pixelColor(10,10),QColor(Qt::red));
        cancel.store(true);
        const auto stopped=ThumbnailDecode::pngThumbnail(file,original.size(),target,cancel);
        QVERIFY(stopped.handled && stopped.image.isNull());
    }
    void thumbnailTextureAndRelease()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto file = d.filePath("preview.png");
        QImage source(512, 256, QImage::Format_RGB32); source.fill(Qt::red);
        QVERIFY(source.save(file));
        ThumbnailService service;
        QQuickWindow window; window.resize(100,100); window.setColor(Qt::blue);
        ThumbnailItem thumb(window.contentItem());
        thumb.setSize(QSizeF(64,64)); thumb.setPosition(QPointF(18,18));
        configure(thumb,service,file,64);
        window.show();
        QTRY_VERIFY_WITH_TIMEOUT(thumb.ready(),10000);
        QCOMPARE(thumb.image().size(),QSize(64,32));
        // Verify actual scene-graph output, including aspect fit and clean
        // texture removal, not just a non-null decoded image.
        QTRY_VERIFY_WITH_TIMEOUT(!window.grabWindow().isNull(),10000);
        auto rendered = window.grabWindow();
        QCOMPARE(rendered.pixelColor(rendered.width()/2,rendered.height()/2),QColor(Qt::red));
        QCOMPARE(rendered.pixelColor(rendered.width()/2,5),QColor(Qt::blue));
        const auto decoded = service.decodeCount();
        thumb.setSide(32);
        QTRY_VERIFY(thumb.ready());
        QCOMPARE(thumb.image().size(),QSize(32,16));
        QCOMPARE(service.decodeCount(),decoded);
        for (int cycle=0;cycle<12;++cycle) {
            thumb.setActive(false);
            QVERIFY(!thumb.ready());
            QCOMPARE(service.subscriptionCount(),0);
            thumb.setActive(true);
            QTRY_VERIFY(thumb.ready());
        }
        QCOMPARE(service.decodeCount(),decoded);
        service.setEnabled(false);
        QVERIFY(!thumb.ready());
        QCOMPARE(service.subscriptionCount(),0);
        QCOMPARE(service.cacheCostKiB(),0);
        QTRY_VERIFY_WITH_TIMEOUT(window.grabWindow().pixelColor(rendered.width()/2,rendered.height()/2)==QColor(Qt::blue),10000);
        service.setEnabled(true);
        QTRY_VERIFY(thumb.ready());
        QCOMPARE(service.decodeCount(),decoded+1);
    }
    void thumbnailDisableCancelsQueue()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto seed=d.filePath("seed.png"); png(seed,Qt::cyan,1024);
        ThumbnailService service;
        std::vector<std::unique_ptr<ThumbnailItem>> items;
        for (int i=0;i<40;++i) {
            auto path=d.filePath(QString::number(i)+".png");
            QVERIFY(QFile::copy(seed,path));
            items.emplace_back(std::make_unique<ThumbnailItem>());
            configure(*items.back(),service,path,64);
        }
        QTRY_VERIFY(service.runningCount()>0 || service.pendingCount()>0);
        service.setEnabled(false);
        QTRY_COMPARE(service.runningCount(),0);
        QCOMPARE(service.pendingCount(),0);
        QCOMPARE(service.subscriptionCount(),0);
        QCOMPARE(service.cacheCostKiB(),0);
        for (const auto &item:items) QVERIFY(!item->ready());
    }
    void thumbnailsBoundedPerformance()
    {
        QTemporaryDir d; QVERIFY(d.isValid());
        const auto seed = d.filePath("seed.png"); png(seed, Qt::cyan, 256);
        ThumbnailService service;
        std::vector<std::unique_ptr<ThumbnailItem>> items;
        for (int i=0; i<120; ++i) {
            const auto path = d.filePath(QStringLiteral("%1.png").arg(i));
            QVERIFY(QFile::copy(seed,path));
            items.emplace_back(std::make_unique<ThumbnailItem>());
            configure(*items.back(),service,path,256);
        }
        QElapsedTimer timer; timer.start();
        QTRY_VERIFY_WITH_TIMEOUT(items.front()->ready() && items.back()->ready()
                                 && service.runningCount()==0 && service.pendingCount()==0, 20000);
        for (const auto &item : items) QVERIFY(item->ready());
        QVERIFY(service.cacheCostKiB() <= 4*1024);
        QVERIFY(service.cacheCostKiB() > 0);
        QCOMPARE(service.decodeCount(), 120ULL);
        qInfo() << "120 thumbnails 256px ms:" << timer.elapsed()
                << "LRU cache KiB:" << service.cacheCostKiB();
    }
};
QTEST_MAIN(RefinementTest)
#include "tst_refinement.moc"
