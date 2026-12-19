#include "terminallauncher.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>

namespace {

// Como cada emulador conhecido recebe a pasta de trabalho.
//   dirArg termina com "=": vai junto, num argumento só ("--working-directory=/pasta")
//   senão: dois argumentos ("--workdir" "/pasta")
//   vazio: o emulador não tem opção; vale o diretório de trabalho do processo
struct Known {
    const char *name;
    const char *dirArg;
    const char *prefix;     // argumentos antes da opção da pasta (ex.: wezterm "start")
};

const Known kKnown[] = {
    {"konsole",         "--workdir",            ""},
    {"gnome-terminal",  "--working-directory=", ""},
    {"kgx",             "--working-directory=", ""},
    {"ptyxis",          "--working-directory=", ""},
    {"xfce4-terminal",  "--working-directory=", ""},
    {"mate-terminal",   "--working-directory=", ""},
    {"lxterminal",      "--working-directory=", ""},
    {"terminator",      "--working-directory=", ""},
    {"tilix",           "--working-directory=", ""},
    {"qterminal",       "--workdir",            ""},
    {"kitty",           "--directory",          ""},
    {"alacritty",       "--working-directory",  ""},
    {"foot",            "--working-directory=", ""},
    {"wezterm",         "--cwd",                "start"},
    {"xterm",           "",                     ""},
    {"urxvt",           "",                     ""},
    {"st",              "",                     ""},
    // Futuro terminal nativo do Perspicio OS (convenção proposta; ajustar quando existir)
    {"perspicio-terminal", "--working-directory=", ""},
};

// Terminais procurados no PATH quando o usuário não escolheu nenhum (ordem de preferência)
const char *const kFallbackOrder[] = {
    "konsole", "gnome-terminal", "ptyxis", "kgx", "xfce4-terminal", "mate-terminal", "lxterminal",
    "qterminal", "tilix", "terminator", "kitty", "alacritty", "foot", "wezterm", "xterm",
};

const Known *knownFor(const QString &programPath)
{
    const QString base = QFileInfo(programPath).fileName();
    for (const Known &k : kKnown)
        if (base == QLatin1String(k.name))
            return &k;
    return nullptr;
}

QString which(const QString &name)
{
    if (name.isEmpty())
        return {};
    if (name.contains(QLatin1Char('/'))) {
        const QFileInfo fi(name);
        return (fi.isFile() && fi.isExecutable()) ? fi.absoluteFilePath() : QString();
    }
    return QStandardPaths::findExecutable(name);
}

// Monta o comando a partir de um programa (e argumentos extras) e do que sabemos dele
TerminalLauncher::Command makeCommand(const QString &program, const QStringList &extra = {})
{
    TerminalLauncher::Command c;
    c.program = which(program);
    if (!c.valid())
        return c;
    c.arguments = extra;
    // Descobre o emulador de verdade por trás de links (ex.: x-terminal-emulator -> konsole)
    const QString real = QFileInfo(c.program).canonicalFilePath();
    const Known *k = knownFor(real.isEmpty() ? c.program : real);
    if (!k)
        k = knownFor(c.program);
    if (k) {
        c.dirArgument = QString::fromLatin1(k->dirArg);
        if (*k->prefix)
            c.arguments << QString::fromLatin1(k->prefix);
    }
    return c;
}

}   // namespace

TerminalLauncher::TerminalLauncher(QObject *parent)
    : QObject(parent)
{
}

bool TerminalLauncher::canOpen(const QString &dir) const
{
    if (dir.isEmpty() || dir.contains(QLatin1String("://")))   // endereços remotos ou virtuais
        return false;
    const QFileInfo fi(dir);
    return fi.isAbsolute() && fi.isDir() && fi.isExecutable();
}

TerminalLauncher::Command TerminalLauncher::findTerminal(const QString &kdeglobalsPath)
{
    // 1. Terminal padrão escolhido nas configurações do KDE
    const QString kdeglobals = kdeglobalsPath.isEmpty()
        ? QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/kdeglobals")
        : kdeglobalsPath;
    if (QFileInfo::exists(kdeglobals)) {
        QSettings kde(kdeglobals, QSettings::IniFormat);   // a seção [General] vira a raiz no QSettings
        const QString value = kde.value(QStringLiteral("TerminalApplication")).toString().trimmed();
        if (!value.isEmpty()) {
            QStringList parts = QProcess::splitCommand(value);   // sem shell
            if (!parts.isEmpty()) {
                const QString program = parts.takeFirst();
                Command c = makeCommand(program, parts);
                if (c.valid())
                    return c;
            }
        }
    }

    // 2. xdg-terminal-exec: escolhe o terminal por conta própria e usa o diretório de trabalho
    if (Command c = makeCommand(QStringLiteral("xdg-terminal-exec")); c.valid())
        return c;

    // 3. Futuro terminal nativo
    if (Command c = makeCommand(QStringLiteral("perspicio-terminal")); c.valid())
        return c;

    // 4. Alternativa configurada no Debian
    if (Command c = makeCommand(QStringLiteral("x-terminal-emulator")); c.valid())
        return c;

    // 5. Emuladores conhecidos
    for (const char *name : kFallbackOrder)
        if (Command c = makeCommand(QString::fromLatin1(name)); c.valid())
            return c;

    return {};
}

QStringList TerminalLauncher::argumentsFor(const Command &cmd, const QString &dir)
{
    QStringList args = cmd.arguments;
    const QString opt = cmd.dirArgument;
    if (opt.isEmpty())
        return args;
    if (opt.endsWith(QLatin1Char('=')))
        args << opt + dir;
    else
        args << opt << dir;
    return args;
}

bool TerminalLauncher::open(const QString &dir)
{
    setError(QString());

    if (!canOpen(dir)) {
        setError(tr("Não é possível abrir o terminal neste local."));
        return false;
    }

    const Command cmd = findTerminal();
    if (!cmd.valid()) {
        setError(tr("Nenhum terminal encontrado. Instale um (por exemplo, o Konsole)."));
        return false;
    }

    // Sem shell: o caminho vai como argumento e como diretório de trabalho
    const QStringList args = argumentsFor(cmd, QDir::cleanPath(dir));
    if (!QProcess::startDetached(cmd.program, args, QDir::cleanPath(dir))) {
        setError(tr("Não foi possível abrir o terminal."));
        return false;
    }
    return true;
}

void TerminalLauncher::setError(const QString &message)
{
    if (m_error == message)
        return;
    m_error = message;
    emit errorStringChanged();
}
