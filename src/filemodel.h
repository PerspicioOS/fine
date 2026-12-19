#pragma once
#include <QAbstractListModel>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QTimer>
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
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles {
        NameRole = Qt::UserRole + 1,
        PathRole,
        IsDirRole,
        SizeTextRole,
        ModifiedRole,
        IconRole
    };

    explicit FileModel(QObject *parent = nullptr);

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

    Q_INVOKABLE void open(int row);
    Q_INVOKABLE void goBack();
    Q_INVOKABLE void goForward();
    Q_INVOKABLE void goUp();
    Q_INVOKABLE void refresh();
    Q_INVOKABLE QStringList pathsAt(const QVariantList &rows) const;
    Q_INVOKABLE QString nameAt(int row) const;
    Q_INVOKABLE bool isDirAt(int row) const;
    Q_INVOKABLE int indexOfPath(const QString &path) const;
    Q_INVOKABLE QStringList urlsAt(const QVariantList &rows) const;   // file:// para arrastar

signals:
    void pathChanged();
    void filterChanged();
    void showHiddenChanged();
    void historyChanged();
    void countChanged();

private:
    struct Entry {
        QString name;
        QString path;
        bool isDir;
        QString sizeText;
        QString modified;
        QString icon;
    };

    void navigate(const QString &path, bool addToHistory);
    void load();

    QString m_path;
    QString m_filter;
    bool m_showHidden = false;
    QList<Entry> m_entries;
    QStringList m_history;
    int m_historyPos = -1;
    QFileSystemWatcher m_watcher;
    QStringList m_extraWatched;   // lixeiras de discos externos (quando a Lixeira está aberta)
    QTimer m_refreshTimer;
};
