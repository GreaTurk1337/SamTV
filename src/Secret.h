#pragma once
#include <QByteArray>
#include <QString>

// Playlist and login addresses contain passwords, so nothing that holds one is written to disk in plain text.
namespace Secret {
// Windows DPAPI: only the same Windows account can read it back. Empty on failure.
QByteArray protect(const QByteArray &plain);
QByteArray unprotect(const QByteArray &blob);

QByteArray newKey();
void setKey(const QByteArray &key);     // key of the open profile; it is stored with protect()
QString seal(const QString &text);      // AES-256-GCM; empty text stays empty
QString open(const QString &sealed);    // empty when it was changed or belongs to another key
QString digest(const QString &text);    // stable id of an address that does not reveal it
}
