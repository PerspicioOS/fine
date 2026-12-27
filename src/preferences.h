#pragma once
#include <QObject>
#include <QSettings>
#include <QtQml/qqmlregistration.h>

// Preferências lembradas entre uma abertura e outra (~/.config/Perspicio/Fine.conf)
class Preferences : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int iconSize READ iconSize WRITE setIconSize NOTIFY iconSizeChanged)
    Q_PROPERTY(bool gridMode READ gridMode WRITE setGridMode NOTIFY gridModeChanged)
    Q_PROPERTY(bool showThumbnails READ showThumbnails WRITE setShowThumbnails NOTIFY showThumbnailsChanged)
    Q_PROPERTY(bool showHidden READ showHidden WRITE setShowHidden NOTIFY showHiddenChanged)

public:
    explicit Preferences(QObject *parent = nullptr);

    int iconSize() const { return m_iconSize; }
    void setIconSize(int size);
    bool gridMode() const { return m_gridMode; }
    void setGridMode(bool grid);
    bool showThumbnails() const { return m_showThumbnails; }
    void setShowThumbnails(bool show);

    bool showHidden() const { return m_showHidden; }
    void setShowHidden(bool show);

    static constexpr int kMinIconSize = 36;
    static constexpr int kMaxIconSize = 144;
    static constexpr int kDefaultIconSize = 60;

signals:
    void iconSizeChanged();
    void gridModeChanged();
    void showHiddenChanged();
    void showThumbnailsChanged();

private:
    QSettings m_settings;
    int m_iconSize;
    bool m_gridMode;
    bool m_showHidden;
    bool m_showThumbnails;
};
