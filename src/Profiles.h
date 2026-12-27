#pragma once
#include "Import.h"
#include <QObject>
#include <QVariantList>

// The people using this PC. Each profile has its own source, library, favourites, history and YouTube sign-in in its own folder.
class Profiles : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList list READ list NOTIFY changed)
    Q_PROPERTY(int last READ last NOTIFY changed)          // row to start on
    Q_PROPERTY(QString current READ current NOTIFY opened)  // empty: the profile screen is showing

public:
    static constexpr int Limit = 8;

    explicit Profiles(const QString &folder, QObject *parent = nullptr);
    QVariantList list() const;
    int last() const;
    QString current() const { return m_current; }
    Source source() const;                                // of the open profile
    QByteArray key() const;
    QString folder() const { return folder(m_current); }

    // These return an error to show, empty on success. id is empty for a new profile.
    // While editing, an empty address or password keeps the saved one.
    Q_INVOKABLE QString save(const QString &id, const QString &name, bool xtream, const QString &address, const QString &user, const QString &password);
    Q_INVOKABLE QString remove(const QString &id);
    Q_INVOKABLE QString open(const QString &id);
    Q_INVOKABLE void choose() { emit restart(); }

    static QString parseSource(bool xtream, const QString &address, const QString &user, const QString &password, Source *result);

signals:
    void changed();
    void opening();
    void opened();
    void restart();  // a fresh start is the simplest way to let go of the open library

private:
    struct Profile { QString id, name; QByteArray secret, key; Source source; };
    QString folder(const QString &id) const { return m_folder + "/profiles/" + id; }
    int find(const QString &id) const;
    void load();
    bool store() const;

    QString m_folder, m_current, m_last;
    QList<Profile> m_profiles;
};
