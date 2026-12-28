#include "sqlrepositories.h"
#include "databasesqlhelpers.h"
#include <QSqlQuery>
#include <QSqlError>
#include <QMutexLocker>
#include <QDebug>
#include <QHash>
#include <QScopeGuard>
#include <QSet>

namespace
{
// MySQL can report the number of changed rows. Reordering includes siblings
// whose position is already correct, but a deleted tag must still fail.
bool matchedTag(QSqlDatabase& db, QSqlQuery& update, qint64 id)
{
    const int affected = update.numRowsAffected();
    if (affected != 0 || db.driverName() == QStringLiteral("QSQLITE"))
        return affected == 1;

    update.finish();
    QSqlQuery existing(db);
    existing.prepare(QStringLiteral("SELECT id FROM tags WHERE id = :id"));
    existing.bindValue(QStringLiteral(":id"), id);
    return existing.exec() && existing.next();
}

// Run after the writes, while this transaction holds the changed rows. Lock
// each remaining ancestor until commit so two clients cannot close a cycle.
bool validParentChains(QSqlDatabase& db, const QHash<qint64, qint64>& changed)
{
    QSqlQuery lookup(db);
    QString sql = QStringLiteral("SELECT parent_id FROM tags WHERE id = :id");
    if (db.driverName() != QStringLiteral("QSQLITE"))
        sql += QStringLiteral(" FOR UPDATE");
    if (!lookup.prepare(sql))
        return false;

    QSet<qint64> checked;
    for (auto it = changed.cbegin(); it != changed.cend(); ++it)
    {
        QSet<qint64> path;
        qint64 id = it.key();
        while (id >= 0 && !checked.contains(id))
        {
            if (path.contains(id))
                return false;
            path.insert(id);
            const auto parent = changed.constFind(id);
            if (parent != changed.cend())
            {
                id = parent.value();
                continue;
            }
            lookup.bindValue(QStringLiteral(":id"), id);
            if (!lookup.exec() || !lookup.next())
                return false;
            id = database_sql::tagParentId(lookup.value(0));
            lookup.finish();
        }
        checked.unite(path);
    }
    return true;
}
} // namespace

qint64 SqlTagRepository::insertTag(const Tag& tag)
{
    QMutexLocker locker(&dbMutex_);

    QSqlQuery query(db_);
    query.prepare("INSERT INTO tags (name, parent_id, sort_order, created_time) VALUES (:name, :parent_id, :sort_order, :created_time)");
    query.bindValue(":name", tag.name);
    database_sql::bindTagParent(query, QStringLiteral(":parent_id"), tag.parentId);
    query.bindValue(":sort_order", tag.sortOrder);
    query.bindValue(":created_time", tag.createdTime.toMSecsSinceEpoch());

    if (!query.exec())
    {
        qCritical() << "Failed to insert tag:" << query.lastError().text();
        return -1;
    }

    return database_sql::lastInsertId(db_, query);
}

bool SqlTagRepository::updateTag(const Tag& tag)
{
    QMutexLocker locker(&dbMutex_);
    if (!db_.transaction())
        return false;
    auto rollback = qScopeGuard([this] { db_.rollback(); });

    QSqlQuery query(db_);
    query.prepare("UPDATE tags SET name = :name, parent_id = :parent_id, sort_order = :sort_order WHERE id = :id");
    query.bindValue(":name", tag.name);
    database_sql::bindTagParent(query, QStringLiteral(":parent_id"), tag.parentId);
    query.bindValue(":sort_order", tag.sortOrder);
    query.bindValue(":id", tag.id);

    if (!query.exec())
    {
        qCritical() << "Failed to update tag:" << query.lastError().text();
        return false;
    }

    if (!matchedTag(db_, query, tag.id))
        return false;
    query.finish();
    if (!validParentChains(db_, {{tag.id, tag.parentId}}) || !db_.commit())
        return false;
    rollback.dismiss();
    return true;
}

bool SqlTagRepository::deleteTag(qint64 tagId)
{
    QMutexLocker locker(&dbMutex_);

    QSqlQuery query(db_);
    query.prepare("DELETE FROM tags WHERE id = :id");
    query.bindValue(":id", tagId);

    if (!query.exec())
    {
        qCritical() << "Failed to delete tag:" << query.lastError().text();
        return false;
    }

    return query.numRowsAffected() > 0;
}

bool SqlTagRepository::mergeTags(qint64 sourceTagId, qint64 targetTagId)
{
    if (sourceTagId == targetTagId)
    {
        return false;
    }

    QMutexLocker locker(&dbMutex_);
    if (!db_.transaction())
    {
        qCritical() << "Failed to start tag merge transaction:" << db_.lastError().text();
        return false;
    }

    const bool mysql = db_.driverName() != QStringLiteral("QSQLITE");
    {
        QSqlQuery validationQuery(db_);
        // Hold both parent rows until commit so a concurrent assignment to the source
        // cannot slip in between copying its assignments and deleting the source.
        QString validation = QStringLiteral("SELECT id FROM tags WHERE id IN (:source_id, :target_id) ORDER BY id");
        if (mysql)
            validation += QStringLiteral(" FOR UPDATE");
        validationQuery.prepare(validation);
        validationQuery.bindValue(QStringLiteral(":source_id"), sourceTagId);
        validationQuery.bindValue(QStringLiteral(":target_id"), targetTagId);
        if (!validationQuery.exec() || !validationQuery.next() || !validationQuery.next())
        {
            qCritical() << "Tag merge requires two existing tags:" << validationQuery.lastError().text();
            db_.rollback();
            return false;
        }
    }

    {
        QSqlQuery transferQuery(db_);
        const QString onDuplicate = mysql
            ? QStringLiteral(" ON DUPLICATE KEY UPDATE created_time = note_tags.created_time")
            : QStringLiteral(" ON CONFLICT(note_id, tag_id) DO NOTHING");
        transferQuery.prepare(QStringLiteral(
            "INSERT INTO note_tags(note_id, tag_id, created_time) "
            "SELECT src.note_id, :target_id, src.created_time FROM note_tags AS src "
            "WHERE src.tag_id = :source_id") + onDuplicate);
        transferQuery.bindValue(QStringLiteral(":source_id"), sourceTagId);
        transferQuery.bindValue(QStringLiteral(":target_id"), targetTagId);
        if (!transferQuery.exec())
        {
            qCritical() << "Failed to transfer tag assignments:" << transferQuery.lastError().text();
            db_.rollback();
            return false;
        }
    }

    {
        QSqlQuery deleteQuery(db_);
        deleteQuery.prepare(QStringLiteral("DELETE FROM tags WHERE id = :source_id"));
        deleteQuery.bindValue(QStringLiteral(":source_id"), sourceTagId);
        if (!deleteQuery.exec() || deleteQuery.numRowsAffected() != 1)
        {
            qCritical() << "Failed to delete merged tag:" << deleteQuery.lastError().text();
            db_.rollback();
            return false;
        }

        // A concurrent reparenting can make the target part of the deleted subtree.
        QSqlQuery targetQuery(db_);
        targetQuery.prepare(QStringLiteral("SELECT id FROM tags WHERE id = :target_id"));
        targetQuery.bindValue(QStringLiteral(":target_id"), targetTagId);
        if (!targetQuery.exec() || !targetQuery.next())
        {
            db_.rollback();
            return false;
        }
    }

    if (!db_.commit())
    {
        qCritical() << "Failed to commit tag merge:" << db_.lastError().text();
        db_.rollback();
        return false;
    }
    return true;
}

Tag SqlTagRepository::getTag(qint64 tagId)
{
    QMutexLocker locker(&dbMutex_);

    QSqlQuery query(db_);
    query.prepare("SELECT id, name, parent_id, sort_order, created_time FROM tags WHERE id = :id");
    query.bindValue(":id", tagId);

    if (!query.exec() || !query.next())
    {
        return Tag();
    }

    Tag tag;
    tag.id = query.value(0).toLongLong();
    tag.name = query.value(1).toString();
    tag.parentId = database_sql::tagParentId(query.value(2));
    tag.sortOrder = query.value(3).toInt();
    tag.createdTime = QDateTime::fromMSecsSinceEpoch(query.value(4).toLongLong());
    return tag;
}

QVector<Tag> SqlTagRepository::getAllTags()
{
    QMutexLocker locker(&dbMutex_);

    QSqlQuery query(db_);
    QString sql = "SELECT id, name, parent_id, sort_order, created_time FROM tags ORDER BY parent_id, sort_order, name";

    if (!query.exec(sql))
    {
        qCritical() << "Failed to get tags:" << query.lastError().text();
        return QVector<Tag>();
    }

    QVector<Tag> tags;
    while (query.next())
    {
        Tag tag;
        tag.id = query.value(0).toLongLong();
        tag.name = query.value(1).toString();
        tag.parentId = database_sql::tagParentId(query.value(2));
        tag.sortOrder = query.value(3).toInt();
        tag.createdTime = QDateTime::fromMSecsSinceEpoch(query.value(4).toLongLong());
        tags.append(tag);
    }

    return tags;
}

qint64 SqlTagRepository::getTagIdByName(const QString& name)
{
    QMutexLocker locker(&dbMutex_);

    QSqlQuery query(db_);
    query.prepare("SELECT id FROM tags WHERE name = :name");
    query.bindValue(":name", name);

    if (!query.exec())
    {
        qCritical() << "Failed to get tag by name:" << query.lastError().text();
        return -1;
    }

    if (query.next())
    {
        return query.value(0).toLongLong();
    }

    return -1;
}

bool SqlTagRepository::updateTagOrder(qint64 tagId, qint64 parentId, int sortOrder)
{
    return reorderTags({TagOrderUpdate{tagId, parentId, sortOrder}});
}

bool SqlTagRepository::reorderTags(const QVector<TagOrderUpdate>& updates)
{
    QMutexLocker locker(&dbMutex_);
    if (updates.isEmpty())
    {
        return true;
    }

    if (!db_.transaction())
    {
        qCritical() << "Failed to start tag reorder transaction:" << db_.lastError().text();
        return false;
    }

    auto rollback = qScopeGuard([this] { db_.rollback(); });
    QHash<qint64, qint64> changed;
    QSqlQuery query(db_);
    query.prepare("UPDATE tags SET parent_id = :parent_id, sort_order = :sort_order WHERE id = :id");
    for (const TagOrderUpdate& update : updates)
    {
        database_sql::bindTagParent(query, QStringLiteral(":parent_id"), update.parentId);
        query.bindValue(QStringLiteral(":sort_order"), update.sortOrder);
        query.bindValue(QStringLiteral(":id"), update.tagId);
        if (!query.exec() || !matchedTag(db_, query, update.tagId))
        {
            qCritical() << "Failed to update tag order for" << update.tagId << query.lastError().text();
            return false;
        }
        query.finish();
        changed.insert(update.tagId, update.parentId);
    }

    if (!validParentChains(db_, changed))
        return false;
    if (!db_.commit())
    {
        qCritical() << "Failed to commit tag reorder transaction:" << db_.lastError().text();
        return false;
    }
    rollback.dismiss();
    return true;
}

QVector<Tag> SqlTagRepository::getTagsByParent(qint64 parentId)
{
    QMutexLocker locker(&dbMutex_);

    QSqlQuery query(db_);
    const QString parentPredicate = parentId < 0
                                        ? QStringLiteral("parent_id IS NULL")
                                        : QStringLiteral("parent_id = :parent_id");
    QString sql = QStringLiteral("SELECT id, name, parent_id, sort_order, created_time FROM tags WHERE %1 ORDER BY sort_order, name")
                      .arg(parentPredicate);
    query.prepare(sql);
    if (parentId >= 0)
    {
        query.bindValue(QStringLiteral(":parent_id"), parentId);
    }

    if (!query.exec())
    {
        qCritical() << "Failed to get tags by parent:" << query.lastError().text();
        return QVector<Tag>();
    }

    QVector<Tag> tags;
    while (query.next())
    {
        Tag tag;
        tag.id = query.value(0).toLongLong();
        tag.name = query.value(1).toString();
        tag.parentId = database_sql::tagParentId(query.value(2));
        tag.sortOrder = query.value(3).toInt();
        tag.createdTime = QDateTime::fromMSecsSinceEpoch(query.value(4).toLongLong());
        tags.append(tag);
    }

    return tags;
}
