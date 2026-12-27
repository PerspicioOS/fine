#include "iconprovider.h"

#include <QEvent>
#include <QGuiApplication>
#include <QIcon>
#include <QMutexLocker>
#include <QPalette>

IconProvider::IconProvider()
    : QQuickImageProvider(QQuickImageProvider::Pixmap)
{
    m_age.start();
    if (qGuiApp) qGuiApp->installEventFilter(this);
}

bool IconProvider::eventFilter(QObject *watched, QEvent *event)
{
    if (event->type() == QEvent::ThemeChange || event->type() == QEvent::ApplicationPaletteChange) {
        {
            QMutexLocker lock(&m_lock);
            m_cache.clear();
            m_age.restart();
        }
        ++m_revision;
        emit revisionChanged();
    }
    return QQuickImageProvider::eventFilter(watched, event);
}

qsizetype IconProvider::cacheCost() const
{
    QMutexLocker lock(&m_lock);
    return m_cache.totalCost();
}

QPixmap IconProvider::requestPixmap(const QString &id, QSize *size, const QSize &requestedSize)
{
    const int side = requestedSize.isValid() && requestedSize.width() > 0
                         ? requestedSize.width() : 64;
    const QString name = id.section(QStringLiteral("?fineRevision="), 0, 0);
    QMutexLocker lock(&m_lock);
    const QString theme = QIcon::themeName() + QLatin1Char('|') + QIcon::fallbackThemeName()
        + QLatin1Char('|') + QIcon::themeSearchPaths().join(QLatin1Char(':'))
        + QLatin1Char('|') + QString::number(QGuiApplication::palette().cacheKey());
    // Invalidate lazily also for same-theme icon installations, with no timer
    // waking the app in idle. Theme and palette events invalidate immediately.
    if (m_theme != theme || m_age.hasExpired(60000)) {
        m_cache.clear();
        m_theme = theme;
        m_age.restart();
    }
    const QString key = QString::number(side) + QLatin1Char(':') + name;
    if (const auto *cached = m_cache.object(key)) {
        if (size) *size = cached->size();
        return *cached;
    }
    QIcon icon = QIcon::fromTheme(name);
    if (icon.isNull())
        icon = QIcon::fromTheme(QStringLiteral("text-x-generic"));

    QPixmap pix = icon.pixmap(side, side);
    if (pix.isNull()) {
        pix = QPixmap(side, side);
        pix.fill(Qt::transparent);
    }
    const qsizetype cost = qMax<qsizetype>(1, (qsizetype(pix.width()) * pix.height() * 4 + 1023) / 1024);
    if (cost <= m_cache.maxCost()) m_cache.insert(key, new QPixmap(pix), cost);
    if (size) *size = pix.size();
    return pix;
}
