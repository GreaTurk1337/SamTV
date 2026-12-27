#pragma once
#include <QObject>
#include <QProcess>

// Opens YouTube's own TV page full screen in a separate process, so closing it frees all memory of the browser.
class YouTube : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
public:
    explicit YouTube(const QString &folder, QObject *parent = nullptr);
    ~YouTube() override;
    bool active() const { return m_process.state() != QProcess::NotRunning; }
    Q_INVOKABLE void open();
    void close() { m_process.terminate(); }  // sends WM_CLOSE to the window

    static int run(int argc, char *argv[]);  // the process started with "--youtube <folder>"
signals:
    void activeChanged();
private:
    QString m_folder;  // the sign-in of this profile stays here
    QProcess m_process;
};
