#include "Downloads.h"
#include "Db.h"
#include "Secret.h"
#include <QDir>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QStorageInfo>
#include <QUrl>

static constexpr qint64 Reserve = 5LL << 30;    // keep this much free for Windows
static constexpr qint64 Slice = 512 * 1024;     // every 100 ms: at most 5 MB/s, so a download never fills the whole connection

static void run(QSqlQuery &q)
{
    if (!q.exec())
        qFatal("SQL: %s", qPrintable(q.lastError().text()));
}

static QString size(qint64 bytes) { return QString::number(bytes / 1e9, 'f', 1) + " GB"; }

Downloads::Downloads(const QString &folder, QObject *parent)
    : QAbstractListModel(parent), m_folder(folder)
{
    QSqlQuery q(Db::connection());
    q.prepare("SELECT id,title,url,file,size,state,error FROM me.download ORDER BY id");
    run(q);
    while (q.next()) {
        Job j { q.value(0).toLongLong(), q.value(1).toString(), Secret::open(q.value(2).toString()), q.value(3).toString(), q.value(4).toLongLong(), 0, State(q.value(5).toInt()), q.value(6).toString() };
        j.got = QFileInfo(j.state == Done ? j.file : j.file + ".part").size();
        if (j.state == Done && !QFile::exists(j.file)) {
            j.state = Failed;
            j.error = "The file is missing";
        }
        m_jobs += j;
    }
    m_pump.setInterval(100);
    connect(&m_pump, &QTimer::timeout, this, [this] { pump(Slice); });
    m_start.setSingleShot(true);
    connect(&m_start, &QTimer::timeout, this, &Downloads::next);
    m_start.start(5000);
}

QVariant Downloads::data(const QModelIndex &index, int role) const
{
    const Job &j = m_jobs.at(index.row());
    switch (role) {
    case Title: return j.title;
    case Ready: return j.state == Done;
    case Progress: return j.state == Done ? 1.0 : j.size > 0 ? double(j.got) / j.size : 0.0;
    case Status:
        if (j.state == Done) return "Ready, " + size(j.got);
        if (j.state == Failed) return j.error;
        if (m_paused) return "Paused while you watch";
        if (j.id != m_current) return "Waiting";
        return j.size > 0 ? QString("%1% of %2").arg(100 * j.got / j.size).arg(size(j.size)) : "Starting";
    }
    return {};
}

QHash<int, QByteArray> Downloads::roleNames() const
{
    return { { Title, "title" }, { Status, "status" }, { Progress, "progress" }, { Ready, "ready" } };
}

bool Downloads::busy() const
{
    return std::any_of(m_jobs.begin(), m_jobs.end(), [](const Job &j) { return j.state == Waiting; });
}

Downloads::Job *Downloads::current()
{
    for (Job &j : m_jobs)
        if (j.id == m_current)
            return &j;
    return nullptr;
}

void Downloads::setPaused(bool paused)
{
    if (paused == m_paused)
        return;
    m_paused = paused;
    if (paused)
        stop();
    else
        m_start.start(5000);  // give the server time to close the previous connection
    if (!m_jobs.isEmpty())
        emit dataChanged(index(0), index(rowCount() - 1));
}

bool Downloads::add(const QString &url, const QString &title)
{
    const QString path = QUrl(url).path();
    for (const Job &j : m_jobs)
        if (QUrl(j.url).path() == path)
            return false;
    Job j;
    j.title = title;
    j.url = url;
    QSqlQuery q(Db::connection());
    q.prepare("INSERT INTO me.download(title,url,file,size,state,error) VALUES(?,?,'',0,0,'')");
    q.addBindValue(title);
    q.addBindValue(Secret::seal(url));
    run(q);
    j.id = q.lastInsertId().toLongLong();
    static const QRegularExpression forbidden(R"([<>:"/\\|?*\x00-\x1f])"), extension("^[a-z0-9]{2,5}$");
    QString suffix = QFileInfo(path).suffix().toLower();
    if (!extension.match(suffix).hasMatch())
        suffix = "mp4";
    j.file = QString("%1/%2 [%3].%4").arg(m_folder, QString(title).replace(forbidden, " ").simplified().left(120)).arg(j.id).arg(suffix);
    save(j);
    beginInsertRows({}, rowCount(), rowCount());
    m_jobs += j;
    endInsertRows();
    emit countChanged();
    if (!m_reply && !m_start.isActive())
        next();
    return true;
}

QString Downloads::file(int row) const
{
    return row >= 0 && row < m_jobs.size() && m_jobs[row].state == Done ? m_jobs[row].file : QString();
}

void Downloads::retry(int row)
{
    if (row < 0 || row >= m_jobs.size() || m_jobs[row].state != Failed)
        return;
    m_jobs[row].state = Waiting;
    m_jobs[row].error.clear();
    m_attempts = 0;
    save(m_jobs[row]);
    touch(row);
    if (!m_reply && !m_start.isActive())
        next();
}

void Downloads::remove(int row)
{
    if (row < 0 || row >= m_jobs.size())
        return;
    const Job j = m_jobs[row];
    if (j.id == m_current)
        stop();
    QFile::remove(j.file);
    QFile::remove(j.file + ".part");
    QSqlQuery q(Db::connection());
    q.prepare("DELETE FROM me.download WHERE id=?");
    q.addBindValue(j.id);
    run(q);
    beginRemoveRows({}, row, row);
    m_jobs.removeAt(row);
    endRemoveRows();
    emit countChanged();
    if (!m_reply)
        m_start.start(2000);
}

void Downloads::save(const Job &j)
{
    QSqlQuery q(Db::connection());
    q.prepare("UPDATE me.download SET file=?,size=?,state=?,error=? WHERE id=?");
    for (const QVariant &v : { QVariant(j.file), QVariant(j.size), QVariant(int(j.state)), QVariant(j.error), QVariant(j.id) })
        q.addBindValue(v);
    run(q);
}

void Downloads::next()
{
    if (m_reply || m_paused)
        return;
    const auto job = std::find_if(m_jobs.begin(), m_jobs.end(), [](const Job &j) { return j.state == Waiting; });
    if (job == m_jobs.end())
        return;
    if (m_current != job->id)
        m_attempts = 0;
    m_current = job->id;
    m_accepted = false;
    if (job->url.isEmpty()) {
        fail("The saved address can no longer be read");
        return;
    }
    m_part.setFileName(job->file + ".part");
    if (!QDir().mkpath(m_folder) || !m_part.open(QIODevice::ReadWrite | QIODevice::Append)) {
        fail("Could not write to the disk");
        return;
    }
    job->got = m_part.size();
    QNetworkRequest request { QUrl(job->url) };
    request.setHeader(QNetworkRequest::UserAgentHeader, APP_NAME "/" APP_VERSION);
    request.setTransferTimeout(60000);
    if (job->got > 0)
        request.setRawHeader("Range", "bytes=" + QByteArray::number(job->got) + '-');
    m_reply = m_net.get(request);
    m_reply->setReadBufferSize(2 * Slice);
    connect(m_reply, &QNetworkReply::metaDataChanged, this, &Downloads::headers);
    connect(m_reply, &QNetworkReply::finished, this, &Downloads::finished);
    m_pump.start();
    touch(int(job - m_jobs.begin()));
}

void Downloads::headers()
{
    Job *j = current();
    const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (!j || m_accepted || (status != 200 && status != 206))
        return;  // a redirect or an error; finished() handles errors
    if (m_reply->header(QNetworkRequest::ContentTypeHeader).toString().startsWith("text/"))
        return;  // an error page instead of a film
    if (status == 206 && !m_reply->rawHeader("Content-Range").startsWith("bytes " + QByteArray::number(j->got) + '-'))
        return;  // continuing from another place would damage the file
    if (status == 200) {  // the server cannot continue, start again
        m_part.resize(0);
        j->got = 0;
    }
    const qint64 left = m_reply->header(QNetworkRequest::ContentLengthHeader).toLongLong();
    j->size = left > 0 ? j->got + left : 0;
    m_accepted = true;
    save(*j);
    if (QStorageInfo(m_folder).bytesAvailable() - left < Reserve) {
        stop();
        fail("Not enough disk space");
    }
}

void Downloads::pump(qint64 limit)
{
    Job *j = current();
    if (!m_reply || !j || !m_accepted)
        return;
    const QByteArray data = m_reply->read(limit);
    if (data.isEmpty())
        return;
    if (m_part.write(data) != data.size()) {
        stop();
        fail("Could not write to the disk");
        return;
    }
    j->got += data.size();
    touch(int(j - m_jobs.data()));
}

void Downloads::finished()
{
    pump(m_reply->bytesAvailable());
    Job *j = current();
    if (!m_reply || !j)
        return;
    const bool ok = m_accepted && m_reply->error() == QNetworkReply::NoError && (j->size == 0 || j->got == j->size);
    const int status = m_reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    stop();
    if (ok) {
        if (!QFile::rename(j->file + ".part", j->file)) {
            fail("Could not write to the disk");
            return;
        }
        j->state = Done;
        save(*j);
        touch(int(j - m_jobs.data()));
        m_start.start(2000);
        return;
    }
    if (status == 416) {  // the unfinished file does not match the one on the server
        QFile::remove(j->file + ".part");
        j->got = 0;
    }
    if (++m_attempts < 6)
        m_start.start(15000 * m_attempts);
    else
        fail(status >= 400 ? QString("The server refused it (HTTP %1)").arg(status) : "The connection keeps dropping");
}

void Downloads::stop()
{
    m_pump.stop();
    if (QNetworkReply *reply = std::exchange(m_reply, nullptr)) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    m_part.close();
}

void Downloads::fail(const QString &error)
{
    if (Job *j = current()) {
        j->state = Failed;
        j->error = error;
        save(*j);
        touch(int(j - m_jobs.data()));
    }
    m_start.start(2000);  // go on with the next one
}
