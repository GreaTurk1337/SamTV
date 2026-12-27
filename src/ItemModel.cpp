#include "ItemModel.h"
#include "Db.h"
#include <QCache>
#include <QDateTime>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>
#include <QtConcurrentRun>

static constexpr int PageSize = 100;
// Outlives the screens; the key contains the revision of the list, so it never gets old. Used by the interface thread only.
static QCache<QString, QList<qint64>> s_lists(1000000);  // 1 million ids in total, 8 MB

ItemModel::ItemModel(QObject *parent) : QAbstractListModel(parent)
{
    m_reload.setSingleShot(true);
    connect(this, &ItemModel::queryChanged, &m_reload, qOverload<>(&QTimer::start));
    connect(&m_reload, &QTimer::timeout, this, &ItemModel::reload);
    m_reload.start();
}

QHash<int, QByteArray> ItemModel::roleNames() const
{
    return { { Name, "name" }, { Num, "num" }, { Rating, "rating" }, { Year, "year" }, { ItemId, "itemId" }, { Logo, "logo" }, { Favorite, "favorite" },
             { Program, "program" }, { ProgramStart, "programStart" }, { ProgramStop, "programStop" } };
}

void ItemModel::reload()
{
    static const char *orders[] = { "num", "name_norm", "added DESC", "rating DESC" };
    QString match;
    for (const QString &word : Db::fold(m_search).remove('"').split(' ', Qt::SkipEmptyParts))
        match += '"' + word + "\"* ";

    const bool marked = m_category < 0;
    QString sql = marked ? "SELECT id FROM me.mark m CROSS JOIN item USING(kind, ext_id) WHERE kind=?" : "SELECT id FROM item WHERE kind=?";
    if (m_category)
        sql += marked ? " AND m.list=?" : m_group.isEmpty() ? " AND category_id=?" : " AND category_id IN (" + m_group + ')';
    if (!match.isEmpty())
        sql += " AND id IN (SELECT rowid FROM item_fts WHERE item_fts MATCH ?)";
    sql += QString(" ORDER BY ") + (m_category == -Db::Watched ? "at DESC LIMIT 100" : orders[qBound(0, m_sort, 3)]);

    const int generation = ++m_generation;
    const QString key = QString("%1|%2|%3|%4|%5|%6").arg(Db::revision()).arg(m_kind).arg(m_category).arg(m_sort).arg(m_group, match);
    if (const auto *ids = marked ? nullptr : s_lists.object(key)) {
        show(*ids);
        return;
    }
    QtConcurrent::run(Db::pool(), [=, kind = m_kind, category = m_group.isEmpty() ? m_category : 0] {
        QSqlQuery q(Db::connection());
        q.setForwardOnly(true);
        q.prepare(sql);
        q.addBindValue(kind);
        if (category)
            q.addBindValue(qAbs(category));
        if (!match.isEmpty())
            q.addBindValue(match);
        if (!q.exec())
            qWarning("Could not read the list: %s", qPrintable(q.lastError().text()));
        QList<qint64> ids;
        while (q.next())
            ids += q.value(0).toLongLong();
        return ids;
    }).then(this, [this, generation, key, marked](const QList<qint64> &ids) {
        if (generation != m_generation)
            return;  // a newer query is running
        if (!ids.isEmpty() && !marked)
            s_lists.insert(key, new QList<qint64>(ids), ids.size());
        show(ids);
    });
}

void ItemModel::show(const QList<qint64> &ids)
{
    beginResetModel();
    m_ids = ids;
    m_pages.clear();
    endResetModel();
    emit loaded();
}

const QList<ItemModel::Row> &ItemModel::page(int number) const
{
    if (auto it = m_pages.constFind(number); it != m_pages.constEnd())
        return *it;
    if (m_pages.size() > 20)
        m_pages.clear();
    const QList<qint64> ids = m_ids.mid(number * PageSize, PageSize);
    QStringList list;
    for (qint64 id : ids)
        list += QString::number(id);
    QHash<qint64, Row> rows;
    QSqlQuery q(Db::connection());
    q.setForwardOnly(true);
    const QString now = QString::number(QDateTime::currentSecsSinceEpoch());
    if (!q.exec("SELECT id,name,num,rating,year,logo,EXISTS(SELECT 1 FROM me.mark m WHERE m.list=1 AND m.kind=item.kind AND m.ext_id=item.ext_id),g.title,g.start,g.stop"
                " FROM item LEFT JOIN guide g ON g.channel=item.epg AND g.start<=" + now + " AND g.stop>" + now + " WHERE id IN (" + list.join(',') + ')'))
        qWarning("Could not read the rows: %s", qPrintable(q.lastError().text()));
    while (q.next())
        rows.insert(q.value(0).toLongLong(), { q.value(1).toString(), q.value(2).toInt(), q.value(3).toDouble(), q.value(4).toInt(), q.value(0).toLongLong(), q.value(5).toString(), q.value(6).toBool(),
                                                q.value(7).toString(), q.value(8).toLongLong(), q.value(9).toLongLong() });
    QList<Row> &result = m_pages[number];
    for (qint64 id : ids)
        result += rows.value(id);
    return result;
}

QVariant ItemModel::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const Row &row = page(index.row() / PageSize).at(index.row() % PageSize);
    switch (role) {
    case Name: return row.name;
    case Num: return row.num;
    case Rating: return row.rating;
    case Year: return row.year;
    case ItemId: return row.id;
    case Logo: return row.logo;
    case Favorite: return row.favorite;
    case Program: return row.program;
    case ProgramStart: return row.start;
    case ProgramStop: return row.stop;
    }
    return {};
}

bool ItemModel::toggleFavorite(int row)
{
    if (row < 0 || row >= m_ids.size())
        return false;
    page(row / PageSize);
    Row &r = m_pages[row / PageSize][row % PageSize];
    r.favorite = !r.favorite;
    Db::setMark(Db::Favorite, r.id, r.favorite);
    emit dataChanged(index(row), index(row), { Favorite });
    return r.favorite;
}

void ItemModel::updatePrograms()
{
    m_pages.clear();
    if (!m_ids.isEmpty())
        emit dataChanged(index(0), index(rowCount() - 1), { Program, ProgramStart, ProgramStop });
}

QVariantList ItemModel::guide(qint64 itemId) const
{
    QVariantList result;
    QSqlQuery q(Db::connection());
    q.prepare("SELECT start,title FROM guide WHERE channel=(SELECT epg FROM item WHERE id=?) AND stop>? ORDER BY start LIMIT 4");
    q.addBindValue(itemId);
    q.addBindValue(QDateTime::currentSecsSinceEpoch());
    q.exec();
    while (q.next())
        result += QVariantMap { { "start", q.value(0) }, { "title", q.value(1) } };
    return result;
}

void ItemModel::markWatched(qint64 itemId) { Db::setMark(Db::Watched, itemId, true); }

void ItemModel::clearWatched()
{
    Db::clearMarks(Db::Watched, m_kind);
    refresh();
}

QVariantList ItemModel::categories() const
{
    static const QRegularExpression parts(QStringLiteral("^([^\\s|]+)(?:\\s*[|-]\\s*|\\s+)(.+)$"));  // "UK| NEWS", "UK - FILMS"
    QVariantList result;
    QStringList order;  // a folder stands where its first category was
    QHash<QString, QVariantList> groups;
    int total = 0;
    QSqlQuery q(Db::connection());
    q.prepare("SELECT id,name,count FROM category WHERE kind=? ORDER BY id");
    q.addBindValue(m_kind);
    q.exec();
    while (q.next()) {
        total += q.value(2).toInt();
        const QString name = q.value(1).toString(), prefix = parts.match(name).captured(1);
        const QString key = prefix.isEmpty() ? name : prefix;
        if (!groups.contains(key))
            order += key;
        groups[key] += QVariantMap { { "id", q.value(0) }, { "name", name }, { "count", q.value(2) }, { "group", "" } };
    }
    for (const QString &key : std::as_const(order)) {
        QVariantList children = groups[key];
        if (children.size() == 1) {
            result += children;
            continue;
        }
        QStringList ids;
        int count = 0;
        for (QVariant &child : children) {
            QVariantMap c = child.toMap();
            ids += c["id"].toString();
            count += c["count"].toInt();
            if (const auto m = parts.match(c["name"].toString()); m.hasMatch())
                c["name"] = m.captured(2);
            child = c;
        }
        QVariantMap folder { { "id", children[0].toMap()["id"] }, { "name", "All " + key }, { "count", count }, { "group", ids.join(',') } };
        children.prepend(folder);
        folder["name"] = key;
        folder["children"] = children;
        result += folder;
    }
    result.prepend(QVariantMap { { "group", "" }, { "id", -Db::Watched }, { "name", "Recently watched" }, { "count", 0 } });
    result.prepend(QVariantMap { { "group", "" }, { "id", -Db::Favorite }, { "name", "Favorites" }, { "count", 0 } });
    result.prepend(QVariantMap { { "group", "" }, { "id", 0 }, { "name", "All" }, { "count", total } });
    return result;
}
