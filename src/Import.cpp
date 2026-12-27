#include "Import.h"
#include "Db.h"
#include "Secret.h"
#include <QBuffer>
#include <QDateTime>
#include <QEventLoop>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QThread>
#include <QTimeZone>
#include <QUrlQuery>
#include <QXmlStreamReader>
#include <memory>

using namespace Qt::StringLiterals;

QString Source::fingerprint() const
{
    return Secret::digest(server + '\n' + user + '\n' + password + '\n' + m3u);
}

QString Source::streamUrl(const QString &folder, const QString &id, const QString &extension) const
{
    auto encode = [](const QString &s) { return QString::fromLatin1(QUrl::toPercentEncoding(s)); };
    return server + '/' + folder + '/' + encode(user) + '/' + encode(password) + '/' + encode(id) + '.' + encode(extension);
}

static int yearIn(const QString &name)
{
    static const QRegularExpression re(u"[(\\[ ]((?:19|20)\\d\\d)[)\\]]?\\s*$"_s);
    return re.match(name).captured(1).toInt();
}

static bool isDivider(const QString &name) { return name.startsWith("##"_L1); }  // "##### SPORTS #####" is a heading, not a channel

QList<Entry> parseM3u(QIODevice &input)
{
    static const QRegularExpression attribute(u"([a-zA-Z-]+)=\"([^\"]*)\""_s);
    static const QRegularExpression film(u"\\.(mp4|mkv|avi|mov|m4v)(\\?|$)"_s, QRegularExpression::CaseInsensitiveOption);
    // A playlist comes from outside, so it may only point to network streams, not to local files or player commands.
    static const QRegularExpression stream(u"^(https?|rtmps?|rtsps?|rtp|udp|srt|mmsh?)://"_s, QRegularExpression::CaseInsensitiveOption);
    QList<Entry> result;
    Entry e;
    while (!input.atEnd()) {
        const QString line = QString::fromUtf8(input.readLine()).trimmed();
        if (line.startsWith("#EXTINF"_L1)) {
            e = {};
            qsizetype end = 0;
            for (auto it = attribute.globalMatch(line); it.hasNext();) {
                const auto m = it.next();
                end = m.capturedEnd();
                if (m.captured(1) == "group-title"_L1) e.category = m.captured(2);
                else if (m.captured(1) == "tvg-logo"_L1) e.logo = m.captured(2);
            }
            // The name starts after the first comma behind the last attribute; it can contain commas itself.
            e.name = line.mid(line.indexOf(',', end) + 1).trimmed();
        } else if (!line.isEmpty() && !line.startsWith('#') && !e.name.isEmpty()) {
            e.url = line;
            e.extId = Secret::digest(line);
            e.kind = line.contains("/series/"_L1) ? Db::Series
                   : line.contains("/movie/"_L1) || film.match(line).hasMatch() ? Db::Movie : Db::Live;
            e.year = yearIn(e.name);
            if (!isDivider(e.name) && stream.match(line).hasMatch())
                result += e;
            e = {};
        }
    }
    return result;
}

static QString text(const QJsonValue &v) { return v.toVariant().toString(); }  // some providers send numbers as text

QList<Entry> parseXtream(int kind, const QByteArray &categories, const QByteArray &streams, const Source &source)
{
    QHash<QString, QString> names;
    for (const auto &v : QJsonDocument::fromJson(categories).array())
        names.insert(text(v["category_id"_L1]), text(v["category_name"_L1]));
    QList<Entry> result;
    for (const auto &v : QJsonDocument::fromJson(streams).array()) {
        Entry e;
        e.kind = kind;
        e.name = text(v["name"_L1]).trimmed();
        e.extId = text(v[kind == Db::Series ? "series_id"_L1 : "stream_id"_L1]);
        if (e.name.isEmpty() || e.extId.isEmpty() || isDivider(e.name))
            continue;
        e.category = names.value(text(v["category_id"_L1]));
        e.logo = text(v[kind == Db::Series ? "cover"_L1 : "stream_icon"_L1]);
        e.added = text(v[kind == Db::Series ? "last_modified"_L1 : "added"_L1]).toLongLong();
        e.rating = text(v["rating"_L1]).toDouble();
        e.year = text(v["year"_L1]).left(4).toInt();
        if (!e.year) e.year = text(v["releaseDate"_L1]).left(4).toInt();
        if (!e.year) e.year = yearIn(e.name);
        if (kind == Db::Live) {
            e.url = source.streamUrl(u"live"_s, e.extId, u"ts"_s);
            e.epg = text(v["epg_channel_id"_L1]).toLower();
        } else if (kind == Db::Movie) {
            const QString ext = text(v["container_extension"_L1]);
            e.url = source.streamUrl(u"movie"_s, e.extId, ext.isEmpty() ? u"mp4"_s : ext);
        }
        result += e;
    }
    return result;
}

QVariantList parseEpisodes(const QByteArray &json, const Source &source)
{
    QVariantList result;
    // "episodes" can be an object keyed by season number or an array.
    const QJsonValue episodes = QJsonDocument::fromJson(json)["episodes"_L1];
    QList<std::pair<int, QJsonArray>> seasons;
    if (episodes.isObject()) {
        const QJsonObject o = episodes.toObject();
        for (auto it = o.begin(); it != o.end(); ++it)
            seasons.append({ it.key().toInt(), it.value().toArray() });
    } else {
        int n = 0;
        for (const auto &v : episodes.toArray())
            seasons.append({ ++n, v.toArray() });
    }
    std::sort(seasons.begin(), seasons.end(), [](auto &a, auto &b) { return a.first < b.first; });
    for (const auto &[season, list] : std::as_const(seasons)) {
        for (const auto &v : list) {
            const QString ext = text(v["container_extension"_L1]);
            result += QVariantMap {
                { u"season"_s, season }, { u"episode"_s, text(v["episode_num"_L1]).toInt() }, { u"title"_s, text(v["title"_L1]) },
                { u"url"_s, source.streamUrl(u"series"_s, text(v["id"_L1]), ext.isEmpty() ? u"mp4"_s : ext) } };
        }
    }
    return result;
}

// "20261226001800 +0100" -> seconds; 0 when unreadable
static qint64 guideTime(QStringView s)
{
    const QDateTime t(QDate(s.mid(0, 4).toInt(), s.mid(4, 2).toInt(), s.mid(6, 2).toInt()), QTime(s.mid(8, 2).toInt(), s.mid(10, 2).toInt(), s.mid(12, 2).toInt()), QTimeZone::UTC);
    const int offset = (s.mid(16, 2).toInt() * 60 + s.mid(18, 2).toInt()) * 60;
    return t.isValid() ? t.toSecsSinceEpoch() - (s.mid(15, 1) == u"-" ? -offset : offset) : 0;
}

QList<Program> parseGuide(const QByteArray &xml, const QSet<QString> &channels, qint64 now)
{
    QList<Program> result;
    QXmlStreamReader reader(xml);
    reader.readNextStartElement();
    while (reader.readNextStartElement()) {
        const QXmlStreamAttributes a = reader.attributes();
        Program p { a.value("channel"_L1).toString().toLower(), {}, guideTime(a.value("start"_L1)), guideTime(a.value("stop"_L1)) };
        if (reader.name() != "programme"_L1 || p.start <= 0 || p.stop <= qMax(now, p.start) || !channels.contains(p.channel)) {
            reader.skipCurrentElement();
            continue;
        }
        while (reader.readNextStartElement()) {
            if (reader.name() == "title"_L1 && p.title.isEmpty())
                p.title = reader.readElementText(QXmlStreamReader::IncludeChildElements).simplified();
            else
                reader.skipCurrentElement();
        }
        if (!p.title.isEmpty())
            result += p;
    }
    if (reader.hasError())
        qWarning("The programme guide was only partly readable: %s", qPrintable(reader.errorString()));
    return result;
}

static void run(QSqlQuery &q, const char *sql = nullptr)
{
    if (!(sql ? q.exec(QString::fromLatin1(sql)) : q.exec()))
        qFatal("SQL: %s", qPrintable(q.lastError().text()));
}

void markImported(int kind, const QString &fingerprint)
{
    QSqlQuery q(Db::connection());
    q.prepare(u"INSERT OR REPLACE INTO meta VALUES(?,?)"_s);
    q.addBindValue(u"imported%1"_s.arg(kind));
    q.addBindValue(fingerprint + ' ' + QString::number(QDateTime::currentSecsSinceEpoch()));
    run(q);
}

QDateTime lastImport()
{
    QSqlQuery q(Db::connection());
    run(q, "SELECT min(CAST(substr(value, instr(value,' ')+1) AS INTEGER)) FROM meta WHERE key LIKE 'imported%'");
    return q.next() && !q.isNull(0) ? QDateTime::fromSecsSinceEpoch(q.value(0).toLongLong()) : QDateTime();
}

QList<int> staleKinds(const QString &fingerprint)
{
    QList<int> result;
    QSqlQuery q(Db::connection());
    for (int kind : { Db::Live, Db::Movie, Db::Series }) {
        run(q, qPrintable("SELECT value FROM meta WHERE key='imported%1'"_L1.arg(QString::number(kind))));
        const QStringList mark = q.next() ? q.value(0).toString().split(' ') : QStringList();
        if (mark.value(0) != fingerprint || QDateTime::currentSecsSinceEpoch() - mark.value(1).toLongLong() > 24 * 3600)
            result += kind;
    }
    return result;
}

void replaceLibrary(const QList<Entry> &entries, const QList<int> &kinds)
{
    QSqlDatabase db = Db::connection();
    db.transaction();
    QSqlQuery q(db), cat(db), item(db);
    for (int kind : kinds) {
        run(q, qPrintable("DELETE FROM item WHERE kind="_L1 + QString::number(kind)));
        run(q, qPrintable("DELETE FROM category WHERE kind="_L1 + QString::number(kind)));
    }
    run(q, "SELECT ifnull(max(id),0) FROM category");
    q.next();
    int lastCategory = q.value(0).toInt();
    q.finish();
    cat.prepare(u"INSERT INTO category VALUES(?,?,?,0)"_s);
    item.prepare(u"INSERT INTO item(kind,category_id,num,name,name_norm,added,rating,year,ext_id,url,logo,epg) VALUES(?,?,?,?,?,?,?,?,?,?,?,?)"_s);
    QHash<std::pair<int, QString>, int> categories;
    int numbers[3] = {};
    for (const Entry &e : entries) {
        const QString name = e.category.isEmpty() ? u"Other"_s : e.category;
        int &category = categories[{ e.kind, name }];
        if (!category) {
            category = ++lastCategory;
            cat.addBindValue(category);
            cat.addBindValue(e.kind);
            cat.addBindValue(name);
            run(cat);
        }
        for (const QVariant &v : { QVariant(e.kind), QVariant(category), QVariant(++numbers[e.kind]), QVariant(e.name), QVariant(Db::fold(e.name)),
                                   QVariant(e.added), QVariant(e.rating), QVariant(e.year), QVariant(e.extId), QVariant(Secret::seal(e.url)), QVariant(e.logo), QVariant(e.epg) })
            item.addBindValue(v);
        run(item);
    }
    run(q, "UPDATE category SET count=(SELECT count(*) FROM item WHERE category_id=category.id)");
    run(q, "INSERT INTO item_fts(item_fts) VALUES('rebuild')");
    if (!db.commit())
        qFatal("Could not save the list: %s", qPrintable(db.lastError().text()));
    Db::bumpRevision();
}

void replaceGuide(const QList<Program> &programs)
{
    QSqlDatabase db = Db::connection();
    db.transaction();
    QSqlQuery q(db);
    run(q, "DELETE FROM guide");
    q.prepare(u"INSERT OR REPLACE INTO guide(channel,start,stop,title) VALUES(?,?,?,?)"_s);
    for (const Program &p : programs) {
        for (const QVariant &v : { QVariant(p.channel), QVariant(p.start), QVariant(p.stop), QVariant(p.title) })
            q.addBindValue(v);
        run(q);
    }
    if (!db.commit())
        qFatal("Could not save the programme guide: %s", qPrintable(db.lastError().text()));
}

bool guideStale(const QString &fingerprint)
{
    QSqlQuery q(Db::connection());
    run(q, "SELECT value FROM meta WHERE key='guide'");
    const QStringList mark = q.next() ? q.value(0).toString().split(' ') : QStringList();
    return mark.value(0) != fingerprint || QDateTime::currentSecsSinceEpoch() - mark.value(1).toLongLong() > 12 * 3600;
}

// The errors never contain the address, because it holds the password.
static QByteArray download(QNetworkAccessManager &net, const QUrl &url, QString *error)
{
    for (int attempt = 0;; ++attempt) {
        error->clear();
        QNetworkRequest request(url);
        request.setHeader(QNetworkRequest::UserAgentHeader, APP_NAME "/" APP_VERSION);
        request.setTransferTimeout(60000);
        std::unique_ptr<QNetworkReply> reply(net.get(request));
        QEventLoop loop;
        QObject::connect(reply.get(), &QNetworkReply::finished, &loop, &QEventLoop::quit);
        loop.exec();
        if (reply->error() == QNetworkReply::NoError)
            return reply->readAll();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (reply->error() == QNetworkReply::OperationCanceledError)
            *error = u"The server did not respond for 60 seconds."_s;
        else
            *error = status ? u"The server returned an error (HTTP %1)."_s.arg(status) : u"Could not reach the server (code %1)."_s.arg(reply->error());
        if (attempt == 2 || (status >= 400 && status < 500))
            return {};  // trying again does not fix a 4xx
        QThread::sleep(2 << attempt);
    }
}

static QUrl api(const Source &s, const QString &action = {}, const QString &key = {}, const QString &value = {})
{
    auto encode = [](const QString &v) { return QString::fromLatin1(QUrl::toPercentEncoding(v)); };
    QString query = "username="_L1 + encode(s.user) + "&password="_L1 + encode(s.password);
    if (!action.isEmpty()) query += "&action="_L1 + action;
    if (!key.isEmpty()) query += '&' + key + '=' + encode(value);
    QUrl url(s.server + "/player_api.php"_L1);
    url.setQuery(query);
    return url;
}

static QByteArray readPlaylist(QNetworkAccessManager &net, const QString &address, QString *error)
{
    if (address.contains("://"_L1))
        return download(net, QUrl(address), error);
    QFile file(address);
    if (!file.open(QIODevice::ReadOnly))
        *error = u"The playlist file could not be opened."_s;
    return error->isEmpty() ? file.readAll() : QByteArray();
}

QString importLibrary(const Source &source, const QList<int> &kinds, const std::function<void(int, bool)> &progress)
{
    QNetworkAccessManager net;
    QString error, firstError;
    const QString fingerprint = source.fingerprint();
    if (!source.isXtream()) {
        QByteArray body = readPlaylist(net, source.m3u, &error);
        if (!error.isEmpty()) return error;
        QBuffer buffer(&body);
        buffer.open(QIODevice::ReadOnly);
        const QList<Entry> entries = parseM3u(buffer);
        if (entries.isEmpty())
            return u"No channels were found in the playlist."_s;
        const QList<int> all { Db::Live, Db::Movie, Db::Series };
        replaceLibrary(entries, all);
        for (int kind : all) {
            markImported(kind, fingerprint);
            progress(kind, true);
        }
        return {};
    }

    const QByteArray login = download(net, api(source), &error);
    if (!error.isEmpty()) return error;
    if (text(QJsonDocument::fromJson(login)["user_info"_L1]["auth"_L1]) != "1"_L1)
        return u"The user name or password was rejected."_s;
    static const char *names[] = { "live", "vod", "series" };
    for (int kind : kinds) {
        progress(kind, false);
        const QString name = QString::fromLatin1(names[kind]);
        const QByteArray categories = download(net, api(source, "get_"_L1 + name + "_categories"_L1), &error);
        const QByteArray streams = error.isEmpty() ? download(net, api(source, kind == Db::Series ? u"get_series"_s : "get_"_L1 + name + "_streams"_L1), &error) : QByteArray();
        const QList<Entry> entries = error.isEmpty() ? parseXtream(kind, categories, streams, source) : QList<Entry>();
        if (error.isEmpty() && entries.isEmpty() && !QJsonDocument::fromJson(streams).isArray())
            error = u"The server sent an incomplete list."_s;
        if (error.isEmpty()) {
            replaceLibrary(entries, { kind });
            markImported(kind, fingerprint);
            progress(kind, true);
        } else if (firstError.isEmpty()) {
            firstError = error;
        }
    }
    return firstError;
}

QByteArray fetchEpisodes(const Source &source, const QString &seriesId, QString *error)
{
    QNetworkAccessManager net;
    return download(net, api(source, u"get_series_info"_s, u"series_id"_s, seriesId), error);
}

QString importGuide(const Source &source)
{
    if (!source.isXtream())
        return {};  // shortcut: no programme guide for M3U playlists, read their url-tvg address when it is wanted
    QSet<QString> channels;
    QSqlQuery q(Db::connection());
    run(q, "SELECT DISTINCT epg FROM item WHERE epg<>''");
    while (q.next())
        channels += q.value(0).toString();
    q.finish();
    QNetworkAccessManager net;
    QString error;
    QUrl url = api(source);
    url.setPath(u"/xmltv.php"_s);
    // shortcut: a large guide (~75 MB) is in memory for a few seconds, read it as a stream if that grows
    const QList<Program> programs = parseGuide(download(net, url, &error), channels, QDateTime::currentSecsSinceEpoch());
    if (programs.isEmpty())
        return error.isEmpty() ? u"The server sent an empty programme guide."_s : error;
    replaceGuide(programs);
    q.prepare(u"INSERT OR REPLACE INTO meta VALUES('guide',?)"_s);
    q.addBindValue(source.fingerprint() + ' ' + QString::number(QDateTime::currentSecsSinceEpoch()));
    run(q);
    return {};
}
