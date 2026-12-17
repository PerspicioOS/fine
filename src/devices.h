#pragma once
#include <QDBusMessage>
#include <QMap>
#include <QObject>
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
    void asyncCall(const QString &path, const QString &iface, const QString &method,
                   const std::function<void(const QDBusMessage &)> &done);

    QVariantList m_items;
    QMap<QString, Info> m_info;
    QTimer m_refreshTimer;
    QTimer m_pollTimer;
};
