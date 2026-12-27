#pragma once

#include <QObject>
#include <QStringList>
#include <QThreadPool>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>
#include <atomic>
#include <memory>

// Read-only inspection on demand. No recursive size calculation runs until
// the user opens this dialog; closing it cancels the outstanding generation.
class FileProperties : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantMap details READ details NOTIFY detailsChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
public:
    explicit FileProperties(QObject *parent = nullptr);
    ~FileProperties() override;
    QVariantMap details() const { return m_details; }
    bool loading() const { return m_loading; }
    Q_INVOKABLE void inspect(const QStringList &paths);
    Q_INVOKABLE void cancel();
signals:
    void detailsChanged();
    void loadingChanged();
private:
    void publish(quint64 generation, QVariantMap details, bool finished);
    QThreadPool m_pool;
    std::shared_ptr<std::atomic_bool> m_cancel;
    quint64 m_generation = 0;
    QVariantMap m_details;
    bool m_loading = false;
};
