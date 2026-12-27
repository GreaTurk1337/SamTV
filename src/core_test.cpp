#include "Db.h"
#include "Downloads.h"
#include "Import.h"
#include "ItemModel.h"
#include "Profiles.h"
#include "Secret.h"
#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QRandomGenerator>
#include <QSqlQuery>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimeZone>

#define CHECK(x) do { if (!(x)) qFatal("FAILED %s:%d  %s", __FILE__, __LINE__, #x); } while (0)

static void waitLoaded(ItemModel &m)
{
    QEventLoop loop;
    QObject::connect(&m, &ItemModel::loaded, &loop, &QEventLoop::quit);
    QTimer::singleShot(10000, &loop, [] { qFatal("FAILED: the list did not arrive in 10 s"); });
    loop.exec();
}

static void fillSample(int count)
{
    static const QStringList words = QString::fromUtf8("Yıldız Şehir Gece Işık Mañana Élan Größe River Stone Winter Garden Signal Harbor Copper Meadow Lantern").split(' ');
    QRandomGenerator rng(42);
    QList<Entry> entries(count);
    for (int i = 0; i < count; ++i) {
        Entry &e = entries[i];
        e.kind = Db::Movie;
        e.category = QString("Category%1").arg(rng.bounded(10));
        e.name = words[rng.bounded(words.size())] + ' ' + words[rng.bounded(words.size())] + ' ' + words[rng.bounded(words.size())];
        e.extId = QString::number(i);
        e.url = QString("http://tv.example.com/movie/user/secret/%1.mp4").arg(i);
    }
    replaceLibrary(entries, { Db::Movie });
}

static bool containsText(const QString &folder, const QByteArray &text)
{
    for (const QFileInfo &info : QDir(folder).entryInfoList(QDir::Files)) {
        QFile file(info.filePath());
        if (file.open(QIODevice::ReadOnly) && file.readAll().contains(text))
            return true;
    }
    return false;
}

static void testProfiles(const QTemporaryDir &dir)
{
    const QString folder = dir.filePath("profiles"), list = dir.filePath("list.m3u");
    QFile file(list);
    CHECK(file.open(QIODevice::WriteOnly) && file.write("#EXTM3U\n#EXTINF:-1,A\nhttp://s/1\n") > 0);
    file.close();
    Source s;
    CHECK(!Profiles::parseSource(false, " ", {}, {}, &s).isEmpty() && !Profiles::parseSource(false, "ftp://a/b", {}, {}, &s).isEmpty());
    CHECK(!Profiles::parseSource(false, "http://", {}, {}, &s).isEmpty() && !Profiles::parseSource(false, "list.m3u", {}, {}, &s).isEmpty());
    CHECK(!Profiles::parseSource(false, dir.filePath("none.m3u"), {}, {}, &s).isEmpty() && !Profiles::parseSource(false, QCoreApplication::applicationFilePath(), {}, {}, &s).isEmpty());
    CHECK(Profiles::parseSource(false, '"' + QDir::toNativeSeparators(list) + '"', {}, {}, &s).isEmpty() && s.m3u == list);
    CHECK(Profiles::parseSource(false, " https://tv.example.com/get.php?username=u&password=p%2F1 ", {}, {}, &s).isEmpty() && s.m3u.endsWith("p%2F1"));
    CHECK(!Profiles::parseSource(true, "tv.example.com", "u", "", &s).isEmpty());
    CHECK(Profiles::parseSource(true, "tv.example.com:8080/get.php?a=b", " u ", " p", &s).isEmpty() && s.server == "http://tv.example.com:8080" && s.user == "u" && s.password == " p");

    Profiles profiles(folder);
    CHECK(profiles.list().isEmpty() && !profiles.save({}, "  ", false, list, {}, {}).isEmpty() && !profiles.save({}, QString(25, 'x'), false, list, {}, {}).isEmpty());
    CHECK(profiles.save({}, "Living room", true, "tv.example.com", "viewer", "topsecret").isEmpty());
    CHECK(!profiles.save({}, "LIVING  room", false, list, {}, {}).isEmpty() && profiles.save({}, "Kids", false, list, {}, {}).isEmpty() && profiles.last() == 1);
    CHECK(!containsText(folder, "topsecret") && !containsText(folder, "tv.example.com") && !containsText(folder, "list.m3u"));

    Profiles again(folder);  // the program was started again
    CHECK(again.list().size() == 2 && again.last() == 1);
    const QString first = again.list()[0].toMap()["id"].toString(), second = again.list()[1].toMap()["id"].toString();
    CHECK(again.save(first, "Den", true, "tv2.example.com", "viewer", "").isEmpty());  // an empty password keeps the saved one
    CHECK(!again.save(first, "Den", false, "", {}, {}).isEmpty() && again.save(second, "Children", false, "", {}, {}).isEmpty());
    CHECK(again.open(first).isEmpty() && again.current() == first && again.source().password == "topsecret" && again.source().server == "http://tv2.example.com" && again.key().size() == 32);
    CHECK(QDir(folder + "/profiles/" + first).exists() && again.remove(first).isEmpty() && again.list().size() == 2);  // an open profile stays

    Profiles other(folder);
    CHECK(other.remove(first).isEmpty() && !QDir(folder + "/profiles/" + first).exists() && other.list().size() == 1);
    for (int i = 1; i < Profiles::Limit; ++i)
        CHECK(other.save({}, QString::number(i), false, list, {}, {}).isEmpty());
    CHECK(!other.save({}, "one too many", false, list, {}, {}).isEmpty());

    // An address from another Windows account is not readable, but the profile can be repaired. A strange id is never used as a folder.
    QFile json(folder + "/profiles.json");
    CHECK(json.open(QIODevice::WriteOnly) && json.write(R"({"profiles":[{"id":")" + second.toLatin1() + R"(","name":"A","secret":"AAAA"},{"id":"../../x","name":"B","secret":""},{"id":"","name":"C"}]})") > 0);
    json.close();
    Profiles moved(folder);
    CHECK(moved.list().size() == 1 && !moved.open(second).isEmpty() && moved.current().isEmpty());
    CHECK(moved.save(second, "A", false, list, {}, {}).isEmpty() && moved.open(second).isEmpty());
    CHECK(json.open(QIODevice::WriteOnly) && json.write("{broken") > 0);
    json.close();
    CHECK(Profiles(folder).list().isEmpty() && QFile::exists(folder + "/profiles.json.broken"));
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    CHECK(Db::fold(QString::fromUtf8("Işık ŞEHİR Çöğü é")) == "isik sehir cogu e");

    QTemporaryDir dir;
    testProfiles(dir);

    const QByteArray key = Secret::newKey();
    Secret::setKey(key);
    QString sealed = Secret::seal("http://u:p@tv/ş");
    CHECK(Secret::open(sealed) == QString("http://u:p@tv/ş") && sealed != Secret::seal("http://u:p@tv/ş") && !sealed.contains("http"));
    CHECK(Secret::seal({}).isEmpty() && Secret::open({}).isEmpty() && Secret::open("AAAA").isEmpty());
    const QString mark = Secret::digest("http://s/1");
    sealed[20] = sealed[20] == 'A' ? 'B' : 'A';
    CHECK(Secret::open(sealed).isEmpty());
    sealed = Secret::seal("x");
    Secret::setKey(Secret::newKey());
    CHECK(Secret::open(sealed).isEmpty() && Secret::digest("http://s/1") != mark);
    Secret::setKey(key);

    Db::setPath(dir.filePath("t.db"));
    {
        QFile broken(dir.filePath("t.db"));
        CHECK(broken.open(QIODevice::WriteOnly));
        broken.write(QByteArray(8192, 'x'));
    }
    Db::recover();  // a damaged file must not stop the program
    Db::createSchema();
    {
        QElapsedTimer t;
        t.start();
        for (int i = 0; i < 80000; ++i)
            Secret::seal("http://tv.example.com/movie/user/secret/1.mp4");
        qInfo("encrypt 80000 addresses: %lld ms", t.elapsed());
        t.restart();
        fillSample(80000);
        qInfo("save 80000 items: %lld ms", t.elapsed());
    }

    ItemModel m;
    m.setProperty("kind", int(Db::Movie));
    m.setProperty("sort", int(ItemModel::ByName));
    QElapsedTimer t;
    t.start();
    waitLoaded(m);
    qInfo("sort 80000 items: %lld ms", t.elapsed());
    CHECK(m.rowCount() == 80000);
    auto name = [&](int row) { return Db::fold(m.data(m.index(row), ItemModel::Name).toString()); };
    for (int row = 1; row < 5000; ++row)
        CHECK(name(row - 1) <= name(row));
    CHECK(!name(79999).isEmpty());

    t.restart();
    m.setProperty("search", QString::fromUtf8("ŞEH ış"));
    waitLoaded(m);
    qInfo("search: %lld ms, %d results", t.elapsed(), m.rowCount());
    CHECK(m.rowCount() > 0 && m.rowCount() < 80000);
    for (int row = 0; row < m.rowCount(); ++row)
        CHECK(name(row).contains("seh") && name(row).contains("is"));

    m.setProperty("search", "\"*(");  // strange input must not stop the program
    waitLoaded(m);
    m.setProperty("search", "");
    m.setProperty("category", m.categories().at(3).toMap()["id"]);
    waitLoaded(m);
    CHECK(m.rowCount() == m.categories().at(3).toMap()["count"].toInt());

    const Source source { "http://tv.example.com:80", "u", "p/=1", {} };
    CHECK(source.isXtream() && source.streamUrl("live", "7", "ts") == "http://tv.example.com:80/live/u/p%2F%3D1/7.ts");
    CHECK((source.fingerprint() != Source { "http://other.example.com", "u", "p/=1", {} }.fingerprint()));

    QByteArray m3u = QString::fromUtf8(
        "#EXTM3U\r\n#EXTINF:-1 tvg-id=\"\" tvg-logo=\"http://l/a,b.png\" group-title=\"Spor, HD\",Maç, Canlı\r\nhttp://s/1\r\n"
        "#EXTINF:-1,Film (1999)\nhttp://s/movie/u/p/2.mkv\n#EXTINF:-1,No address\n#EXTINF:-1,Local file\nC:/Windows/win.ini\n#EXTINF:-1,Player command\nedl://x\n#EXTINF:-1,Dizi S01 E02\nhttp://s/series/u/p/3.mp4\n").toUtf8();
    QBuffer buffer(&m3u);
    buffer.open(QIODevice::ReadOnly);
    QList<Entry> entries = parseM3u(buffer);
    CHECK(entries.size() == 3);
    CHECK(entries[0].name == QString::fromUtf8("Maç, Canlı") && entries[0].category == "Spor, HD" && entries[0].logo == "http://l/a,b.png" && entries[0].url == "http://s/1" && !entries[0].extId.contains("http"));
    CHECK(entries[1].kind == Db::Movie && entries[1].year == 1999 && entries[2].kind == Db::Series);

    const QList<Entry> movies = parseXtream(Db::Movie, R"([{"category_id":"5","category_name":"Dram"}])",
        R"([{"stream_id":9,"name":"A","category_id":5,"rating":"7.5","added":"1700000000","container_extension":"mkv"},{"name":"no id"},{"stream_id":8,"name":"#### HEADING ####"}])", source);
    CHECK(movies.size() == 1 && movies[0].category == "Dram" && movies[0].rating == 7.5 && movies[0].url.endsWith("/9.mkv"));
    CHECK(parseXtream(Db::Movie, "broken", "{}", source).isEmpty());
    const QVariantList episodes = parseEpisodes(R"({"episodes":{"10":[{"id":"3","episode_num":1}],"2":[{"id":"1","episode_num":"4"}]}})", source);
    CHECK(episodes.size() == 2 && episodes[0].toMap()["season"] == 2 && episodes[0].toMap()["episode"] == 4);

    // Programme guide: time zone, finished programme, unknown channel, broken end.
    CHECK(parseXtream(Db::Live, "[]", R"([{"stream_id":1,"name":"K","epg_channel_id":"ATV.tr"}])", source)[0].epg == "atv.tr");
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    auto stamp = [&](int minutes) { return QDateTime::fromSecsSinceEpoch(now + minutes * 60 - 5 * 3600, QTimeZone::UTC).toString("yyyyMMddHHmmss").toLatin1() + " -0500"; };
    auto programme = [&](int from, int to, QByteArray channel, QByteArray title) { return "<programme start=\"" + stamp(from) + "\" stop=\"" + stamp(to) + "\" channel=\"" + channel + "\"><desc>d</desc><title>" + title + "</title></programme>"; };
    const QList<Program> programs = parseGuide("<tv><channel id=\"ATV.tr\"><display-name>x</display-name></channel>" + programme(-90, -30, "ATV.tr", "Over") + programme(-30, 30, "ATV.tr", "A &amp; B")
        + programme(30, 60, "ATV.tr", "Later") + programme(-30, 30, "none", "Y") + "<programme start=\"broken\" stop=\"\" channel=\"ATV.tr\"><title>Z</title></programme><progr", { "atv.tr" }, now);
    CHECK(programs.size() == 2 && programs[0].title == "A & B" && qAbs(programs[0].start - (now - 1800)) < 2 && programs[1].channel == "atv.tr");
    CHECK(guideStale("abc"));
    replaceGuide(programs);
    entries[0].epg = "atv.tr";

    replaceLibrary(entries + movies, { 0, 1, 2 });
    replaceLibrary({ entries[0], entries[0] }, { Db::Live });  // the others stay
    m.setProperty("category", 0);
    waitLoaded(m);
    CHECK(m.rowCount() == 2);
    m.setProperty("kind", int(Db::Live));
    waitLoaded(m);
    CHECK(m.data(m.index(0), ItemModel::Program) == "A & B" && m.data(m.index(0), ItemModel::ProgramStop).toLongLong() > now);
    CHECK(m.guide(m.data(m.index(0), ItemModel::ItemId).toLongLong()).size() == 2);
    m.setProperty("kind", int(Db::Movie));
    waitLoaded(m);
    QSqlQuery q("SELECT count(*) FROM item", Db::connection());
    CHECK(q.next() && q.value(0).toInt() == 5);
    q.finish();
    CHECK(staleKinds("abc").size() == 3 && !lastImport().isValid());
    markImported(Db::Movie, "abc");
    CHECK(qAbs(lastImport().secsTo(QDateTime::currentDateTime())) < 5);
    CHECK((staleKinds("abc") == QList<int> { Db::Live, Db::Series }) && staleKinds("other").size() == 3);
    m.refresh();
    waitLoaded(m);
    CHECK(m.rowCount() == 2);  // fresh, not from the cache

    CHECK(m.toggleFavorite(0) && m.data(m.index(0), ItemModel::Favorite).toBool());
    m.setProperty("category", -1);
    waitLoaded(m);
    CHECK(m.rowCount() == 1);
    replaceLibrary({ entries[1], movies[0] }, { Db::Movie });  // the ids change, the favourite stays
    m.refresh();
    waitLoaded(m);
    CHECK(m.rowCount() == 1 && m.data(m.index(0), ItemModel::Favorite).toBool());
    m.setProperty("category", -2);
    waitLoaded(m);
    CHECK(m.rowCount() == 0);
    m.setProperty("category", 0);
    waitLoaded(m);
    m.markWatched(m.data(m.index(0), ItemModel::ItemId).toLongLong());
    m.setProperty("category", -2);
    waitLoaded(m);
    CHECK(m.rowCount() == 1);
    m.clearWatched();
    waitLoaded(m);
    CHECK(m.rowCount() == 0);
    m.setProperty("category", -1);
    waitLoaded(m);
    CHECK(m.rowCount() == 1 && !m.toggleFavorite(0));  // clearing the history leaves the favourites alone
    m.refresh();
    waitLoaded(m);
    CHECK(m.rowCount() == 0);

    // Folder: categories with the same first word are grouped, a single one stays as it is.
    Entry a = entries[0], b = a, c = a;
    a.category = "UK| NEWS"; b.category = "UK| SPORT"; c.category = "Film1";
    Entry e = c;
    e.category = "Film2";  // one word, so not a folder
    replaceLibrary({ a, c, b, b, e }, { Db::Live });
    m.setProperty("kind", int(Db::Live));
    const QVariantMap folder = m.categories().at(3).toMap();
    const QVariantList children = folder["children"].toList();
    CHECK(m.categories().size() == 6 && folder["name"] == "UK" && folder["count"] == 3 && m.categories().at(4).toMap()["name"] == "Film1");
    CHECK(children.size() == 3 && children[0].toMap()["name"] == "All UK" && children[2].toMap()["name"] == "SPORT");
    m.setProperty("category", folder["id"]);
    m.setProperty("group", folder["group"]);
    waitLoaded(m);
    CHECK(m.rowCount() == 3);
    m.setProperty("category", children[2].toMap()["id"]);
    m.setProperty("group", "");
    waitLoaded(m);
    CHECK(m.rowCount() == 2);

    // Download: a pause keeps the unfinished file, it continues from there and the result is identical.
    QByteArray film(3000000, 0), range;
    for (int i = 0; i < film.size(); ++i)
        film[i] = char(i * 31 + i / 997);
    QTcpServer files;
    CHECK(files.listen(QHostAddress::LocalHost));
    QObject::connect(&files, &QTcpServer::newConnection, [&] {
        QTcpSocket *s = files.nextPendingConnection();
        QObject::connect(s, &QTcpSocket::readyRead, s, [&, s] {
            const QByteArray request = s->readAll().toLower();
            const qsizetype at = request.indexOf("range: bytes=");
            range = at < 0 ? QByteArray() : request.mid(at + 13, request.indexOf('-', at) - at - 13);
            const QByteArray body = film.mid(range.toInt());
            s->write((range.isEmpty() ? QByteArray("HTTP/1.1 200 OK") : "HTTP/1.1 206 Partial Content\r\nContent-Range: bytes " + range + "-2999999/3000000")
                     + "\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
            s->disconnectFromHost();
        });
    });
    auto until = [](auto done) {
        QElapsedTimer t;
        for (t.start(); !done(); QCoreApplication::processEvents(QEventLoop::AllEvents, 20))
            CHECK(t.elapsed() < 20000);
    };
    const QString target = dir.filePath("saved"), address = QString("http://127.0.0.1:%1/movie/u/p/5.mkv").arg(files.serverPort());
    {
        Downloads d(target);
        CHECK(d.add(address, "Film: \"A/B\"?") && !d.add(address, "same") && d.busy());
        until([&] { return d.data(d.index(0), Downloads::Progress).toDouble() > 0.1; });
        d.setPaused(true);
        CHECK(d.file(0).isEmpty() && d.data(d.index(0), Downloads::Progress).toDouble() < 1);
    }
    Downloads d(target);  // the program was started again
    until([&] { return !d.busy(); });
    CHECK(range.toInt() > 0 && d.rowCount() == 1);
    QFile saved(d.file(0));
    CHECK(saved.open(QIODevice::ReadOnly) && saved.readAll() == film);
    saved.close();
    d.remove(0);
    CHECK(d.rowCount() == 0 && !saved.exists());

    Db::pool()->waitForDone();
    CHECK(!containsText(dir.path(), "/movie/u/p") && !containsText(dir.path(), "user/secret"));  // no address in plain text, neither in the list nor in the downloads
    qInfo("PASSED");
    return 0;
}
