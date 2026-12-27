#pragma once
#include "filemodel.h"
#include <QVariantMap>
#include <QVariantList>
class TabManager : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(FileModel* current READ current NOTIFY currentChanged)
    Q_PROPERTY(int index READ index NOTIFY currentChanged)
    Q_PROPERTY(int count READ count NOTIFY itemsChanged)
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged)
public:
    explicit TabManager(QObject *parent = nullptr);
    FileModel *current() const { return m_tabs.at(m_index).model; }
    int index() const { return m_index; }
    int count() const { return m_tabs.size(); }
    QVariantList items() const;
    Q_INVOKABLE bool addTab(const QString &path);
    Q_INVOKABLE void activate(int index);
    Q_INVOKABLE void closeTab(int index);
    Q_INVOKABLE void saveState(const QVariantMap &state) { m_tabs[m_index].state = state; }
    Q_INVOKABLE QVariantMap state() const { return m_tabs.at(m_index).state; }
signals:
    void currentChanged();
    void itemsChanged();
private:
    struct Tab { FileModel *model; QVariantMap state; };
    QList<Tab> m_tabs;
    int m_index = 0;
};
