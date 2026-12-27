#pragma once
#include <QAbstractListModel>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QTimer>
#include <QVariantMap>
#include <QThreadPool>
#include <memory>
#include "directoryreader.h"
#include <QtQml/qqmlregistration.h>

// Lista os arquivos da pasta atual e cuida da navegação (voltar, avançar, subir).
class FileModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString path READ path WRITE setPath NOTIFY pathChanged)
    Q_PROPERTY(QString folderName READ folderName NOTIFY pathChanged)
    Q_PROPERTY(QString filter READ filter WRITE setFilter NOTIFY filterChanged)
    Q_PROPERTY(bool showHidden READ showHidden WRITE setShowHidden NOTIFY showHiddenChanged)
    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY historyChanged)
    Q_PROPERTY(bool canGoForward READ canGoForward NOTIFY historyChanged)
    Q_PROPERTY(bool canGoUp READ canGoUp NOTIFY pathChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(int sortKey READ sortKey NOTIFY sortChanged)
    Q_PROPERTY(bool descending READ descending NOTIFY sortChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(QVariantMap directorySummary READ directorySummary NOTIFY summaryChanged)

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        PathRole,
        IsDirRole,
        SizeTextRole,
        ModifiedRole,
        IconRole,
        ThumbnailCandidateRole,
        ThumbnailStampRole
    };

    explicit FileModel(QObject *parent = nullptr);
    ~FileModel() override;
    bool loading() const { return m_loading; }

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    QString path() const { return m_path; }
    void setPath(const QString &path);
    QString folderName() const;

    QString filter() const { return m_filter; }
    void setFilter(const QString &filter);

    bool showHidden() const { return m_showHidden; }
    void setShowHidden(bool show);

    bool canGoBack() const { return m_historyPos > 0; }
    bool canGoForward() const { return m_historyPos < m_history.size() - 1; }
    bool canGoUp() const;

    int sortKey() const { return m_sort.key; }
    bool descending() const { return m_sort.descending; }
    Q_INVOKABLE void setSort(int key, bool descending);
    Q_INVOKABLE bool navigateAddress(const QString &address);
    void setActive(bool active);
    Q_INVOKABLE void open(int row);
    Q_INVOKABLE void goBack();
    Q_INVOKABLE void goForward();
    Q_INVOKABLE void goUp();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE QStringList pathsAt(const QVariantList &rows) const;
    Q_INVOKABLE QString nameAt(int row) const;
    Q_INVOKABLE bool isDirAt(int row) const;
    Q_INVOKABLE int indexOfPath(const QString &path) const;
    Q_INVOKABLE QVariantList rowsForPaths(const QStringList &paths) const;
    Q_INVOKABLE QString pathAt(int row) const;
    QVariantMap directorySummary() const;
    Q_INVOKABLE QVariantMap selectionSummary(const QVariantList &rows) const;
    Q_INVOKABLE QStringList urlsAt(const QVariantList &rows) const;   // file:// para arrastar

signals:
    void pathChanged();
    void sortChanged();
    void navigationError(const QString &message);
    void filterChanged();
    void showHiddenChanged();
    void historyChanged();
    void countChanged();
    void summaryChanged();
    void loadingChanged();
    void loadFinished();
    void contentsAboutToChange();
    void contentsChanged();

private:
    using Entry = DirectoryReader::Entry;
    using Entries = DirectoryReader::Entries;
    bool navigate(const QString &path, bool addToHistory);
    bool lessEntry(const Entry &a, const Entry &b) const { return DirectoryReader::less(a, b, m_sort); }
    void beginLoad(bool progressive);
    void acceptBatch(quint64 generation, Entries &&entries, bool progressive);
    void finishLoad(quint64 generation, const DirectoryReader::Result &result, bool progressive);
    void setLoading(bool value);
    void rebuildVisible();
    void applyVisible(const Entries &desired);
    bool matches(const Entry &entry) const;
    void scheduleRefresh();
    struct Summary {
        int files = 0, folders = 0, known = 0;
        quint64 bytes = 0;
        bool overflow = false;
        void include(const Entry &entry);
        QVariantMap map() const;
    };
    Summary m_summary;

    DirectoryReader::Sort m_sort;
    bool m_active = true, m_dirty = false;
    QString m_path;
    QString m_filter;
    bool m_showHidden = false;
    Entries m_entries;
    Entries m_all;
    Entries m_pending;
    QThreadPool m_pool;
    std::shared_ptr<std::atomic_bool> m_cancel;
    quint64 m_generation = 0;
    bool m_loading = false;
    bool m_refreshPending = false;
    QStringList m_history;
    int m_historyPos = -1;
    QFileSystemWatcher m_watcher;
    QTimer m_refreshTimer;
};
