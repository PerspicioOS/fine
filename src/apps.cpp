#include "apps.h"

#include <QCache>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileSystemWatcher>
#include <QPointer>
#include <QThread>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QLocale>
#include <QMimeDatabase>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <algorithm>

namespace {

// Lê o grupo [Desktop Entry] de um arquivo .desktop (sem depender de QSettings, que
// trata ";" como lista e "[pt_BR]" de um jeito que atrapalha aqui).
QHash<QString, QString> readDesktopEntry(const QString &path)
{
    QHash<QString, QString> map;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return map;

    bool inEntry = false;
    while (!f.atEnd()) {
        const QString line = QString::fromUtf8(f.readLine()).trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        if (line.startsWith(QLatin1Char('['))) {
            inEntry = (line == QLatin1String("[Desktop Entry]"));
            continue;
        }
        if (!inEntry)
            continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0)
            continue;
        map.insert(line.left(eq).trimmed(), line.mid(eq + 1).trimmed());
    }
    return map;
}

// "Name[pt_BR]" > "Name[pt]" > "Name"
QString localized(const QHash<QString, QString> &e, const QString &key)
{
    const QString loc = QLocale().name();                    // pt_BR
    const QString lang = loc.section(QLatin1Char('_'), 0, 0); // pt
    for (const QString &k : {QStringLiteral("%1[%2]").arg(key, loc),
                             QStringLiteral("%1[%2]").arg(key, lang), key}) {
        const auto it = e.constFind(k);
        if (it != e.cend() && !it->isEmpty())
            return *it;
    }
    return {};
}

bool listContains(const QString &value, const QString &item)
{
    return value.split(QLatin1Char(';'), Qt::SkipEmptyParts).contains(item);
}

QString currentDesktop()
{
    const QString d = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
    return d.isEmpty() ? QStringLiteral("KDE") : d.section(QLatin1Char(':'), 0, 0);
}

// Only accessed on the GUI/application thread. Other threads bypass it.
// Watch files and directories, including parents for not-yet-created files;
// expiry covers nested/unwatched directories, changed environment and TryExec.
class CatalogCache : public QObject {
public:
    explicit CatalogCache(QObject *owner) : QObject(owner) {
        connect(&watcher, &QFileSystemWatcher::fileChanged, this, [this] { invalidate(); });
        connect(&watcher, &QFileSystemWatcher::directoryChanged, this, [this] { invalidate(); });
    }
    void invalidate() {
        age.invalidate();
        catalog.clear();
        hasCatalog = false;
        defaults.clear();
        associations.clear();
    }
    void watch(const QString &path) {
        if (watched.size() >= 1024 || path.isEmpty()) return;
        QString existing = path;
        while (!QFileInfo::exists(existing)) {
            const auto parent = QFileInfo(existing).absolutePath();
            if (parent == existing) return;
            existing = parent;
        }
        if (watched.contains(existing)) return;
        if (watcher.addPath(existing)) watched.insert(existing);
    }
    void prepare() {
        const QString context = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation).join('|')
            + QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation).join('|')
            + currentDesktop() + QLocale().name() + qEnvironmentVariable("PATH");
        if (age.isValid() && !age.hasExpired(15000) && key == context) return;
        invalidate();
        const auto paths = watcher.files() + watcher.directories();
        if (!paths.isEmpty()) watcher.removePaths(paths);
        watched.clear();
        key = context;
        age.start();
        const QStringList baseNames = {QStringLiteral("mimeapps.list"),
            currentDesktop().toLower() + QStringLiteral("-mimeapps.list"),
            QStringLiteral("defaults.list"), QStringLiteral("mimeinfo.cache")};
        QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::GenericConfigLocation);
        for (const auto &data : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation))
            dirs << QDir(data).filePath(QStringLiteral("applications"));
        for (const auto &dir : dirs) {
            watch(dir);
            for (const auto &name : baseNames) watch(QDir(dir).filePath(name));
        }
    }
    QFileSystemWatcher watcher;
    QSet<QString> watched;
    QElapsedTimer age;
    QString key;
    bool hasCatalog = false;
    QList<Apps::App> catalog;
    QCache<QString, QString> defaults{256}; // 256 MIME defaults
    QCache<QString, QVariantList> associations{1024}; // cost is result rows
};

CatalogCache *cache()
{
    auto *app = QCoreApplication::instance();
    if (!app || QThread::currentThread() != app->thread()) return nullptr;
    static QPointer<CatalogCache> instance;
    if (!instance) instance = new CatalogCache(app);
    instance->prepare();
    return instance;
}
} // namespace

Apps::Apps(QObject *parent)
    : QObject(parent)
{
}

QString Apps::defaultAppId(const QString &mime)
{
    auto *c = cache();
    if (c) {
        if (const auto *found = c->defaults.object(mime)) return *found;
    }
    const QString xdgMime = QStandardPaths::findExecutable(QStringLiteral("xdg-mime"));
    if (xdgMime.isEmpty() || mime.isEmpty())
        return {};
    QProcess pr;
    pr.start(xdgMime, {QStringLiteral("query"), QStringLiteral("default"), mime});
    if (!pr.waitForFinished(3000) || pr.exitStatus() != QProcess::NormalExit || pr.exitCode() != 0) {
        pr.kill();
        return {};
    }
    const QString result = QString::fromUtf8(pr.readAllStandardOutput()).trimmed();
    if (c && mime.size() <= 512 && result.size() <= 1024)
        c->defaults.insert(mime, new QString(result));
    return result;
}

QStringList Apps::desktopDirs()
{
    return QStandardPaths::locateAll(QStandardPaths::ApplicationsLocation, QString(),
                                     QStandardPaths::LocateDirectory);
}

static QList<Apps::App> scanApps(CatalogCache *c = nullptr)
{
    QList<Apps::App> apps;
    QSet<QString> seen;
    const QString desktop = currentDesktop();

    for (const QString &dirPath : Apps::desktopDirs()) {
        if (c) c->watch(dirPath);
        QDir dir(dirPath);
        QDirIterator it(dirPath, {QStringLiteral("*.desktop")}, QDir::Files,
                        QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
        while (it.hasNext()) {
            const QString file = it.next();
            if (c) { c->watch(QFileInfo(file).absolutePath()); c->watch(file); }
            // id = caminho relativo com "/" trocado por "-" (padrão do freedesktop)
            QString id = dir.relativeFilePath(file);
            id.replace(QLatin1Char('/'), QLatin1Char('-'));
            if (seen.contains(id))
                continue;                       // o primeiro (mais pessoal) vence
            seen.insert(id);

            const auto e = readDesktopEntry(file);
            if (e.value(QStringLiteral("Type")) != QLatin1String("Application"))
                continue;
            if (e.value(QStringLiteral("NoDisplay")) == QLatin1String("true")
                || e.value(QStringLiteral("Hidden")) == QLatin1String("true")
                || e.value(QStringLiteral("Terminal")) == QLatin1String("true"))
                continue;
            const QString only = e.value(QStringLiteral("OnlyShowIn"));
            const QString notIn = e.value(QStringLiteral("NotShowIn"));
            if (!only.isEmpty() && !listContains(only, desktop))
                continue;
            if (!notIn.isEmpty() && listContains(notIn, desktop))
                continue;
            const QString tryExec = e.value(QStringLiteral("TryExec"));
            if (!tryExec.isEmpty()
                && QStandardPaths::findExecutable(tryExec).isEmpty()
                && !QFileInfo(tryExec).isExecutable())
                continue;

            Apps::App a;
            a.id = id;
            a.name = localized(e, QStringLiteral("Name"));
            a.icon = e.value(QStringLiteral("Icon"));
            a.exec = e.value(QStringLiteral("Exec"));
            a.file = file;
            a.mimes = e.value(QStringLiteral("MimeType")).split(QLatin1Char(';'), Qt::SkipEmptyParts);
            if (a.name.isEmpty() || a.exec.isEmpty())
                continue;
            apps << a;
        }
    }
    return apps;
}

QList<Apps::App> Apps::loadApps()
{
    auto *c = cache();
    if (c && c->hasCatalog) return c->catalog;
    auto apps = scanApps(c);
    // Never truncate the menu. An exceptionally large catalog is simply
    // not retained; account for UTF-16 strings and per-app/list overhead.
    qsizetype bytes = 0;
    for (const auto &a : std::as_const(apps)) {
        bytes += 256 + 2 * (a.id.size() + a.name.size() + a.icon.size() + a.exec.size() + a.file.size());
        for (const auto &mime : a.mimes) bytes += 32 + 2 * mime.size();
    }
    if (c && apps.size() <= 4096 && bytes <= 2 * 1024 * 1024) {
        c->catalog = apps;
        c->hasCatalog = true;
    }
    return apps;
}

static QVariantMap toMap(const Apps::App &a)
{
    return {{QStringLiteral("id"), a.id}, {QStringLiteral("name"), a.name},
            {QStringLiteral("icon"), a.icon}};
}

QString Apps::mimeName(const QString &path) const
{
    return QMimeDatabase().mimeTypeForFile(path).name();
}

QVariantList Apps::appsFor(const QString &path)
{
    const QMimeType mime = QMimeDatabase().mimeTypeForFile(path);
    auto *c = cache();
    if (c) {
        if (const auto *found = c->associations.object(mime.name())) return *found;
    }
    QStringList exact{mime.name()};
    exact << mime.aliases();
    const QStringList parents = mime.allAncestors();

    QList<App> apps = loadApps();
    QList<App> first, second;
    for (const App &a : std::as_const(apps)) {
        bool isExact = false, isParent = false;
        for (const QString &m : std::as_const(a.mimes)) {
            if (exact.contains(m)) isExact = true;
            else if (parents.contains(m) && m != QLatin1String("application/octet-stream")) isParent = true;
        }
        if (isExact) first << a;
        else if (isParent) second << a;
    }
    const auto byName = [](const App &x, const App &y) {
        return x.name.compare(y.name, Qt::CaseInsensitive) < 0;
    };
    std::sort(first.begin(), first.end(), byName);
    std::sort(second.begin(), second.end(), byName);

    QVariantList out;
    for (const App &a : std::as_const(first)) out << toMap(a);
    for (const App &a : std::as_const(second)) out << toMap(a);
    if (c && c->hasCatalog && out.size() <= 1024)
        c->associations.insert(mime.name(), new QVariantList(out), qMax<qsizetype>(1, out.size()));
    return out;
}

QVariantList Apps::allApps()
{
    QList<App> apps = loadApps();
    std::sort(apps.begin(), apps.end(), [](const App &x, const App &y) {
        return x.name.compare(y.name, Qt::CaseInsensitive) < 0;
    });
    QVariantList out;
    for (const App &a : std::as_const(apps))
        out << toMap(a);
    return out;
}

QStringList Apps::buildArguments(const QString &exec, const App &app, const QStringList &paths)
{
    QStringList tokens = QProcess::splitCommand(exec);
    QStringList args;

    const auto urlOf = [](const QString &p) {
        return QString::fromLatin1(QUrl::fromLocalFile(p).toEncoded());
    };

    bool usedFile = false;
    for (QString t : std::as_const(tokens)) {
        if (t == QLatin1String("%f")) { if (!paths.isEmpty()) args << paths.first(); usedFile = true; continue; }
        if (t == QLatin1String("%F")) { args << paths; usedFile = true; continue; }
        if (t == QLatin1String("%u")) { if (!paths.isEmpty()) args << urlOf(paths.first()); usedFile = true; continue; }
        if (t == QLatin1String("%U")) { for (const QString &p : paths) args << urlOf(p); usedFile = true; continue; }
        if (t == QLatin1String("%i")) { if (!app.icon.isEmpty()) args << QStringLiteral("--icon") << app.icon; continue; }

        // códigos "grudados" em outro texto (ex.: --file=%f)
        t.replace(QLatin1String("%%"), QLatin1String("\x01"));
        if (t.contains(QLatin1String("%f")) || t.contains(QLatin1String("%F"))) {
            t.replace(QLatin1String("%f"), paths.value(0)); t.replace(QLatin1String("%F"), paths.value(0));
            usedFile = true;
        }
        if (t.contains(QLatin1String("%u")) || t.contains(QLatin1String("%U"))) {
            t.replace(QLatin1String("%u"), urlOf(paths.value(0))); t.replace(QLatin1String("%U"), urlOf(paths.value(0)));
            usedFile = true;
        }
        t.replace(QLatin1String("%c"), app.name);
        t.replace(QLatin1String("%k"), app.file);
        static const QStringList dropCodes{QStringLiteral("%d"), QStringLiteral("%D"), QStringLiteral("%n"),
                                           QStringLiteral("%N"), QStringLiteral("%v"), QStringLiteral("%m")};
        for (const QString &c : dropCodes) t.remove(c);
        t.replace(QLatin1String("\x01"), QLatin1String("%"));
        if (!t.isEmpty())
            args << t;
    }
    // aplicativo sem código de arquivo no Exec: entrega o arquivo no fim, como o "xdg-open" faria
    if (!usedFile)
        args << paths;
    return args;
}

bool Apps::openWith(const QStringList &paths, const QString &desktopId, bool makeDefault)
{
    if (paths.isEmpty())
        return false;

    // Never launch a cached Exec line: re-read the installed desktop entry
    // at action time, retaining the validation and precedence of teste2.
    const QList<App> apps = scanApps();
    const auto it = std::find_if(apps.cbegin(), apps.cend(),
                                 [&](const App &a) { return a.id == desktopId; });
    if (it == apps.cend())
        return false;

    QStringList args = buildArguments(it->exec, *it, paths);
    if (args.isEmpty())
        return false;
    const QString program = args.takeFirst();

    if (makeDefault) {
        const QString xdgMime = QStandardPaths::findExecutable(QStringLiteral("xdg-mime"));
        if (!xdgMime.isEmpty()) {
            const QString mime = mimeName(paths.first());
            QProcess::execute(xdgMime, {QStringLiteral("default"), desktopId, mime});
            if (auto *c = cache()) c->invalidate();
        }
    }
    return QProcess::startDetached(program, args, QFileInfo(paths.first()).absolutePath());
}
