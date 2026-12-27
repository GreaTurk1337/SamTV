#pragma once
#include <QAbstractListModel>
#include <QTimer>
#include <QVariantList>

// Keeps only the ids in memory and reads the rows in pages of 100.
class ItemModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int kind MEMBER m_kind NOTIFY queryChanged)
    Q_PROPERTY(int category MEMBER m_category NOTIFY queryChanged)  // 0: all, -1: favourites, -2: recently watched
    Q_PROPERTY(QString group MEMBER m_group NOTIFY queryChanged)  // the categories inside a folder: "3,4,9"
    Q_PROPERTY(int sort MEMBER m_sort NOTIFY queryChanged)
    Q_PROPERTY(QString search MEMBER m_search NOTIFY queryChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY loaded)

public:
    enum Sort { ByNumber, ByName, ByAdded, ByRating };
    enum Role { Name = Qt::UserRole + 1, Num, Rating, Year, ItemId, Logo, Favorite, Program, ProgramStart, ProgramStop };

    explicit ItemModel(QObject *parent = nullptr);
    int rowCount(const QModelIndex & = {}) const override { return int(m_ids.size()); }
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    Q_INVOKABLE QVariantList categories() const;  // those with the same first word are grouped in "children"
    Q_INVOKABLE bool toggleFavorite(int row);  // returns the new state
    Q_INVOKABLE void markWatched(qint64 itemId);
    Q_INVOKABLE void clearWatched();
    Q_INVOKABLE void updatePrograms();  // time went on or the guide was updated
    Q_INVOKABLE QVariantList guide(qint64 itemId) const;  // the current programme and the next three
    Q_INVOKABLE void refresh() { m_reload.start(); }

signals:
    void queryChanged();
    void loaded();

private:
    struct Row { QString name; int num = 0; double rating = 0; int year = 0; qint64 id = 0; QString logo; bool favorite = false; QString program; qint64 start = 0, stop = 0; };
    void reload();
    void show(const QList<qint64> &ids);
    const QList<Row> &page(int number) const;

    int m_kind = 0, m_category = 0, m_sort = 0, m_generation = 0;
    QString m_search, m_group;
    QList<qint64> m_ids;
    mutable QHash<int, QList<Row>> m_pages;
    QTimer m_reload;  // one query for properties that change together
};
