#include "devices.h"
#include <QDir>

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

QString firstMountPoint(const QVariant &value)
{
    const QList<QByteArray> points = qdbus_cast<QList<QByteArray>>(value);
    if (points.isEmpty())
        return {};
    // os pontos de montagem chegam terminados em NUL
    return QString::fromUtf8(QByteArray(points.first().constData()));
}

} // namespace

Devices::Devices(QObject *parent) : Devices(Backend{}, parent) {}

Devices::Devices(Backend backend, QObject *parent)
    : QObject(parent), m_backend(std::move(backend))
{
    qDBusRegisterMetaType<Interfaces>();
    qDBusRegisterMetaType<ManagedObjects>();

    m_refreshTimer.setSingleShot(true);
    m_refreshTimer.setInterval(300);
    connect(&m_refreshTimer, &QTimer::timeout, this, &Devices::refresh);

    if (m_backend.query) { refresh(); return; }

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

void Devices::getManagedObjects(const QueryResult &done)
{
    if (m_backend.query) { m_backend.query(done); return; }
    const auto call = QDBusMessage::createMethodCall(kService, kRoot,
        QStringLiteral("org.freedesktop.DBus.ObjectManager"), QStringLiteral("GetManagedObjects"));
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [done](QDBusPendingCallWatcher *w) {
        QDBusPendingReply<ManagedObjects> reply = *w;
        w->deleteLater();
        if (reply.isError()) done({}, false, reply.error().message());
        else done(reply.value(), true, {});
    });
}

void Devices::refresh()
{
    getManagedObjects([this](const ManagedObjects &objects, bool ok, const QString &) {
        QVariantList list;
        QMap<QString, Info> info;

        if (ok) {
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
    if (m_backend.call) { m_backend.call(path, iface, method, done); return; }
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
        if (reply.type() != QDBusMessage::ReplyMessage) {
            if (reply.errorName().endsWith(QLatin1String("NotAuthorizedCanObtain"))
                || reply.errorName().endsWith(QLatin1String("NotAuthorized")))
                emit errorOccurred(tr("Sem permissão para abrir este dispositivo."));
            else
                emit errorOccurred(tr("Não foi possível abrir este dispositivo."));
            scheduleRefresh();
            return;
        }
        const QString path = reply.arguments().value(0).toString();
        if (!QDir::isAbsolutePath(path) || path.isEmpty())
            emit errorOccurred(tr("Não foi possível abrir este dispositivo."));
        else
            emit mountReady(path);
        scheduleRefresh();
    });
}

void Devices::eject(const QString &objectPath)
{
    if (!m_info.contains(objectPath)) {
        emit errorOccurred(tr("Dispositivo não encontrado."));
        scheduleRefresh();
        return;
    }
    const Info info = m_info.value(objectPath);
    const QString name = info.name;
    if (m_ejecting.contains(objectPath)) return;
    const QString key = info.drive.isEmpty() || info.drive == QLatin1String("/") ? objectPath : info.drive;
    if (m_ejecting.contains(key)) return;
    m_ejecting.insert(key);

    const auto finish = [this, name, key](bool safe, const QString &error) {
        m_ejecting.remove(key);
        if (!error.isEmpty()) emit errorOccurred(error);
        else if (safe) emit notice(tr("Pode remover «%1» com segurança.").arg(name));
        else emit notice(tr("«%1» foi desmontado. A remoção segura não pôde ser confirmada.").arg(name));
        scheduleRefresh();
    };

    // Obtain a fresh snapshot; stale cached mount data must not result in a
    // success notification, and another partition of this drive may be mounted.
    getManagedObjects([this, objectPath, name, finish](const ManagedObjects &objects,
                                                   bool ok, const QString &error) {
            if (!ok) {
                finish(false, tr("Não foi possível consultar o dispositivo: %1").arg(error));
                return;
            }
            const Interfaces selected = objects.value(QDBusObjectPath(objectPath));
            if (!selected.contains(kBlock) || !selected.contains(kFilesystem)) {
                finish(false, tr("Dispositivo não encontrado."));
                return;
            }
            const QVariantMap selectedBlock = selected.value(kBlock);
            const QString drivePath = selectedBlock.value(QStringLiteral("Drive")).value<QDBusObjectPath>().path();
            const bool hasDrive = !drivePath.isEmpty() && drivePath != QLatin1String("/");
            const QVariantMap drive = hasDrive ? objects.value(QDBusObjectPath(drivePath)).value(kDrive) : QVariantMap();
            QStringList mounted;
            for (auto it = objects.cbegin(); it != objects.cend(); ++it) {
                if (!it.value().contains(kFilesystem) || !it.value().contains(kBlock)) continue;
                const auto block = it.value().value(kBlock);
                const auto candidate = block.value(QStringLiteral("Drive")).value<QDBusObjectPath>().path();
                if (it.key().path() != objectPath && (!hasDrive || candidate != drivePath)) continue;
                if (firstMountPoint(it.value().value(kFilesystem).value(QStringLiteral("MountPoints"))).isEmpty()) continue;
                if (block.value(QStringLiteral("HintSystem")).toBool() || block.value(QStringLiteral("HintIgnore")).toBool()) {
                    finish(false, tr("«%1» contém uma partição do sistema em uso.").arg(name));
                    return;
                }
                mounted << it.key().path();
            }
            const QString method = drive.value(QStringLiteral("CanPowerOff")).toBool() ? QStringLiteral("PowerOff")
                : drive.value(QStringLiteral("Ejectable")).toBool() ? QStringLiteral("Eject") : QString();
            const auto finalAction = [this, drivePath, method, name, finish] {
                if (method.isEmpty()) { finish(false, {}); return; }
                asyncCall(drivePath, kDrive, method, [name, finish](const QDBusMessage &result) {
                    if (result.type() != QDBusMessage::ReplyMessage)
                        finish(false, tr("Não foi possível remover «%1» com segurança: %2").arg(name, result.errorMessage()));
                    else
                        finish(true, {});
                });
            };
            // Sequential unmounts, stopping at the first error.
            unmountNext(mounted, name, finalAction, [finish](const QString &error) { finish(false, error); });
        });
}

void Devices::unmountNext(QStringList paths, const QString &name,
                          const std::function<void()> &done,
                          const std::function<void(const QString &)> &failed)
{
    if (paths.isEmpty()) { done(); return; }
    const QString path = paths.takeFirst();
    asyncCall(path, kFilesystem, QStringLiteral("Unmount"),
        [this, paths, name, done, failed](const QDBusMessage &reply) {
            if (reply.type() != QDBusMessage::ReplyMessage) {
                failed(tr("Não foi possível desmontar «%1»: %2").arg(name, reply.errorMessage()));
                return;
            }
            unmountNext(paths, name, done, failed);
        });
}
