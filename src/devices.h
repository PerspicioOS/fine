#pragma once
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QMap>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <functional>
#include <QtQml/qqmlregistration.h>

// Pendrives e discos externos, via UDisks2 (o serviço de discos que já vem com o KDE).
class Devices : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged)

public:
    explicit Devices(QObject *parent = nullptr);

    QVariantList items() const { return m_items; }

    Q_INVOKABLE void mount(const QString &objectPath);   // monta e avisa com mountReady()
    Q_INVOKABLE void eject(const QString &objectPath);   // desmonta e desliga com segurança

signals:
    void itemsChanged();
    void mountReady(const QString &mountPoint);
    void errorOccurred(const QString &message);
    void notice(const QString &message);

protected:
    // Injectable transport for deterministic tests; production always uses
    // the normal system D-Bus connection.
    using Interfaces = QMap<QString, QVariantMap>;
    using ManagedObjects = QMap<QDBusObjectPath, Interfaces>;
    using QueryResult = std::function<void(const ManagedObjects &, bool, const QString &)>;
    using MethodResult = std::function<void(const QDBusMessage &)>;
    struct Backend {
        std::function<void(const QueryResult &)> query;
        std::function<void(const QString &, const QString &, const QString &, const MethodResult &)> call;
    };
    explicit Devices(Backend backend, QObject *parent = nullptr);

private slots:
    void onBusSignal(const QDBusMessage &message);

private:
    struct Info {
        QString name;
        QString drive;
        bool mounted = false;
        bool ejectable = false;
        bool canPowerOff = false;
    };

    void scheduleRefresh();
    void refresh();
    void getManagedObjects(const QueryResult &done);
    Backend m_backend;
    void asyncCall(const QString &path, const QString &iface, const QString &method,
                   const std::function<void(const QDBusMessage &)> &done);

    void unmountNext(QStringList paths, const QString &name, const std::function<void()> &done,
                     const std::function<void(const QString &)> &failed);
    QSet<QString> m_ejecting;
    QVariantList m_items;
    QMap<QString, Info> m_info;
    QTimer m_refreshTimer;
    QTimer m_pollTimer;
};
