#pragma once
#include "Import.h"
#include <QDateTime>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

// The channel source of the open profile: refreshes it in the background and hands out the address to play.
class Library : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(QDateTime updated READ updated NOTIFY changed)

public:
    explicit Library(const Source &source, QObject *parent = nullptr);
    QString status() const { return m_status; }
    bool busy() const { return m_busy; }
    QDateTime updated() const { return lastImport(); }
    void start();
    Q_INVOKABLE void refresh() { update({ 0, 1, 2 }); }
    Q_INVOKABLE QString url(qint64 itemId) const;  // empty: a series, ask for its episodes first
    Q_INVOKABLE void requestEpisodes(qint64 itemId);

signals:
    void changed();
    void imported(int kind);
    void guideChanged();
    void episodesReady(qint64 itemId, const QVariantList &episodes, const QString &error);

private:
    void update(const QList<int> &kinds);

    Source m_source;
    QString m_status;
    QTimer m_timer;
    bool m_busy = false;
};
