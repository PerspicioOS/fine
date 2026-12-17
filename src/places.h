#pragma once
#include <QObject>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

// Lugares fixos da barra lateral (Início, Documentos, Downloads...)
class Places : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVariantList items READ items CONSTANT)

public:
    explicit Places(QObject *parent = nullptr);
    QVariantList items() const { return m_items; }

private:
    QVariantList m_items;
};
