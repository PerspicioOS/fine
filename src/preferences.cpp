#include "preferences.h"

#include <QtGlobal>

Preferences::Preferences(QObject *parent)
    : QObject(parent)
    , m_settings(QStringLiteral("Perspicio"), QStringLiteral("Fine"))
{
    m_iconSize = qBound(kMinIconSize,
                        m_settings.value(QStringLiteral("view/iconSize"), kDefaultIconSize).toInt(),
                        kMaxIconSize);
    m_gridMode = m_settings.value(QStringLiteral("view/gridMode"), true).toBool();
    m_showThumbnails = m_settings.value(QStringLiteral("view/showThumbnails"), true).toBool();
    m_showHidden = m_settings.value(QStringLiteral("view/showHidden"), false).toBool();
}

void Preferences::setIconSize(int size)
{
    size = qBound(kMinIconSize, size, kMaxIconSize);
    if (size == m_iconSize)
        return;
    m_iconSize = size;
    m_settings.setValue(QStringLiteral("view/iconSize"), size);
    emit iconSizeChanged();
}

void Preferences::setGridMode(bool grid)
{
    if (grid == m_gridMode)
        return;
    m_gridMode = grid;
    m_settings.setValue(QStringLiteral("view/gridMode"), grid);
    emit gridModeChanged();
}

void Preferences::setShowHidden(bool show)
{
    if (show == m_showHidden)
        return;
    m_showHidden = show;
    m_settings.setValue(QStringLiteral("view/showHidden"), show);
    emit showHiddenChanged();
}

void Preferences::setShowThumbnails(bool show)
{
    if (m_showThumbnails == show) return;
    m_showThumbnails = show;
    m_settings.setValue(QStringLiteral("view/showThumbnails"), show);
    emit showThumbnailsChanged();
}
