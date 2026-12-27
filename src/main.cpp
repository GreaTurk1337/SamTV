#include "App.h"
#include "YouTube.h"
#include <QFont>
#include <QGuiApplication>
#include <QIcon>
#include <QProcess>
#include <QStandardPaths>

int main(int argc, char *argv[])
{
    if (argc > 1 && qstrcmp(argv[1], "--youtube") == 0)
        return YouTube::run(argc, argv);
    QGuiApplication app(argc, argv);
    app.setApplicationName(APP_NAME);
    app.setWindowIcon(QIcon(":/qt/qml/TvApp/assets/logo.svg"));
    app.setFont(QFont("Bahnschrift"));
    App tv(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    QObject::connect(&tv.profiles, &Profiles::restart, &app, [] {
        QProcess::startDetached(QCoreApplication::applicationFilePath(), {});
        QCoreApplication::quit();
    });
    return tv.start() ? app.exec() : 1;
}
