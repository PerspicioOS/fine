#pragma once
#include <QObject>
#include <QVariantList>
#include <QStringList>
#include <QtQml/qqmlregistration.h>

// Lugares fixos da barra lateral (Início, Documentos, Downloads...)
class Places : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList favorites READ favorites NOTIFY favoritesChanged)
    Q_PROPERTY(QVariantList items READ items CONSTANT)

public:
    explicit Places(QObject *parent = nullptr);
    QVariantList items() const { return m_items; }

    QVariantList favorites() const;
    Q_INVOKABLE bool isFavorite(const QString &path) const;
    Q_INVOKABLE bool toggleFavorite(const QString &path);
    Q_INVOKABLE void removeFavorite(const QString &path);
signals:
    void favoritesChanged();
private:
    QStringList m_favorites;
    void saveFavorites();
    QVariantList m_items;
};
