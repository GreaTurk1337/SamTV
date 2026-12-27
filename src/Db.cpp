#include "Db.h"
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QThread>
#include <atomic>

namespace Db {
static QString s_path;

static void run(QSqlQuery &q, const QString &sql = {})
{
    if (!(sql.isEmpty() ? q.exec() : q.exec(sql)))
        qFatal("SQL: %s", qPrintable(q.lastError().text()));
}

void setPath(const QString &path) { s_path = path; }

// Favourites and history have their own file: they survive a damaged list and never wait for an update of it.
static QString userPath() { return QFileInfo(s_path).path() + "/user.db"; }

QThreadPool *pool()
{
    static QThreadPool *p = [] {
        auto *p = new QThreadPool;
        p->setMaxThreadCount(1);
        p->setExpiryTimeout(-1);  // the connection belongs to the thread, so keep the thread
        return p;
    }();
    return p;
}

QSqlDatabase connection()
{
    const QString name = QString::number(quintptr(QThread::currentThreadId()));
    if (QSqlDatabase::contains(name))
        return QSqlDatabase::database(name);
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", name);
    db.setDatabaseName(s_path);
    if (!db.open())
        qFatal("Could not open the database: %s", qPrintable(db.lastError().text()));
    QSqlQuery q(db);
    run(q, "PRAGMA journal_mode=WAL");
    run(q, "PRAGMA synchronous=NORMAL");
    run(q, "PRAGMA busy_timeout=10000");
    q.prepare("ATTACH ? AS me");
    q.addBindValue(userPath());
    run(q);
    run(q, "PRAGMA me.journal_mode=WAL");
    run(q, "PRAGMA me.synchronous=NORMAL");
    return db;
}

QString fold(const QString &text)
{
    QString out;
    out.reserve(text.size());
    for (QChar c : text.normalized(QString::NormalizationForm_D)) {
        if (c.category() == QChar::Mark_NonSpacing)
            continue;
        out += c == QChar(0x131) ? QChar('i') : c.toLower();
    }
    return out;
}

static std::atomic<int> s_revision = 0;
int revision() { return s_revision; }
void bumpRevision() { ++s_revision; }

static void recoverFile(const QString &path, bool library)
{
    const QString name = "recover";
    bool ok = !QFile::exists(path);
    if (!ok) {
        {
            QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", name);
            db.setDatabaseName(path);
            db.open();
            QSqlQuery q(db);
            // The schema and the first and last rows instead of a full scan keep the start fast.
            ok = q.exec("PRAGMA schema_version") && q.next();
            if (ok && !library)
                ok = q.exec("PRAGMA quick_check") && q.next() && q.value(0) == "ok";
            else if (ok && q.exec("SELECT count(*) FROM sqlite_master WHERE name='item'") && q.next() && q.value(0).toInt())
                ok = q.exec("SELECT * FROM item WHERE id IN ((SELECT min(id) FROM item),(SELECT max(id) FROM item))");
        }
        QSqlDatabase::removeDatabase(name);
    }
    if (ok)
        return;
    qWarning("Rebuilding a damaged database: %s", qPrintable(QFileInfo(path).fileName()));
    for (const char *suffix : { "", "-wal", "-shm" })
        QFile::remove(path + suffix);
}

void recover()
{
    recoverFile(s_path, true);
    recoverFile(userPath(), false);
}

void setMark(Mark list, qint64 itemId, bool on)
{
    QSqlQuery q(connection());
    // The id changes with every update, the number from the provider (ext_id) does not.
    q.prepare(on ? "INSERT OR REPLACE INTO me.mark(at,list,kind,ext_id) SELECT ?,?,kind,ext_id FROM item WHERE id=? AND ext_id<>''"
                 : "DELETE FROM me.mark WHERE list=? AND (kind,ext_id)=(SELECT kind,ext_id FROM item WHERE id=?)");
    if (on)
        q.addBindValue(QDateTime::currentMSecsSinceEpoch());
    q.addBindValue(int(list));
    q.addBindValue(itemId);
    run(q);
}

void clearMarks(Mark list, int kind)
{
    QSqlQuery q(connection());
    q.prepare("DELETE FROM me.mark WHERE list=? AND kind=?");
    q.addBindValue(int(list));
    q.addBindValue(kind);
    run(q);
}

void createSchema()
{
    QSqlQuery q(connection());
    run(q, "PRAGMA user_version");
    q.next();
    const int version = q.value(0).toInt();
    q.finish();
    // The list can be downloaded again, so an old schema is dropped instead of converted.
    if (version != 1)
        for (const char *sql : { "DROP TABLE IF EXISTS item_fts", "DROP TABLE IF EXISTS item", "DROP TABLE IF EXISTS category", "DROP TABLE IF EXISTS meta", "PRAGMA user_version=1" })
            run(q, sql);
    for (const char *sql : {
             "CREATE TABLE IF NOT EXISTS meta(key TEXT PRIMARY KEY, value TEXT)",
             "CREATE TABLE IF NOT EXISTS category(id INTEGER PRIMARY KEY, kind INTEGER, name TEXT, count INTEGER)",
             "CREATE TABLE IF NOT EXISTS item(id INTEGER PRIMARY KEY, kind INTEGER, category_id INTEGER, num INTEGER,"
             " name TEXT, name_norm TEXT, added INTEGER, rating REAL, year INTEGER, ext_id TEXT, url TEXT, logo TEXT, epg TEXT)",
             "CREATE TABLE IF NOT EXISTS guide(channel TEXT, start INTEGER, stop INTEGER, title TEXT, PRIMARY KEY(channel, start)) WITHOUT ROWID",
             "CREATE INDEX IF NOT EXISTS i_name ON item(kind, name_norm)",
             "CREATE INDEX IF NOT EXISTS i_num ON item(kind, num)",
             "CREATE INDEX IF NOT EXISTS i_added ON item(kind, added)",
             "CREATE INDEX IF NOT EXISTS i_rating ON item(kind, rating)",
             "CREATE INDEX IF NOT EXISTS i_ext ON item(kind, ext_id)",
             "CREATE TABLE IF NOT EXISTS me.mark(list INTEGER, kind INTEGER, ext_id TEXT, at INTEGER, PRIMARY KEY(list, kind, ext_id))",
             "CREATE TABLE IF NOT EXISTS me.download(id INTEGER PRIMARY KEY, title TEXT, url TEXT, file TEXT, size INTEGER, state INTEGER, error TEXT)",
             "CREATE INDEX IF NOT EXISTS i_cat ON item(category_id, name_norm)",
             "CREATE VIRTUAL TABLE IF NOT EXISTS item_fts USING fts5(name_norm, content='item', content_rowid='id', prefix='2 3')" })
        run(q, sql);
}
}
