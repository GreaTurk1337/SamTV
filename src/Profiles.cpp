#include "Profiles.h"
#include "Secret.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUrl>
#include <QUuid>
#include <utility>

static const char NotSaved[] = "The profile could not be saved. Check the free disk space.";

Profiles::Profiles(const QString &folder, QObject *parent) : QObject(parent), m_folder(folder) { load(); }

void Profiles::load()
{
    const QString path = m_folder + "/profiles.json";
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument json = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!json.isObject()) {
        qWarning("profiles.json is damaged, keeping it as profiles.json.broken");
        QFile::remove(path + ".broken");
        QFile::rename(path, path + ".broken");
        return;
    }
    m_last = json["last"].toString();
    for (const auto &entry : json["profiles"].toArray()) {
        const QJsonObject v = entry.toObject();
        Profile p { v["id"].toString(), v["name"].toString(), QByteArray::fromBase64(v["secret"].toString().toLatin1()), {}, {} };
        if (p.id.isEmpty() || QUuid::fromString(p.id).toString(QUuid::WithoutBraces) != p.id || find(p.id) >= 0)
            continue;  // the id is a folder name that remove() deletes
        // Stays unreadable when the folder was copied from another PC or Windows account; editing the profile repairs it.
        const QJsonDocument secret = QJsonDocument::fromJson(Secret::unprotect(p.secret));
        p.key = QByteArray::fromBase64(secret["key"].toString().toLatin1());
        p.source = { secret["server"].toString(), secret["user"].toString(), secret["password"].toString(), secret["m3u"].toString() };
        m_profiles += p;
    }
}

bool Profiles::store() const
{
    QJsonArray profiles;
    for (const Profile &p : m_profiles)
        profiles += QJsonObject { { "id", p.id }, { "name", p.name }, { "secret", QString::fromLatin1(p.secret.toBase64()) } };
    QSaveFile file(m_folder + "/profiles.json");
    return QDir().mkpath(m_folder) && file.open(QIODevice::WriteOnly)
        && file.write(QJsonDocument(QJsonObject { { "last", m_last }, { "profiles", profiles } }).toJson()) > 0 && file.commit();
}

int Profiles::find(const QString &id) const
{
    for (int i = 0; i < m_profiles.size(); ++i)
        if (m_profiles[i].id == id)
            return i;
    return -1;
}

QVariantList Profiles::list() const
{
    QVariantList result;
    for (const Profile &p : m_profiles)
        result += QVariantMap { { "id", p.id }, { "name", p.name }, { "xtream", p.source.isXtream() }, { "readable", p.source.isValid() },
                                { "server", p.source.server }, { "user", p.source.user } };
    return result;
}

int Profiles::last() const { return qMax(0, find(m_last)); }

Source Profiles::source() const { return m_profiles.value(find(m_current)).source; }
QByteArray Profiles::key() const { return m_profiles.value(find(m_current)).key; }

QString Profiles::parseSource(bool xtream, const QString &address, const QString &user, const QString &password, Source *result)
{
    QString text = address.trimmed();
    if (text.size() > 1 && text.startsWith('"') && text.endsWith('"'))
        text = text.mid(1, text.size() - 2).trimmed();  // "Copy as path" in Explorer adds quotes
    if (text.isEmpty())
        return xtream ? "Enter the server address." : "Enter the address or file path of your M3U playlist.";
    if (xtream && !text.contains("://"))
        text.prepend("http://");
    if (text.startsWith("file:", Qt::CaseInsensitive))
        text = QUrl(text).toLocalFile();
    if (text.contains("://")) {
        const QUrl url(text, QUrl::StrictMode);
        if (!url.isValid() || (url.scheme() != "http" && url.scheme() != "https") || url.host().isEmpty())
            return "This address is not valid. It must start with http:// or https://.";
        if (!xtream) {
            *result = { {}, {}, {}, text };
            return {};
        }
        if (user.trimmed().isEmpty() || password.isEmpty())
            return "Enter the user name and the password.";
        *result = { url.adjusted(QUrl::RemovePath | QUrl::RemoveQuery | QUrl::RemoveFragment | QUrl::RemoveUserInfo).toString(), user.trimmed(), password, {} };
        return {};
    }
    const QFileInfo info(text);
    if (!info.isAbsolute())
        return "Enter an address that starts with http:// or https://, or a full path such as C:\\TV\\list.m3u.";
    if (!info.isFile())
        return "This file was not found.";
    QFile file(info.absoluteFilePath());
    if (!file.open(QIODevice::ReadOnly))
        return "This file could not be read.";
    if (!file.read(65536).contains("#EXTINF"))
        return "This file is not an M3U playlist.";
    *result = { {}, {}, {}, info.absoluteFilePath() };
    return {};
}

QString Profiles::save(const QString &id, const QString &rawName, bool xtream, const QString &address, const QString &user, const QString &password)
{
    const int row = find(id);
    const QString name = rawName.simplified();
    if (name.isEmpty())
        return "Enter a name for this profile.";
    if (name.size() > 24)
        return "The name can have up to 24 characters.";
    for (const Profile &p : m_profiles)
        if (p.id != id && p.name.compare(name, Qt::CaseInsensitive) == 0)
            return "There is already a profile with this name.";
    if (row < 0 && m_profiles.size() >= Limit)
        return QString("There can be up to %1 profiles.").arg(Limit);

    Profile p = row < 0 ? Profile { QUuid::createUuid().toString(QUuid::WithoutBraces), {}, {}, {}, {} } : m_profiles[row];
    const Source old = p.source;
    p.name = name;
    const bool same = old.isValid() && old.isXtream() == xtream;
    if (!same || xtream || !address.trimmed().isEmpty()) {
        const QString error = parseSource(xtream, address, user, same && password.isEmpty() ? old.password : password, &p.source);
        if (!error.isEmpty())
            return error;
    }
    if (p.key.isEmpty()) {
        p.key = Secret::newKey();
        // The library of an unreadable profile was locked with the lost key; favourites are not in it.
        for (const char *file : { "library.db", "library.db-wal", "library.db-shm" })
            QFile::remove(folder(p.id) + '/' + file);
    }
    p.secret = Secret::protect(QJsonDocument(QJsonObject { { "key", QString::fromLatin1(p.key.toBase64()) }, { "server", p.source.server },
        { "user", p.source.user }, { "password", p.source.password }, { "m3u", p.source.m3u } }).toJson(QJsonDocument::Compact));
    if (p.secret.isEmpty())
        return "Windows could not protect the address, so the profile was not saved.";
    const QList<Profile> before = m_profiles;
    const QString last = std::exchange(m_last, p.id);
    if (row < 0)
        m_profiles += p;
    else
        m_profiles[row] = p;
    if (!store()) {
        m_profiles = before;
        m_last = last;
        return NotSaved;
    }
    emit changed();
    return {};
}

QString Profiles::remove(const QString &id)
{
    const int row = find(id);
    if (row < 0 || id == m_current)
        return {};
    if (QDir data(folder(id)); data.exists() && !data.removeRecursively())
        return "Some files of this profile are still in use. Try again in a moment.";
    const QList<Profile> before = m_profiles;
    m_profiles.removeAt(row);
    if (!store()) {
        m_profiles = before;
        return NotSaved;
    }
    emit changed();
    return {};
}

QString Profiles::open(const QString &id)
{
    const int row = find(id);
    if (row < 0 || !m_current.isEmpty())
        return {};
    if (!m_profiles[row].source.isValid() || m_profiles[row].key.isEmpty())
        return "The saved address can only be read by the Windows account that made it. Press E and enter it again.";
    if (!QDir().mkpath(folder(id)))
        return "The profile folder could not be created.";
    m_current = m_last = id;
    store();  // only remembers the last profile; opening it works without
    emit opening();
    emit opened();
    return {};
}
