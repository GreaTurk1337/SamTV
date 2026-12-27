#include "Player.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QStandardPaths>

// The arrow keys change the channel during live TV and the volume during a film; the "live" section makes the difference.
static QString findMpv()
{
    if (const QString found = QStandardPaths::findExecutable("mpv"); !found.isEmpty())
        return found;
    const QString app = QCoreApplication::applicationDirPath(), programs = qEnvironmentVariable("ProgramFiles");
    for (const QString &path : { app + "/mpv.exe", app + "/mpv/mpv.exe", programs + "/MPV Player/mpv.exe", programs + "/mpv/mpv.exe" })
        if (QFile::exists(path))
            return path;
    return {};
}

static const char Keys[] = R"(ESC quit
BS quit
ENTER script-message app-menu
KP_ENTER script-message app-menu
m script-message app-menu
SPACE cycle pause
RIGHT seek 10
LEFT seek -10
UP add volume 5
DOWN add volume -5
PGUP seek 300
PGDWN seek -300
a cycle audio
s cycle sub
i script-binding stats/display-stats-toggle
VOLUME_UP add volume 5
VOLUME_DOWN add volume -5
MUTE cycle mute
UP {live} script-message app-step -1
DOWN {live} script-message app-step 1
PGUP {live} script-message app-step -1
PGDWN {live} script-message app-step 1
)";

Player::Player(const QString &folder, QObject *parent) : QObject(parent), m_folder(folder)
{
    connect(&m_process, &QProcess::stateChanged, this, &Player::activeChanged);
    connect(&m_process, &QProcess::finished, this, [this] { m_connect.stop(); m_retry.stop(); m_socket.abort(); emit hdrChanged(false); });
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart)
            emit failed(QStringLiteral("The player (mpv) could not start."));
    });
    m_connect.setInterval(50);
    connect(&m_connect, &QTimer::timeout, this, [this] {
        if (m_socket.state() == QLocalSocket::UnconnectedState)
            m_socket.connectToServer(m_process.property("pipe").toString());
    });
    connect(&m_socket, &QLocalSocket::connected, this, [this] {
        m_connect.stop();
        send({ "observe_property", 1, "video-params/gamma" });
        load();
    });
    m_retry.setSingleShot(true);
    m_retry.setInterval(5000);
    connect(&m_retry, &QTimer::timeout, this, &Player::load);
    connect(&m_socket, &QLocalSocket::readyRead, this, &Player::read);
}

Player::~Player()
{
    m_process.disconnect(this);
    if (active()) {
        send({ "quit" });
        m_socket.flush();
        if (!m_process.waitForFinished(2000))
            m_process.kill();
    }
}

void Player::play(const QString &url, const QString &title, bool live)
{
    m_retry.setInterval(5000);
    m_url = url;
    m_title = title;
    m_guide.clear();
    m_live = live;
    if (active()) {
        if (m_socket.state() == QLocalSocket::ConnectedState)
            load();
        return;  // the last request is loaded once connected
    }
    const QString mpv = findMpv();
    if (mpv.isEmpty()) {
        emit failed("Playback needs the free player mpv, which was not found.\n\nOpen a terminal in Windows, run this command and try again:\nwinget install shinchiro.mpv");
        return;
    }
    const QString keys = m_folder + "/mpv-keys.conf";
    QFile file(keys);
    if (!file.open(QIODevice::WriteOnly) || file.write(Keys) < 0) {
        emit failed(QStringLiteral("Could not write the player settings."));
        return;
    }
    file.close();
    const QString script = m_folder + "/player.lua";
    QFile::remove(script);
    if (!QFile::copy(":/qt/qml/TvApp/assets/player.lua", script)) {
        emit failed("Could not write the player settings.");
        return;
    }
    QFile::setPermissions(script, QFile::ReadOwner | QFile::WriteOwner);  // so that it can be replaced next time
    const QString pipe = QString(APP_NAME "-%1").arg(QCoreApplication::applicationPid());
    const auto language = QLocale::system().language();
    const QString code = QLocale::languageToCode(language, QLocale::ISO639Part2B);
    m_process.setProperty("pipe", pipe);
    // The address contains the password, so it goes over IPC and never on the command line.
    m_process.start(mpv, { "--no-config", "--fs", "--idle=yes", "--force-window=immediate", "--profile=fast", "--vo=gpu-next",
        "--hwdec=d3d11va", "--priority=high", "--target-colorspace-hint=yes", "--no-osc", "--osd-font=Bahnschrift", "--osd-bar=no", "--script=" + script, "--script-opts-append=app-settings=" + m_folder + "/player.json", "--script-opts-append=app-language=" + code, "--script-opts-append=console-font_size=44", "--cursor-autohide=always",
        "--network-timeout=15", "--cache=yes", "--demuxer-max-bytes=256MiB", "--ytdl=no", "--slang=" + QLocale::languageToCode(language, QLocale::ISO639Part1) + ',' + code + ",en,eng", "--input-default-bindings=no",
        "--input-conf=" + keys, "--watch-later-dir=" + m_folder + "/watch-later", R"(--input-ipc-server=\\.\pipe\)" + pipe });
    m_connect.start();
}

void Player::setGuide(const QString &text)
{
    m_guide = text;
    if (m_socket.state() == QLocalSocket::ConnectedState)
        send({ "script-message", "app-guide", text });
}

void Player::send(const QJsonArray &command)
{
    m_socket.write(QJsonDocument(QJsonObject { { "command", command } }).toJson(QJsonDocument::Compact) + '\n');
}

void Player::load()
{
    send({ m_live ? "enable-section" : "disable-section", "live" });
    send({ "set_property", "deinterlace", m_live ? "auto" : "no" });
    send({ "set_property", "save-position-on-quit", !m_live });
    send({ "set_property", "force-media-title", m_title });
    send({ "script-message", "app-live", m_live ? "yes" : "no" });
    send({ "script-message", "app-guide", m_guide });
    m_retry.stop();
    send({ "loadfile", m_url, "replace" });
}

void Player::read()
{
    while (m_socket.canReadLine()) {
        const QJsonObject o = QJsonDocument::fromJson(m_socket.readLine()).object();
        const QString event = o["event"].toString();
        if (event == "client-message") {
            const QJsonArray args = o["args"].toArray();
            if (args.at(0) == "app-step")
                emit step(args.at(1).toString().toInt());
        } else if (event == "property-change" && o["data"].isString()) {
            const QString gamma = o["data"].toString();
            emit hdrChanged(gamma == "pq" || gamma == "hlg");
        } else if (event == "file-loaded") {
            m_retry.setInterval(5000);
            send({ "show-text", "" });
        } else if (event == "end-file") {
            if (o["reason"] == "error") {
                // Keep the text on the black screen; file-loaded removes it.
                send({ "show-text", QStringLiteral("%1 could not be opened. The server may not be working.\n%2Press Esc to go back.").arg(m_title, m_live ? "Trying again. " : ""), 3600000 });
                if (m_live)
                    m_retry.start(qMin(m_retry.interval() * 2, 120000));  // do not flood the server: 10, 20, 40, 80, 120 s
            } else if (o["reason"] == "eof" && !m_live)
                send({ "quit" });
            else if (o["reason"] == "eof")
                m_retry.start(2000);  // the live stream broke off, connect again
        }
    }
}
