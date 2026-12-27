#include "devices.h"

#include <QSignalSpy>
#include <QtTest>

namespace {
const QString service = QStringLiteral("org.freedesktop.UDisks2");
const QString root = QStringLiteral("/org/freedesktop/UDisks2");
const QString block = service + QStringLiteral(".Block");
const QString filesystem = service + QStringLiteral(".Filesystem");
const QString drive = service + QStringLiteral(".Drive");
const QString devPath = root + QStringLiteral("/block_devices/test1");
const QString secondPath = root + QStringLiteral("/block_devices/test2");
const QString drivePath = root + QStringLiteral("/drives/test");

class DeviceFixture : public Devices {
public:
    struct Mock {
        QString failedMethod;
        QStringList calls;
        bool mounted = true;
        bool powerOff = true;
        bool ejectable = false;
        bool secondPartition = false;
        bool failQuery = false;
        QString mountPoint = QStringLiteral("/media/fine-test");
        bool missingMountReply = false;
    };
    explicit DeviceFixture(Mock &mock) : Devices(Backend{
        [&mock](const QueryResult &done) {
            if (mock.failQuery) { done({}, false, "simulated query failure"); return; }
            ManagedObjects objects;
            for (const QString &path : mock.secondPartition ? QStringList{devPath, secondPath} : QStringList{devPath}) {
                objects[QDBusObjectPath(path)][block] = {
                    {"Drive", QVariant::fromValue(QDBusObjectPath(drivePath))},
                    {"IdLabel", "Test disk"}, {"Size", QVariant::fromValue(quint64(100))}};
                QList<QByteArray> points;
                if (mock.mounted) points << QByteArray("/media/fine-test");
                objects[QDBusObjectPath(path)][filesystem] = {{"MountPoints", QVariant::fromValue(points)}};
            }
            objects[QDBusObjectPath(drivePath)][drive] = {
                {"ConnectionBus", "usb"}, {"CanPowerOff", mock.powerOff}, {"Ejectable", mock.ejectable}};
            done(objects, true, {});
        },
        [&mock](const QString &path, const QString &iface, const QString &method, const MethodResult &done) {
            mock.calls << method;
            if (method == mock.failedMethod) {
                done(QDBusMessage::createError(service + QStringLiteral(".Error.Failed"), "simulated failure"));
                return;
            }
            const auto request = QDBusMessage::createMethodCall(service, path, iface, method);
            if (method == QLatin1String("Mount") && !mock.missingMountReply)
                done(request.createReply(QVariantList{mock.mountPoint}));
            else
                done(request.createReply());
        }
    }) {}
};
}

class DeviceTest : public QObject
{
    Q_OBJECT
private slots:
    void replies_data()
    {
        QTest::addColumn<QString>("failedMethod");
        QTest::addColumn<bool>("powerOff");
        QTest::addColumn<bool>("ejectable");
        QTest::addColumn<bool>("multi");
        QTest::addColumn<QStringList>("expected");
        QTest::addColumn<bool>("success");
        QTest::addColumn<bool>("error");
        QTest::newRow("unmount-error") << QString("Unmount") << true << false << false
            << QStringList{"Unmount"} << false << true;
        QTest::newRow("poweroff-error") << QString("PowerOff") << true << false << false
            << QStringList{"Unmount", "PowerOff"} << false << true;
        QTest::newRow("eject-error") << QString("Eject") << false << true << false
            << QStringList{"Unmount", "Eject"} << false << true;
        QTest::newRow("poweroff-ok") << QString() << true << false << false
            << QStringList{"Unmount", "PowerOff"} << true << false;
        QTest::newRow("unmount-only") << QString() << false << false << false
            << QStringList{"Unmount"} << false << false;
        QTest::newRow("multi-partition") << QString() << true << false << true
            << QStringList{"Unmount", "Unmount", "PowerOff"} << true << false;
    }

    void replies()
    {
        QFETCH(QString, failedMethod);
        QFETCH(bool, powerOff);
        QFETCH(bool, ejectable);
        QFETCH(bool, multi);
        QFETCH(QStringList, expected);
        QFETCH(bool, success);
        QFETCH(bool, error);
        DeviceFixture::Mock mock;
        mock.failedMethod = failedMethod; mock.powerOff = powerOff;
        mock.ejectable = ejectable; mock.secondPartition = multi;
        DeviceFixture devices(mock);
        QSignalSpy notices(&devices, &Devices::notice);
        QSignalSpy errors(&devices, &Devices::errorOccurred);
        QCOMPARE(devices.items().size(), multi ? 2 : 1);
        devices.eject(devPath);
        QCOMPARE(notices.size() + errors.size(), 1);
        QCOMPARE(mock.calls, expected);
        QCOMPARE(!errors.isEmpty(), error);
        if (!notices.isEmpty())
            QCOMPARE(notices.first().first().toString().startsWith(QStringLiteral("Pode remover")), success);
        else
            QVERIFY(!success);
    }

    void mountReplies_data()
    {
        QTest::addColumn<QString>("path");
        QTest::addColumn<bool>("missing");
        QTest::addColumn<bool>("error");
        QTest::newRow("success") << QString("/media/fine-test") << false << false;
        QTest::newRow("empty") << QString() << false << false;
        QTest::newRow("relative") << QString("relative") << false << false;
        QTest::newRow("missing") << QString() << true << false;
        QTest::newRow("denied") << QString() << false << true;
    }

    void mountReplies()
    {
        QFETCH(QString, path);
        QFETCH(bool, missing);
        QFETCH(bool, error);
        DeviceFixture::Mock mock;
        mock.mounted = false;
        mock.mountPoint = path;
        mock.missingMountReply = missing;
        if (error) mock.failedMethod = "Mount";
        DeviceFixture devices(mock);
        QSignalSpy ready(&devices, &Devices::mountReady);
        QSignalSpy errors(&devices, &Devices::errorOccurred);
        devices.mount(devPath);
        QCOMPARE(mock.calls, QStringList{"Mount"});
        const bool valid = !missing && !error && path.startsWith('/');
        QCOMPARE(ready.size(), valid ? 1 : 0);
        QCOMPARE(errors.size(), valid ? 0 : 1);
        if (valid) QCOMPARE(ready.first().first().toString(), path);
    }

    void failedSnapshot()
    {
        DeviceFixture::Mock mock;
        DeviceFixture devices(mock);
        QSignalSpy notices(&devices, &Devices::notice);
        QSignalSpy errors(&devices, &Devices::errorOccurred);
        mock.failQuery = true;
        devices.eject(devPath);
        QCOMPARE(errors.size(), 1);
        QVERIFY(notices.isEmpty());
        QVERIFY(mock.calls.isEmpty());
    }
};

QTEST_GUILESS_MAIN(DeviceTest)
#include "tst_devices.moc"
