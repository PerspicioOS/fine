#include "tabmanager.h"
TabManager::TabManager(QObject *parent) : QObject(parent) { addTab({}); }
QVariantList TabManager::items() const {
    QVariantList out;
    for (const auto &t : m_tabs) out << QVariantMap{{"name", t.model->folderName()}, {"path", t.model->path()}};
    return out;
}
bool TabManager::addTab(const QString &path) {
    if (count() >= 32) return false;
    auto *model = new FileModel(this);
    if (!path.isEmpty() && !model->navigateAddress(path)) { delete model; return false; }
    if (count()) { model->setShowHidden(current()->showHidden()); current()->setActive(false); }
    m_tabs.append(Tab{model, {}});
    m_index = count()-1;
    connect(model, &FileModel::pathChanged, this, &TabManager::itemsChanged);
    emit itemsChanged(); emit currentChanged();
    return true;
}
void TabManager::activate(int i) {
    if (i < 0 || i >= count() || i == m_index) return;
    current()->setActive(false);
    m_index = i; current()->setActive(true); emit currentChanged();
}
void TabManager::closeTab(int i) {
    if (i < 0 || i >= count() || count() == 1) return;
    const bool active = i == m_index;
    auto old = m_tabs.takeAt(i);
    old.model->setActive(false);
    old.model->deleteLater();
    if (i < m_index) --m_index;
    if (m_index >= count()) m_index = count()-1;
    if (active) current()->setActive(true);
    emit itemsChanged(); emit currentChanged();
}
