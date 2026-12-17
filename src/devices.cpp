#include "devices.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCall>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QLocale>
#include <algorithm>

namespace {

const QString kService = QStringLiteral("org.freedesktop.UDisks2");
const QString kRoot = QStringLiteral("/org/freedesktop/UDisks2");
const QString kBlock = QStringLiteral("org.freedesktop.UDisks2.Block");
const QString kFilesystem = QStringLiteral("org.freedesktop.UDisks2.Filesystem");
const QString kDrive = QStringLiteral("org.freedesktop.UDisks2.Drive");

using Interfaces = QMap<QString, QVariantMap>;
using ManagedObjects = QMap<QDBusObjectPath, Interfaces>;

QString firstMountPoint(const QVariant &value)
{
    const QList<QByteArray> points = qdbus_cast<QList<QByteArray>>(value);
    if (points.isEmpty())
        return {};
    // os pontos de montagem chegam terminados em NUL
    return QString::fromUtf8(QByteArray(points.first().constData()));
}

} // namespace

Devices::Devices(QObject *parent)
    : QObject(parent)
{
    qDBusRegisterMetaType<Interfaces>();
    qDBusRegisterMetaType<ManagedObjects>();

    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(300);
    connect(&m_refreshTimer, &QTimer::timeout, this, &Devices::refresh);

    // Atualização em tempo real: qualquer mudança no UDisks2 dispara uma releitura.
    QDBusConnection bus = QDBusConnection::systemBus();
    bool live = true;
    live &= bus.connect(kService, kRoot, QStringLiteral("org.freedesktop.DBus.ObjectManager"),
                        QStringLiteral("InterfacesAdded"), this, SLOT(onBusSignal(QDBusMessage)));
    live &= bus.connect(kService, kRoot, QStringLiteral("org.freedesktop.DBus.ObjectManager"),
                        QStringLiteral("InterfacesRemoved"), this, SLOT(onBusSignal(QDBusMessage)));
    live &= bus.connect(kService, QString(), QStringLiteral("org.freedesktop.DBus.Properties"),
                        QStringLiteral("PropertiesChanged"), this, SLOT(onBusSignal(QDBusMessage)));

    // Plano B: se não for possível ouvir os sinais, confere de tempos em tempos.
    if (!live) {
        m_pollTimer.setInterval(4000);
        connect(&m_pollTimer, &QTimer::timeout, this, &Devices::refresh);
        m_pollTimer.start();
    }

    refresh();
}

void Devices::onBusSignal(const QDBusMessage &message)
{
    if (message.member() == QLatin1String("PropertiesChanged")) {
        const QString iface = message.arguments().value(0).toString();
        if (!iface.startsWith(QLatin1String("org.freedesktop.UDisks2.")))
            return;
    }
    scheduleRefresh();
}

void Devices::scheduleRefresh()
{
    m_refreshTimer.start();
}

void Devices::refresh()
{
    QDBusMessage call = QDBusMessage::createMethodCall(
        kService, kRoot, QStringLiteral("org.freedesktop.DBus.ObjectManager"),
        QStringLiteral("GetManagedObjects"));

    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this](QDBusPendingCallWatcher *w) {
        w->deleteLater();

        QDBusPendingReply<ManagedObjects> reply = *w;
        QVariantList list;
        QMap<QString, Info> info;

        if (!reply.isError()) {
            const ManagedObjects objects = reply.value();
            const QLocale locale;

            for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
                const Interfaces &ifaces = it.value();
                if (!ifaces.contains(kBlock) || !ifaces.contains(kFilesystem))
                    continue;

                const QVariantMap block = ifaces.value(kBlock);
                // só pendrives, cartões e discos externos
                if (block.value(QStringLiteral("HintIgnore")).toBool()
                    || block.value(QStringLiteral("HintSystem")).toBool())
                    continue;

                const QString objectPath = it.key().path();
                const QString drivePath = block.value(QStringLiteral("Drive"))
                                              .value<QDBusObjectPath>().path();
                const QVariantMap drive = objects.value(QDBusObjectPath(drivePath)).value(kDrive);

                const QString mountPoint = firstMountPoint(
                    ifaces.value(kFilesystem).value(QStringLiteral("MountPoints")));

                QString name = block.value(QStringLiteral("IdLabel")).toString().trimmed();
                if (name.isEmpty()) {
                    const quint64 size = block.value(QStringLiteral("Size")).toULongLong();
                    name = tr("Disco de %1").arg(locale.formattedDataSize(qint64(size), 1));
                }

                const bool usb = drive.value(QStringLiteral("ConnectionBus")).toString()
                                 == QLatin1String("usb");
                Info i;
                i.name = name;
                i.drive = drivePath;
                i.mounted = !mountPoint.isEmpty();
                i.ejectable = drive.value(QStringLiteral("Ejectable")).toBool();
                i.canPowerOff = drive.value(QStringLiteral("CanPowerOff")).toBool();
                info.insert(objectPath, i);

                QVariantMap item;
                item[QStringLiteral("name")] = name;
                item[QStringLiteral("icon")] = usb ? QStringLiteral("drive-removable-media-usb")
                                                   : QStringLiteral("drive-removable-media");
                item[QStringLiteral("path")] = mountPoint;
                item[QStringLiteral("mounted")] = i.mounted;
                item[QStringLiteral("objectPath")] = objectPath;
                item[QStringLiteral("canEject")] = true;
                list << item;
            }

            std::sort(list.begin(), list.end(), [](const QVariant &a, const QVariant &b) {
                return a.toMap().value(QStringLiteral("name")).toString().toLower()
                       < b.toMap().value(QStringLiteral("name")).toString().toLower();
            });
        }

        m_info = info;
        if (list != m_items) {
            m_items = list;
            emit itemsChanged();
        }
    });
}

void Devices::asyncCall(const QString &path, const QString &iface, const QString &method,
                        const std::function<void(const QDBusMessage &)> &done)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(kService, path, iface, method);
    msg << QVariantMap();   // opções (vazio)
    auto *w = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(msg), this);
    connect(w, &QDBusPendingCallWatcher::finished, this, [w, done] {
        w->deleteLater();
        done(w->reply());
    });
}

void Devices::mount(const QString &objectPath)
{
    asyncCall(objectPath, kFilesystem, QStringLiteral("Mount"), [this](const QDBusMessage &reply) {
        if (reply.type() == QDBusMessage::ErrorMessage) {
            if (reply.errorName().endsWith(QLatin1String("NotAuthorizedCanObtain"))
                || reply.errorName().endsWith(QLatin1String("NotAuthorized")))
                emit errorOccurred(tr("Sem permissão para abrir este dispositivo."));
            else
                emit errorOccurred(tr("Não foi possível abrir este dispositivo."));
            scheduleRefresh();
            return;
        }
        emit mountReady(reply.arguments().value(0).toString());
        scheduleRefresh();
    });
}

void Devices::eject(const QString &objectPath)
{
    const Info info = m_info.value(objectPath);
    const QString name = info.name.isEmpty() ? tr("o dispositivo") : info.name;

    auto finish = [this, name] {
        emit notice(tr("Pode remover «%1» com segurança.").arg(name));
        scheduleRefresh();
    };
    auto powerOff = [this, info, finish] {
        if (info.canPowerOff && !info.drive.isEmpty() && info.drive != QLatin1String("/"))
            asyncCall(info.drive, kDrive, QStringLiteral("PowerOff"),
                      [finish](const QDBusMessage &) { finish(); });
        else
            finish();
    };
    auto eject = [this, info, powerOff] {
        if (info.ejectable && !info.drive.isEmpty() && info.drive != QLatin1String("/"))
            asyncCall(info.drive, kDrive, QStringLiteral("Eject"),
                      [powerOff](const QDBusMessage &) { powerOff(); });
        else
            powerOff();
    };

    if (info.mounted) {
        asyncCall(objectPath, kFilesystem, QStringLiteral("Unmount"),
                  [this, name, eject](const QDBusMessage &reply) {
            if (reply.type() == QDBusMessage::ErrorMessage) {
                emit errorOccurred(tr("«%1» está em uso. Feche os arquivos abertos e tente de novo.")
                                       .arg(name));
                scheduleRefresh();
                return;
            }
            eject();
        });
    } else {
        eject();
    }
}
