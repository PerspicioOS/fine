#pragma once
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

// Aplicativos instalados (arquivos .desktop): lista quem abre um tipo de arquivo ("Abrir com")
// e abre arquivos com o aplicativo escolhido.
class Apps : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit Apps(QObject *parent = nullptr);

    // [{id, name, icon}] dos aplicativos que sabem abrir este arquivo (os mais específicos primeiro)
    Q_INVOKABLE QVariantList appsFor(const QString &path);
    // Todos os aplicativos visíveis no menu, em ordem alfabética
    Q_INVOKABLE QVariantList allApps();
    // Abre os arquivos com o aplicativo; makeDefault = passa a ser o padrão para esse tipo
    Q_INVOKABLE bool openWith(const QStringList &paths, const QString &desktopId, bool makeDefault);
    Q_INVOKABLE QString mimeName(const QString &path) const;

    struct App {
        QString id;          // nome do arquivo .desktop (ex.: "org.kde.kate.desktop")
        QString name;
        QString icon;
        QString exec;
        QString file;        // caminho do .desktop
        QStringList mimes;
    };

    // Aplicativo padrão do usuário para um tipo MIME (padrão XDG; "xdg-mime query default").
    // Vazio se não houver nenhum ou se o xdg-mime não estiver instalado.
    static QString defaultAppId(const QString &mime);

    // Usados nos testes
    static QStringList desktopDirs();
    static QList<App> loadApps();
    static QStringList buildArguments(const QString &exec, const App &app, const QStringList &paths);
};
