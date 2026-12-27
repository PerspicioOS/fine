#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QGuiApplication>
#include <QIcon>
#include <QLocale>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QTranslator>
#include <QUrl>

#include "iconprovider.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("Fine");
    app.setOrganizationName("Perspicio");
    app.setApplicationDisplayName("Fine");
    app.setApplicationVersion(QStringLiteral(FINE_VERSION));
    QGuiApplication::setDesktopFileName(QStringLiteral("fine"));
    app.setWindowIcon(QIcon::fromTheme(QStringLiteral("fine")));

    // Traduções embutidas (fine_<idioma>.qm). Sem arquivo para o idioma do sistema, os textos
    // ficam em português, que é o idioma do código.
    QTranslator translator;
    if (translator.load(QLocale(), QStringLiteral("fine"), QStringLiteral("_"), QStringLiteral(":/i18n")))
        app.installTranslator(&translator);

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("Fine - gerenciador de arquivos do Perspicio OS"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addPositionalArgument(QStringLiteral("pasta"),
                                 QStringLiteral("Pasta (ou arquivo) a mostrar."),
                                 QStringLiteral("[pasta]"));
    parser.process(app);

    // Pasta inicial: aceita caminhos e endereços file:// (é assim que outros apps pedem)
    QString startPath;
    const QStringList args = parser.positionalArguments();
    if (!args.isEmpty()) {
        const QUrl url = QUrl::fromUserInput(args.first(), QDir::currentPath(),
                                             QUrl::AssumeLocalFile);
        if (url.isLocalFile()) {
            const QFileInfo fi(url.toLocalFile());
            if (fi.isDir())
                startPath = fi.absoluteFilePath();
            else if (fi.exists())
                startPath = fi.absolutePath();
        }
    }

    // Estilo "Basic": o mais leve, e deixa o visual todo por conta do Perspicio UI.
    QQuickStyle::setStyle("Basic");

    if (QIcon::themeName().isEmpty())
        QIcon::setThemeName("breeze");
    QIcon::setFallbackThemeName("hicolor");

    QQmlApplicationEngine engine;
    auto *icons = new IconProvider;
    engine.addImageProvider("icon", icons);
    engine.rootContext()->setContextProperty(QStringLiteral("fineIcons"), icons);
    engine.rootContext()->setContextProperty(QStringLiteral("startPath"), startPath);

    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed,
                     &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);

    engine.loadFromModule("Fine", "Main");
    return app.exec();
}
