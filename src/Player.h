#pragma once
#include <QLocalSocket>
#include <QObject>
#include <QProcess>
#include <QTimer>

// Runs mpv as a separate full-screen process and controls it over JSON IPC.
class Player : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)

public:
    explicit Player(const QString &folder, QObject *parent = nullptr);
    ~Player() override;
    bool active() const { return m_process.state() != QProcess::NotRunning; }
    Q_INVOKABLE void play(const QString &url, const QString &title, bool live);

    Q_INVOKABLE void setGuide(const QString &text);  // programme text in the info bar; play() clears it

    QString url() const { return m_url; }

signals:
    void activeChanged();
    void step(int delta);              // asks for another channel during live TV
    void failed(const QString &text);
    void hdrChanged(bool hdr);         // whether the video that plays is HDR

private:
    void send(const QJsonArray &command);
    void load();
    void read();

    QString m_folder, m_url, m_title, m_guide;
    bool m_live = false;
    QProcess m_process;
    QLocalSocket m_socket;
    QTimer m_connect;
    QTimer m_retry;  // tries a live channel again that did not open
};
