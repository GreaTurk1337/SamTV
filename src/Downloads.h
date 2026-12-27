#pragma once
#include <QAbstractListModel>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>

// Saves movies and episodes to the disk one by one. The queue is in user.db and unfinished files continue where they stopped.
class Downloads : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum State { Waiting, Done, Failed };
    enum Role { Title = Qt::UserRole + 1, Status, Progress, Ready };

    explicit Downloads(const QString &folder, QObject *parent = nullptr);
    int rowCount(const QModelIndex & = {}) const override { return int(m_jobs.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    bool busy() const;              // something is downloading or waiting
    void setPaused(bool paused);    // many accounts allow one connection, so downloads wait while you watch
    Q_INVOKABLE bool add(const QString &url, const QString &title);  // false when it is already in the list
    Q_INVOKABLE QString file(int row) const;  // empty when it is not ready
    Q_INVOKABLE void retry(int row);
    Q_INVOKABLE void remove(int row);         // deletes the file too

signals:
    void countChanged();

private:
    struct Job { qint64 id = 0; QString title, url, file; qint64 size = 0, got = 0; State state = Waiting; QString error; };
    void next();
    void headers();
    void pump(qint64 limit);
    void finished();
    void stop();
    void fail(const QString &error);
    void save(const Job &job);
    void touch(int row) { emit dataChanged(index(row), index(row)); }
    Job *current();

    QString m_folder;
    QList<Job> m_jobs;
    QNetworkAccessManager m_net;
    QNetworkReply *m_reply = nullptr;
    QFile m_part;
    QTimer m_pump, m_start;
    qint64 m_current = 0;
    int m_attempts = 0;
    bool m_paused = false, m_accepted = false;
};
