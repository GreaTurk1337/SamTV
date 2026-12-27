#pragma once
#include "Profiles.h"
#include <QQmlApplicationEngine>
#include <QQmlNetworkAccessManagerFactory>
#include <memory>

class Library;
class Player;
class Downloads;
class YouTube;
class System;

// Keeps posters and logos on disk.
class CachedNetwork : public QQmlNetworkAccessManagerFactory
{
public:
    QNetworkAccessManager *create(QObject *parent) override;
};

// Shows the profile screen; everything that belongs to a profile is created when one is opened.
class App : public QObject
{
public:
    explicit App(const QString &folder);
    ~App() override;
    bool start();

    Profiles profiles;
    std::unique_ptr<QQmlApplicationEngine> engine;
    std::unique_ptr<Library> library;

private:
    void openProfile();
    CachedNetwork m_network;
    std::unique_ptr<System> m_system;
    std::unique_ptr<Player> m_player;
    std::unique_ptr<Downloads> m_downloads;
    std::unique_ptr<YouTube> m_youtube;
};
