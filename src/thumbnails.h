#pragma once

#include <QCache>
#include <QFileSystemWatcher>
#include <QHash>
#include <QImage>
#include <QMutex>
#include <QPointer>
#include <QQuickItem>
#include <QTimer>
#include <QThreadPool>
#include <QtQml/qqmlregistration.h>
#include <atomic>
#include <memory>

class ThumbnailItem;

// One cache and a bounded, cancellable queue per window. Only instantiated,
// visible image delegates subscribe; no directory prefetch or disk cache.
class ThumbnailService : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
public:
    explicit ThumbnailService(QObject *parent = nullptr);
    ~ThumbnailService() override;
    void request(ThumbnailItem *item, const QString &path, int side, int retry = 0);
    void release(ThumbnailItem *item);
    qsizetype cacheCostKiB() const;
    int pendingCount() const { return int(m_queue.size()); }
    int runningCount() const { return m_running; }
    int subscriptionCount() const { return int(m_requests.size()); }
    bool enabled() const { return m_enabled; }
    void setEnabled(bool value);
    quint64 decodeCount() const { return m_decodes.load(); }
signals:
    void enabledChanged();
private:
    struct Request {
        QString path;
        int side = 0, retry = 0;
        quint64 serial = 0;
        std::shared_ptr<std::atomic_bool> cancel;
    };
    struct Result;
    Result decode(const Request &request);
    void dispatch();
    void complete(ThumbnailItem *item, const Request &request, Result result);
    void invalidate(const QString &path);
    void evictPath(const QString &path);
    void scheduleReclaim();
    void reclaimWhenIdle();
    struct Cached { QImage image; int side; };

    QThreadPool m_pool;
    QThreadPool m_fullDecodePool; // only for large codecs without native downscaling
    QFileSystemWatcher m_watch;
    QHash<ThumbnailItem *, Request> m_requests;
    QList<ThumbnailItem *> m_queue;
    mutable QMutex m_lock;
    QCache<QString, Cached> m_cache{4 * 1024 * 1024}; // byte budget, including key/entry overhead
    QTimer m_idleReclaim;
    std::atomic_bool m_reclaimNeeded{false};
    std::atomic<quint64> m_decodes{0};
    quint64 m_serial = 0;
    int m_running = 0;
    bool m_stopping = false, m_enabled = true;
    static constexpr int maxPending = 512;
};

class ThumbnailItem : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(ThumbnailService *service READ service WRITE setService NOTIFY serviceChanged)
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QString stamp READ stamp WRITE setStamp NOTIFY stampChanged)
    Q_PROPERTY(int side READ side WRITE setSide NOTIFY sideChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool ready READ ready NOTIFY readyChanged)
public:
    explicit ThumbnailItem(QQuickItem *parent = nullptr);
    ~ThumbnailItem() override;
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    ThumbnailService *service() const { return m_service; }
    QString path() const { return m_path; }
    QString stamp() const { return m_stamp; }
    int side() const { return m_side; }
    bool active() const { return m_active; }
    bool ready() const { return !m_image.isNull(); }
    const QImage &image() const { return m_image; }
    void setService(ThumbnailService *);
    void setPath(const QString &);
    void setStamp(const QString &);
    void setSide(int);
    void setActive(bool);
signals:
    void serviceChanged();
    void pathChanged();
    void stampChanged();
    void sideChanged();
    void activeChanged();
    void readyChanged();
private:
    friend class ThumbnailService;
    void assign(QImage image);
    void reschedule();
    QPointer<ThumbnailService> m_service;
    QString m_path, m_stamp;
    QImage m_image;
    quint64 m_revision = 0;
    int m_side = 64;
    bool m_active = false, m_scheduled = false;
};
