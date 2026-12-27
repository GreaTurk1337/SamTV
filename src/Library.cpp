#include "Library.h"
#include "Db.h"
#include "Secret.h"
#include <QSqlQuery>
#include <QtConcurrentRun>

Library::Library(const Source &source, QObject *parent) : QObject(parent), m_source(source) { }

void Library::start()
{
    update(staleKinds(m_source.fingerprint()));
    // The PC may stay on for days; look once an hour for anything that got old.
    connect(&m_timer, &QTimer::timeout, this, [this] { update(staleKinds(m_source.fingerprint())); });
    m_timer.start(3600 * 1000);
}

void Library::update(const QList<int> &kinds)
{
    const bool guide = m_source.isXtream() && (kinds.size() == 3 || guideStale(m_source.fingerprint()));
    if (m_busy || (kinds.isEmpty() && !guide))
        return;
    m_busy = true;
    m_status = kinds.isEmpty() ? "Updating the programme guide" : "Updating the channel list";
    emit changed();
    auto progress = [this](int kind, bool done) {
        QMetaObject::invokeMethod(this, [this, kind, done] {
            static const char *names[] = { "Updating channels", "Updating movies", "Updating series" };
            m_status = names[kind];
            emit changed();
            if (done)
                emit imported(kind);
        });
    };
    // Not Db::pool(): the list stays usable during a download.
    QtConcurrent::run([source = m_source, kinds, guide, progress] {
        const QString error = kinds.isEmpty() ? QString() : importLibrary(source, kinds, progress);
        // Everything works without the guide, so its error is not shown; it is tried again in an hour.
        if (const QString failure = guide && error.isEmpty() ? importGuide(source) : QString(); !failure.isEmpty())
            qWarning("Programme guide: %s", qPrintable(failure));
        return error;
    }).then(this, [this](const QString &error) {
        m_busy = false;
        m_status = error;
        emit changed();
        emit guideChanged();
    });
}

QString Library::url(qint64 itemId) const
{
    QSqlQuery q(Db::connection());
    q.prepare("SELECT url FROM item WHERE id=?");
    q.addBindValue(itemId);
    return q.exec() && q.next() ? Secret::open(q.value(0).toString()) : QString();
}

void Library::requestEpisodes(qint64 itemId)
{
    QSqlQuery q(Db::connection());
    q.prepare("SELECT ext_id FROM item WHERE id=?");
    q.addBindValue(itemId);
    const QString id = q.exec() && q.next() ? q.value(0).toString() : QString();
    using Result = std::pair<QVariantList, QString>;
    QtConcurrent::run([source = m_source, id]() -> Result {
        QString error;
        const QByteArray json = fetchEpisodes(source, id, &error);
        return { error.isEmpty() ? parseEpisodes(json, source) : QVariantList(), error };
    }).then(this, [this, itemId](const Result &r) { emit episodesReady(itemId, r.first, r.second); });
}
