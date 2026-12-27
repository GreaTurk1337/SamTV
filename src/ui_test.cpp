// Drives the real interface with the keyboard against a small made-up provider.
// ui_test [folder] also saves a picture of every screen there.
#include "App.h"
#include "Library.h"
#include <QDir>
#include <QFont>
#include <QBuffer>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QProcess>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QTimeZone>
#include <QUrlQuery>
#include <QtMath>

#define CHECK(x) do { if (!(x)) qFatal("FAILED %s:%d  %s", __FILE__, __LINE__, #x); } while (0)

static const char *Channels[] = { "Northlight News", "Harbor One", "Kite Kids", "Copper Cinema", "Meadow Nature", "Signal Sport", "Lantern Music", "Tide Documentary", "Orchard Food", "Summit Travel", "Violet Drama", "Paper Moon Classics" };
static const char *Films[] = { "The Paper Lighthouse", "Seven Quiet Rivers", "Orbit of Small Things", "Copper Season", "A Map for Winter", "Glass Harbor", "The Last Tram Home", "Marigold Street", "Night Shift at the Zoo", "Two Suitcases", "Salt and Static", "The Cloud Mechanic" };
static const char *Shows[] = { "Lanterns", "Upper Deck", "The Beekeepers", "Room Forty", "Small Hours", "Tin Forest" };

static QByteArray poster(int n)
{
    static const char *colors[] = { "#F2C230", "#4CC9D6", "#6CCB6A", "#9B8CF2", "#FF5A4F", "#E67DBE", "#F29A4A" };
    QImage image(400, 600, QImage::Format_RGB32);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(image.rect(), QColor(colors[n % 7]));
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(colors[(n + 3) % 7]));
    p.drawEllipse(QPointF(90 + n * 53 % 240, 200), 120, 120);
    p.setBrush(QColor("#0E2A33"));
    QPolygonF hills { QPointF(0, 600) };
    for (int x = 0; x <= 400; x += 10)
        hills << QPointF(x, 430 + 60 * qSin(x / (40.0 + n * 7 % 50) + n));
    p.drawPolygon(hills << QPointF(400, 600));
    p.end();
    QByteArray png;
    QBuffer buffer(&png);
    image.save(&buffer, "PNG");
    return png;
}

static QByteArray answer(const QUrl &url)
{
    const QUrlQuery query(url);
    const QString path = url.path(), action = query.queryItemValue("action"), host = "http://" + url.authority();
    if (path.startsWith("/poster/"))
        return poster(path.mid(8).toInt());
    if (query.queryItemValue("password") != "topsecret")
        return R"({"user_info":{"auth":0}})";
    QJsonArray list;
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (path == "/xmltv.php") {
        QByteArray xml = "<tv>";
        static const char *titles[] = { "Morning Report", "The Long Walk", "Studio Kitchen", "Harbor Stories", "Evening Edition", "Open Field" };
        for (int c = 0; c < 12; ++c)
            for (int i = 0; i < 5; ++i) {
                auto stamp = [&](int slot) { return QDateTime::fromSecsSinceEpoch(now - 1500 - c * 90 + slot * 3000, QTimeZone::UTC).toString("yyyyMMddHHmmss").toLatin1() + " +0000"; };
                xml += "<programme channel=\"ch" + QByteArray::number(c) + "\" start=\"" + stamp(i) + "\" stop=\"" + stamp(i + 1) + "\"><title>" + titles[(c + i) % 6] + "</title></programme>";
            }
        return xml + "</tv>";
    }
    if (action.isEmpty())
        return R"({"user_info":{"auth":1,"status":"Active"}})";
    if (action.endsWith("_categories"))
        return R"([{"category_id":"1","category_name":"General"},{"category_id":"2","category_name":"Family"}])";
    if (action == "get_series_info")
        return R"({"episodes":{"1":[{"id":"1","episode_num":1,"title":"Arrival"},{"id":"2","episode_num":2,"title":"The Key"}]}})";
    const bool live = action == "get_live_streams", series = action == "get_series";
    for (int i = 0; i < (series ? 6 : 12); ++i) {
        QJsonObject o { { "name", live ? Channels[i] : series ? Shows[i] : Films[i] }, { "category_id", i % 3 ? "1" : "2" }, { "rating", QString::number(6 + i * 7 % 30 / 10.0) } };
        o[series ? "series_id" : "stream_id"] = i + 1;
        o[series ? "cover" : "stream_icon"] = live ? QString() : host + "/poster/" + QString::number(i + (series ? 20 : 0));
        if (live) o["epg_channel_id"] = "ch" + QString::number(i);
        list += o;
    }
    return QJsonDocument(list).toJson();
}

int main(int argc, char *argv[])
{
    // Every start of the program is a process of its own, as in real use.
    const int stage = argc > 3 ? atoi(argv[1]) : 0;
    if (!stage) {
        QCoreApplication app(argc, argv);
        QTemporaryDir dir;
        for (const char *stage : { "1", "2", "3" })
            CHECK(QProcess::execute(app.applicationFilePath(), { stage, dir.path(), app.arguments().value(1, "-") }) == 0);
        qInfo("PASSED");
        return 0;
    }
    qputenv("QT_QPA_PLATFORM", "offscreen");  // never touches the real screen
    qputenv("QT_QUICK_BACKEND", "software");
    QStandardPaths::setTestModeEnabled(true);
    QGuiApplication app(argc, argv);
    app.setApplicationName(APP_NAME);
    app.setFont(QFont("Bahnschrift"));
    const QString pictures = qstrcmp(argv[3], "-") ? QString::fromLocal8Bit(argv[3]) : QString();
    if (!pictures.isEmpty())
        QDir().mkpath(pictures);

    QTcpServer provider;
    CHECK(provider.listen(QHostAddress::LocalHost));
    QObject::connect(&provider, &QTcpServer::newConnection, [&] {
        QTcpSocket *s = provider.nextPendingConnection();
        QObject::connect(s, &QTcpSocket::readyRead, s, [s, &provider] {
            const QByteArray target = s->readAll().split(' ').value(1);
            const QByteArray body = answer(QUrl("http://127.0.0.1:" + QString::number(provider.serverPort()) + QString::fromLatin1(target)));
            s->write("HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Length: " + QByteArray::number(body.size()) + "\r\n\r\n" + body);
            s->disconnectFromHost();
        });
    });
    const QDir dir(QString::fromLocal8Bit(argv[2]));
    QFile playlist(dir.filePath("list.m3u"));
    CHECK(playlist.open(QIODevice::WriteOnly) && playlist.write("#EXTM3U\n#EXTINF:-1 group-title=\"News\",Northlight News\nhttp://127.0.0.1:1/a\n#EXTINF:-1,Harbor One\nhttp://127.0.0.1:1/b\n") > 0);
    playlist.close();

    QQuickWindow *window = nullptr;
    auto press = [&](int key, int times = 1) { for (int i = 0; i < times; ++i) QTest::keyClick(window, Qt::Key(key)); };
    auto type = [&](const QString &text) { for (QChar c : text) QTest::keyClick(window, c.toLatin1()); };
    auto page = [&] { return window->findChild<QQuickItem *>("page")->property("item").value<QObject *>(); };
    auto shows = [&](const QString &text) {
        QList<QQuickItem *> items { window->contentItem() };
        while (!items.isEmpty()) {
            const QQuickItem *i = items.takeLast();
            const QVariant shown = i->property("displayText");  // an input field; hides passwords
            if (!i->isVisible())
                continue;
            if ((shown.isValid() ? shown : i->inherits("QQuickText") ? i->property("text") : QVariant()).toString().contains(text))
                return true;
            items += i->childItems();
        }
        return false;
    };
    auto shot = [&](const char *name) {
        QTest::qWait(500);  // animations
        const QImage image = window->grabWindow();
        CHECK(!image.isNull());
        if (!pictures.isEmpty())
            CHECK(image.save(pictures + '/' + name + ".png"));
    };
    auto start = [&](App &tv) {
        CHECK(tv.start());
        window = qobject_cast<QQuickWindow *>(tv.engine->rootObjects().first());
        CHECK(window);
        window->setVisibility(QWindow::Windowed);
        window->resize(1920, 1080);
        window->requestActivate();
        CHECK(QTest::qWaitForWindowActive(window));
    };
    const QString folder = dir.filePath("data");
    if (stage == 1) {
        App tv(folder);
        start(tv);
        CHECK(shows("Create a profile"));  // nothing exists yet, so the form is open
        press(Qt::Key_Down, 3);
        press(Qt::Key_Return);
        CHECK(shows("Enter a name") && tv.profiles.list().isEmpty());
        press(Qt::Key_Up, 3);
        type("Living room");
        press(Qt::Key_Down, 2);
        type("https://tv.example.com/list.m3u");
        shot("profile-form");
        press(Qt::Key_Backspace, 31);
        press(Qt::Key_Up);
        press(Qt::Key_Right);
        press(Qt::Key_Down);
        type("127.0.0.1:" + QString::number(provider.serverPort()));
        press(Qt::Key_Return);
        type("viewer");
        press(Qt::Key_Return);
        type("topsecret");
        CHECK(!shows("topsecret"));
        press(Qt::Key_Return, 2);
        CHECK(tv.profiles.list().size() == 1 && shows("Living room"));

        press(Qt::Key_Right);  // a second profile, from a local file
        press(Qt::Key_Return);
        type("Kids");
        press(Qt::Key_Down, 2);
        type(dir.filePath("none.m3u"));
        press(Qt::Key_Return, 2);
        CHECK(shows("not found") && tv.profiles.list().size() == 1);
        press(Qt::Key_Up);
        for (int i = 0; i < 8; ++i) press(Qt::Key_Backspace);
        type("list.m3u");
        press(Qt::Key_Return, 2);
        CHECK(tv.profiles.list().size() == 2 && page()->property("current") == 1);
        press(Qt::Key_Left);
        shot("profiles");
        press(Qt::Key_Delete);
        CHECK(shows("Delete the profile Living room?"));
        press(Qt::Key_Escape);
        CHECK(tv.profiles.list().size() == 2);
        press(Qt::Key_E);
        CHECK(shows("Edit the profile") && !shows("topsecret"));
        press(Qt::Key_Escape);

        press(Qt::Key_Return);
        CHECK(!tv.profiles.current().isEmpty() && shows("Live TV"));
        CHECK(QTest::qWaitFor([&] { return !tv.library->busy(); }, 20000) && tv.library->status().isEmpty());
        shot("home");
        press(Qt::Key_Return);
        CHECK(QTest::qWaitFor([&] { return shows("Northlight News") && shows("Morning Report"); }, 5000));
        press(Qt::Key_Down, 2);
        shot("live");
        press(Qt::Key_Escape);
        press(Qt::Key_Right);
        press(Qt::Key_Return);
        CHECK(QTest::qWaitFor([&] { return shows("Glass Harbor"); }, 5000));
        type("glass");
        CHECK(QTest::qWaitFor([&] { return shows("1 item"); }, 5000) && !shows("Marigold"));
        press(Qt::Key_Escape);
        QTest::qWait(1500);
        shot("movies");
        press(Qt::Key_Escape);
        press(Qt::Key_Right);
        press(Qt::Key_Return);
        CHECK(QTest::qWaitFor([&] { return shows("Lanterns"); }, 5000));
        press(Qt::Key_Return);
        CHECK(QTest::qWaitFor([&] { return shows("Season 1, episode 2") && shows("The Key"); }, 5000));
        press(Qt::Key_Escape, 2);
        press(Qt::Key_Right, 3);
        press(Qt::Key_Return);
        CHECK(shows("Spotify is not available yet"));
        press(Qt::Key_Escape);
        press(Qt::Key_Right);
        press(Qt::Key_Return);
        shot("settings");
        QSignalSpy restart(&tv.profiles, &Profiles::restart);
        press(Qt::Key_Down);
        press(Qt::Key_Return);
        CHECK(restart.count() == 1);
    }
    if (stage == 2) {
        App tv(folder);  // what the restart does
        start(tv);
        CHECK(shows("Who is watching?") && page()->property("current") == 0);
        press(Qt::Key_Right);
        press(Qt::Key_Return);
        CHECK(shows("Kids") && shows("Live TV"));
        CHECK(QTest::qWaitFor([&] { return !tv.library->busy(); }, 20000) && tv.library->status().isEmpty());
        press(Qt::Key_Return);
        CHECK(QTest::qWaitFor([&] { return shows("Harbor One") && shows("2 items"); }, 5000) && !shows("Kite Kids"));  // its own library
        press(Qt::Key_Escape);
    }
    if (stage == 3) {
        App tv(folder);
        start(tv);
        press(Qt::Key_Left);
        press(Qt::Key_Delete);
        press(Qt::Key_Return);
        CHECK(tv.profiles.list().size() == 1 && tv.profiles.list()[0].toMap()["name"] == "Kids" && QDir(folder + "/profiles").entryList(QDir::Dirs | QDir::NoDotAndDotDot).size() == 1);
    }
    return 0;
}
