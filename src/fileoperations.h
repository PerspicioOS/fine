#pragma once
#include <QObject>
#include <QStringList>
#include <QVariantList>
#include <QUrl>
#include <QThread>
#include <atomic>
#include "safefiles.h"
#include <QMutex>
#include <QWaitCondition>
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

    // Arquivos compactados e novos arquivos
    Q_INVOKABLE bool isArchive(const QString &path) const;
    Q_INVOKABLE void extract(const QString &archive, const QString &destDir);   // cria uma pasta nova dentro de destDir
    Q_INVOKABLE void compress(const QStringList &paths);                         // cria um .zip ao lado dos itens
    Q_INVOKABLE QString createFile(const QString &dir, const QString &kind);     // txt, md, odt, ods, odp, docx, xlsx
    static QString archiveBaseName(const QString &fileName);   // "foto.tar.gz" -> "foto"
    Q_INVOKABLE bool isInTrash(const QString &path) const;
    static QString trashFilesDir();   // lixeira do computador (pasta pessoal)
    static QStringList trashRoots();      // lixeira do computador + lixeiras dos discos montados
    static QStringList trashFilesDirs();  // a pasta "files" de cada uma

    // Mover/copiar direto (arrastar e soltar, "Mover para…")
    Q_INVOKABLE void moveTo(const QStringList &paths, const QString &destDir);
    Q_INVOKABLE void copyTo(const QStringList &paths, const QString &destDir);
    // "Mesmo disco?" = mesmo volume montado (um pendrive é outro volume). Decide entre mover e copiar.
    Q_INVOKABLE bool sameDevice(const QStringList &paths, const QString &destDir) const;
    Q_INVOKABLE QStringList pathsFromUrls(const QVariantList &urls) const;   // file:// -> caminhos

    Q_INVOKABLE void cancel();
    Q_INVOKABLE void resolveSpecial(const QString &action);

    // Resposta ao aviso de "já existe um item com esse nome":
    // action = "replace", "keep" (manter os dois), "skip" ou "cancel"
    Q_INVOKABLE void resolveConflict(const QString &action, bool applyToAll);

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
    // O trabalho em andamento parou esperando uma decisão (responder com resolveConflict)
    void specialFile(const QString &path, const QString &type);
    void conflict(const QString &name, const QString &destDir, bool isDir, bool isExtract, bool canApplyAll);

private:
    enum class Kind { Copy, Move, Trash, Restore, Delete, EmptyTrash, Extract, Compress };

    void startJob(Kind kind, const QStringList &sources, const QString &destDir);
    void runJob(Kind kind, QStringList sources, QString destDir);
    void runArchiveJob(Kind kind, const QStringList &sources, const QString &destDir);
    void finishJob(const QStringList &errors, const QStringList &created, bool cancelled, int skipped = 0, const QStringList &skippedSpecials = {});
    void setProgress(double value);
    void setStatusText(const QString &text);
    void setClipboard(const QStringList &paths, bool cut);

    enum class Answer { Pending, Replace, Keep, Skip, Cancel };
    Answer askConflict(const QString &name, const QString &destDir, bool isDir, bool isExtract, bool canApplyAll);
    bool askSpecial(const SafeFiles::SpecialFile &error);
    bool m_waitingSpecial = false;
    bool m_skipAllSpecial = false;
    QString m_specialAnswer;
    QMutex m_mutex;
    QWaitCondition m_cond;
    Answer m_answer = Answer::Pending;
    bool m_answerAll = false;
    Answer m_sticky = Answer::Pending;   // "fazer o mesmo para todos"

    bool m_busy = false;
    double m_progress = 0.0;
    QString m_statusText;
    bool m_clearClipboardAfter = false;
    QList<QUrl> m_clipboardUrls;
    Kind m_kind = Kind::Copy;
    std::atomic<bool> m_cancel{false};
    QThread *m_thread = nullptr;
};
