#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QStringList>

// Abre o emulador de terminal do usuário numa pasta ("Abrir no terminal").
//
// O programa é procurado nesta ordem (o primeiro que existir vale):
//   1. o terminal padrão escolhido nas configurações do KDE (kdeglobals);
//   2. xdg-terminal-exec (padrão freedesktop);
//   3. perspicio-terminal (futuro terminal nativo do Perspicio OS);
//   4. x-terminal-emulator (alternativa do Debian, que o usuário pode trocar);
//   5. uma lista de emuladores conhecidos (Konsole, GNOME Terminal, Xfce, Kitty, Alacritty…).
// Nenhum deles é obrigatório. O programa é iniciado com QProcess, sem shell: o caminho da pasta
// vai como argumento e como diretório de trabalho do processo, nunca dentro de um comando.
class TerminalLauncher : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)

public:
    explicit TerminalLauncher(QObject *parent = nullptr);

    // Uma pasta local que dá para abrir num terminal (existe, é pasta, pode ser acessada)
    Q_INVOKABLE bool canOpen(const QString &dir) const;

    // Abre o terminal na pasta. Em caso de falha, devolve false e deixa a mensagem em errorString.
    Q_INVOKABLE bool open(const QString &dir);

    QString errorString() const { return m_error; }

    // Como o terminal deve ser chamado: programa, argumentos fixos e como passar a pasta.
    struct Command {
        QString program;        // caminho completo do executável
        QStringList arguments;  // argumentos antes da pasta
        QString dirArgument;    // ex.: "--workdir" (pasta como argumento seguinte) ou
                                // "--working-directory=" (junto, quando termina com "=")
        bool valid() const { return !program.isEmpty(); }
    };

    // Descobre o terminal (público para os testes). Usa o PATH atual e o kdeglobals informado
    // ("" = ~/.config/kdeglobals).
    static Command findTerminal(const QString &kdeglobalsPath = QString());
    // Monta a lista de argumentos para abrir a pasta
    static QStringList argumentsFor(const Command &cmd, const QString &dir);

signals:
    void errorStringChanged();

private:
    void setError(const QString &message);
    QString m_error;
};
