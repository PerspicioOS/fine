#pragma once
#include <QQuickImageProvider>
#include <QCache>
#include <QElapsedTimer>
#include <QMutex>

class IconProvider : public QQuickImageProvider
{
    Q_OBJECT
    Q_PROPERTY(int revision READ revision NOTIFY revisionChanged)
public:
    IconProvider();
    QPixmap requestPixmap(const QString &id, QSize *size, const QSize &requestedSize) override;
    int revision() const { return m_revision; }
    qsizetype cacheCost() const; // KiB, useful for deterministic tests
signals:
    void revisionChanged();
protected:
    bool eventFilter(QObject *watched, QEvent *event) override;
private:
    mutable QMutex m_lock;
    QCache<QString, QPixmap> m_cache{6144}; // 6 MiB, including all zoom sizes
    QElapsedTimer m_age;
    QString m_theme;
    int m_revision = 0;
};
