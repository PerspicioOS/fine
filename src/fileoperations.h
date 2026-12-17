#pragma once
#include <QObject>
#include <QStringList>
#include <QThread>
#include <atomic>
#include <QtQml/qqmlregistration.h>

// Copiar, recortar, colar, lixeira, renomear e criar pasta.
// Operações demoradas rodam em outra thread, então a janela nunca trava.
class FileOperations : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(double progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY statusTextChanged)
    Q_PROPERTY(bool canPaste READ canPaste NOTIFY clipboardChanged)

public:
    explicit FileOperations(QObject *parent = nullptr);
    ~FileOperations() override;

    bool busy() const { return m_busy; }
    double progress() const { return m_progress; }
    QString statusText() const { return m_statusText; }
    bool canPaste() const;

    // Área de transferência (compatível com Dolphin e outros apps)
    Q_INVOKABLE void copy(const QStringList &paths);
    Q_INVOKABLE void cut(const QStringList &paths);
    Q_INVOKABLE void paste(const QString &destDir);

    Q_INVOKABLE void trash(const QStringList &paths);

    // Lixeira
    Q_INVOKABLE void restore(const QStringList &paths);
    Q_INVOKABLE void deletePermanently(const QStringList &paths);
    Q_INVOKABLE void emptyTrash();
    Q_INVOKABLE bool isInTrash(const QString &path) const;
    static QString trashFilesDir();
    static QString trashInfoDir();

    Q_INVOKABLE void cancel();

    // Rápidas (síncronas)
    Q_INVOKABLE bool rename(const QString &path, const QString &newName);
    Q_INVOKABLE QString createFolder(const QString &dir, const QString &name);
    Q_INVOKABLE QString suggestFolderName(const QString &dir) const;

signals:
    void busyChanged();
    void progressChanged();
    void statusTextChanged();
    void clipboardChanged();
    void errorOccurred(const QString &message);
    void notice(const QString &message);
    void finished(const QStringList &createdPaths);

private:
    enum class Kind { Copy, Move, Trash, Restore, Delete, EmptyTrash };

    void startJob(Kind kind, const QStringList &sources, const QString &destDir);
    void runJob(Kind kind, QStringList sources, QString destDir);
    void finishJob(const QStringList &errors, const QStringList &created, bool cancelled);
    void setProgress(double value);
    void setStatusText(const QString &text);
    void setClipboard(const QStringList &paths, bool cut);

    bool m_busy = false;
    double m_progress = 0.0;
    QString m_statusText;
    bool m_clearClipboardAfter = false;
    Kind m_kind = Kind::Copy;
    std::atomic<bool> m_cancel{false};
    QThread *m_thread = nullptr;
};
