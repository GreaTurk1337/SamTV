#pragma once
#include <QSqlDatabase>
#include <QString>
#include <QThreadPool>

namespace Db {
enum Kind { Live, Movie, Series };

void setPath(const QString &path);
QSqlDatabase connection();      // one connection per thread
QThreadPool *pool();            // heavy queries run here so the interface never waits
QString fold(const QString &);  // "Işık ŞEHİR" -> "isik sehir"
int revision();                 // grows whenever the list changes
void bumpRevision();
void createSchema();
enum Mark { Favorite = 1, Watched = 2 };  // shown in the list as the categories -1 and -2
void setMark(Mark list, qint64 itemId, bool on);
void clearMarks(Mark list, int kind);
void recover();                 // deletes a damaged file; the list is downloaded again
}
