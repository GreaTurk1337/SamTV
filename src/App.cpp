#include "App.h"
#include "Db.h"
#include "Downloads.h"
#include "ItemModel.h"
#include "Library.h"
#include "Player.h"
#include "Secret.h"
#include "System.h"
#include "YouTube.h"
#include <QCoreApplication>
#include <QNetworkDiskCache>
#include <QQmlContext>
#include <QStandardPaths>
#include <windows.h>

QNetworkAccessManager *CachedNetwork::create(QObject *parent)
{
    auto *net = new QNetworkAccessManager(parent);
    auto *cache = new QNetworkDiskCache(net);
    cache->setCacheDirectory(QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/images");
    cache->setMaximumCacheSize(1LL << 30);
    net->setCache(cache);
    net->setTransferTimeout(15000);
    return net;
}

App::App(const QString &folder) : profiles(folder) { connect(&profiles, &Profiles::opening, this, &App::openProfile); }

App::~App()
{
    engine.reset();  // the screens go before the objects they show
    m_youtube.reset();
    m_player.reset();
    m_downloads.reset();
    m_system.reset();
    Db::pool()->waitForDone();
    // A download of the list can take a minute and is safe to cut: the database keeps only finished updates.
    if (!QThreadPool::globalInstance()->waitForDone(1000))
        TerminateProcess(GetCurrentProcess(), 0);
}

bool App::start()
{
    qmlRegisterType<ItemModel>("TvApp.Core", 1, 0, "ItemModel");
    engine = std::make_unique<QQmlApplicationEngine>();
    engine->setNetworkAccessManagerFactory(&m_network);
    engine->rootContext()->setContextProperty("profiles", &profiles);
    engine->loadFromModule("TvApp", "Main");
    return !engine->rootObjects().isEmpty();
}

void App::openProfile()
{
    const QString folder = profiles.folder();
    Secret::setKey(profiles.key());
    Db::setPath(folder + "/library.db");
    Db::recover();
    Db::createSchema();
    m_system = std::make_unique<System>();
    library = std::make_unique<Library>(profiles.source());
    m_player = std::make_unique<Player>(folder);
    // File names are numbered per profile, so every profile saves into its own folder.
    m_downloads = std::make_unique<Downloads>(QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) + '/' + QCoreApplication::applicationName() + '/' + profiles.current().left(8));
    m_youtube = std::make_unique<YouTube>(folder + "/youtube");
    connect(m_player.get(), &Player::hdrChanged, m_system.get(), &System::setHdr);
    connect(m_player.get(), &Player::activeChanged, m_downloads.get(), [this] { m_downloads->setPaused(m_player->active() && m_player->url().contains("://")); });
    QQmlContext *context = engine->rootContext();
    context->setContextProperty("library", library.get());
    context->setContextProperty("player", m_player.get());
    context->setContextProperty("downloads", m_downloads.get());
    context->setContextProperty("youtube", m_youtube.get());
    library->start();
}
