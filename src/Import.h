#pragma once
#include <QByteArray>
#include <QDateTime>
#include <QIODevice>
#include <QList>
#include <QSet>
#include <QString>
#include <QVariantList>
#include <functional>

struct Source {
    QString server, user, password, m3u;
    bool isXtream() const { return !server.isEmpty() && !user.isEmpty(); }
    bool isValid() const { return isXtream() || !m3u.isEmpty(); }
    QString fingerprint() const;  // tells sources apart without revealing them
    QString streamUrl(const QString &folder, const QString &id, const QString &extension) const;
};

struct Entry {
    int kind = 0;
    QString category, name, extId, url, logo, epg;  // epg: the name of the channel in the programme guide
    qint64 added = 0;
    double rating = 0;
    int year = 0;
};

struct Program {
    QString channel, title;
    qint64 start = 0, stop = 0;
};

QList<Entry> parseM3u(QIODevice &input);
QList<Entry> parseXtream(int kind, const QByteArray &categories, const QByteArray &streams, const Source &source);
QVariantList parseEpisodes(const QByteArray &json, const Source &source);
QList<Program> parseGuide(const QByteArray &xml, const QSet<QString> &channels, qint64 now);  // leaves out finished programmes
void replaceGuide(const QList<Program> &programs);
void replaceLibrary(const QList<Entry> &entries, const QList<int> &kinds);  // only the given kinds change
void markImported(int kind, const QString &fingerprint);
QDateTime lastImport();  // the oldest of the three kinds; invalid if there is none
QList<int> staleKinds(const QString &fingerprint);  // older than 24 hours or from another source

// These block the calling thread, so never call them from the interface. They return an error text, empty on success.
// Downloads only the given kinds; when one fails its saved entries stay and the others go on. progress: at the start and the end.
QString importLibrary(const Source &source, const QList<int> &kinds, const std::function<void(int kind, bool done)> &progress);
bool guideStale(const QString &fingerprint);  // older than 12 hours; providers send about one day ahead
QString importGuide(const Source &source);  // the saved guide stays when it fails
QByteArray fetchEpisodes(const Source &source, const QString &seriesId, QString *error);
