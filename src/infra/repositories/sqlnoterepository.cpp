#include "sqlrepositories.h"
#include "databasesqlhelpers.h"

#include <QMutexLocker>
#include <QSqlError>
#include <QSqlQuery>

namespace
{
bool sharedDatabase(const QSqlDatabase& database)
{
    return database.driverName() != QStringLiteral("QSQLITE");
}

QString selectNotes(const QSqlDatabase& database)
{
    const auto version = sharedDatabase(database) ? QStringLiteral("revision") : QStringLiteral("0 AS revision");
    return QStringLiteral("SELECT id, title, content, created_time, modified_time, is_deleted, "
                          "deleted_time, is_encrypted, encryption_iv, %1 FROM notes ").arg(version);
}

Note readNote(const QSqlQuery& query)
{
    Note note;
    note.id = query.value(0).toLongLong();
    note.title = query.value(1).toString();
    note.content = query.value(2).toString();
    note.createdTime = QDateTime::fromMSecsSinceEpoch(query.value(3).toLongLong());
    note.modifiedTime = QDateTime::fromMSecsSinceEpoch(query.value(4).toLongLong());
    note.isDeleted = query.value(5).toBool();
    note.deletedTime = QDateTime::fromMSecsSinceEpoch(query.value(6).toLongLong());
    note.isEncrypted = query.value(7).toBool();
    note.encryptionIv = query.value(8).toString();
    note.revision = query.value(9).toLongLong();
    return note;
}

QVector<Note> fetchNotes(QSqlDatabase& database, const QString& condition)
{
    QSqlQuery query(database);
    if (!query.exec(selectNotes(database) + condition))
    {
        qCritical() << "Failed to read notes:" << query.lastError().text();
        return {};
    }
    QVector<Note> notes;
    while (query.next())
        notes.append(readNote(query));
    return notes;
}

void bindNote(QSqlQuery& query, const Note& note)
{
    query.bindValue(QStringLiteral(":title"), note.title.isNull() ? QStringLiteral("") : note.title);
    query.bindValue(QStringLiteral(":content"), note.content.isNull() ? QStringLiteral("") : note.content);
    query.bindValue(QStringLiteral(":modified_time"), note.modifiedTime.toMSecsSinceEpoch());
    query.bindValue(QStringLiteral(":is_deleted"), note.isDeleted ? 1 : 0);
    query.bindValue(QStringLiteral(":deleted_time"), note.deletedTime.isValid() ? note.deletedTime.toMSecsSinceEpoch() : 0);
    query.bindValue(QStringLiteral(":is_encrypted"), note.isEncrypted ? 1 : 0);
    query.bindValue(QStringLiteral(":encryption_iv"), note.encryptionIv.isNull() ? QStringLiteral("") : note.encryptionIv);
}
} // namespace

qint64 SqlNoteRepository::insertNote(const Note& note)
{
    QMutexLocker locker(&dbMutex_);
    QSqlQuery query(db_);
    query.prepare(QStringLiteral(
        "INSERT INTO notes (title, content, created_time, modified_time, is_deleted, deleted_time, is_encrypted, encryption_iv) "
        "VALUES (:title, :content, :created_time, :modified_time, :is_deleted, :deleted_time, :is_encrypted, :encryption_iv)"));
    query.bindValue(QStringLiteral(":created_time"), note.createdTime.toMSecsSinceEpoch());
    bindNote(query, note);
    if (!query.exec())
    {
        qCritical() << "Failed to insert note:" << query.lastError().text();
        return -1;
    }
    return database_sql::lastInsertId(db_, query);
}

bool SqlNoteRepository::updateNote(const Note& note)
{
    QMutexLocker locker(&dbMutex_);
    const bool shared = sharedDatabase(db_);
    if (shared && note.revision <= 0)
        return false;

    QString sql = QStringLiteral(
        "UPDATE notes SET title = :title, content = :content, modified_time = :modified_time, "
        "is_deleted = :is_deleted, deleted_time = :deleted_time, is_encrypted = :is_encrypted, "
        "encryption_iv = :encryption_iv WHERE id = :id");
    // The MySQL trigger advances the token even for metadata-only changes.
    if (shared)
        sql += QStringLiteral(" AND revision = :revision");
    QSqlQuery query(db_);
    query.prepare(sql);
    bindNote(query, note);
    query.bindValue(QStringLiteral(":id"), note.id);
    if (shared)
        query.bindValue(QStringLiteral(":revision"), note.revision);
    if (!query.exec())
    {
        qCritical() << "Failed to update note:" << query.lastError().text();
        return false;
    }
    return query.numRowsAffected() == 1;
}

bool SqlNoteRepository::softDeleteNote(qint64 noteId)
{
    if (sharedDatabase(db_))
    {
        Note note = getNote(noteId);
        if (note.id <= 0 || note.isDeleted)
            return false;
        note.isDeleted = true;
        note.modifiedTime = note.deletedTime = QDateTime::currentDateTime();
        return updateNote(note);
    }
    QMutexLocker locker(&dbMutex_);
    QSqlQuery query(db_);
    query.prepare(QStringLiteral("UPDATE notes SET is_deleted = 1, deleted_time = :deleted_time, "
                                 "modified_time = :modified_time WHERE id = :id"));
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    query.bindValue(QStringLiteral(":deleted_time"), now);
    query.bindValue(QStringLiteral(":modified_time"), now);
    query.bindValue(QStringLiteral(":id"), noteId);
    if (!query.exec())
    {
        qCritical() << "Failed to soft delete note:" << query.lastError().text();
        return false;
    }
    return query.numRowsAffected() == 1;
}

bool SqlNoteRepository::permanentlyDeleteNote(qint64 noteId)
{
    QMutexLocker locker(&dbMutex_);
    QSqlQuery query(db_);
    // A different client may have already restored this item.
    query.prepare(sharedDatabase(db_) ? QStringLiteral("DELETE FROM notes WHERE id = :id AND is_deleted = 1")
                                      : QStringLiteral("DELETE FROM notes WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), noteId);
    if (!query.exec())
    {
        qCritical() << "Failed to permanently delete note:" << query.lastError().text();
        return false;
    }
    return query.numRowsAffected() == 1;
}

bool SqlNoteRepository::cleanupTrash(int daysThreshold)
{
    QMutexLocker locker(&dbMutex_);

    qint64 thresholdTime = QDateTime::currentMSecsSinceEpoch() - (qint64(daysThreshold) * 24 * 60 * 60 * 1000);

    QSqlQuery query(db_);
    query.prepare("DELETE FROM notes WHERE is_deleted = 1 AND deleted_time < :threshold");
    query.bindValue(":threshold", thresholdTime);

    if (!query.exec())
    {
        qCritical() << "Failed to cleanup trash:" << query.lastError().text();
        return false;
    }

    return true;
}

QVector<Note> SqlNoteRepository::getTrashNotes()
{
    QMutexLocker locker(&dbMutex_);
    return fetchNotes(db_, QStringLiteral("WHERE is_deleted = 1 ORDER BY deleted_time DESC"));
}

Note SqlNoteRepository::getNote(qint64 noteId)
{
    QMutexLocker locker(&dbMutex_);
    QSqlQuery query(db_);
    query.prepare(selectNotes(db_) + QStringLiteral("WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), noteId);
    if (!query.exec() || !query.next())
        return {};
    return readNote(query);
}

QVector<Note> SqlNoteRepository::getAllNotes(bool includeDeleted)
{
    QMutexLocker locker(&dbMutex_);
    QString condition = QStringLiteral("WHERE is_encrypted = 0 ");
    if (!includeDeleted)
        condition += QStringLiteral("AND is_deleted = 0 ");
    return fetchNotes(db_, condition + QStringLiteral("ORDER BY created_time ASC"));
}

std::optional<QVector<NoteListItem>> SqlNoteRepository::getVisibleNoteList(NoteListFields fields)
{
    const bool withTime = fields != NoteListFields::Titles;
    const bool withTags = fields == NoteListFields::MetadataWithTags;
    QString sql = QStringLiteral("SELECT n.id, n.title");
    if (withTime)
        sql += QStringLiteral(", n.modified_time");
    if (withTags)
        sql += QStringLiteral(", t.name");
    sql += QStringLiteral(" FROM notes n");
    if (withTags)
        sql += QStringLiteral(" LEFT JOIN note_tags nt ON nt.note_id = n.id"
                              " LEFT JOIN tags t ON t.id = nt.tag_id");
    sql += QStringLiteral(" WHERE n.is_deleted = 0 AND n.is_encrypted = 0"
                          " ORDER BY n.created_time, n.id");
    if (withTags)
        sql += QStringLiteral(", t.name");

    QMutexLocker locker(&dbMutex_);
    QSqlQuery query(db_);
    query.setForwardOnly(true);
    if (!query.exec(sql))
    {
        qCritical() << "Failed to read the note list:" << query.lastError().text();
        return QVector<NoteListItem>{};
    }

    // Adjacent rows belong to the same note. Preserve untagged notes and
    // arbitrary tag text without a delimiter or a GROUP_CONCAT length limit.
    QVector<NoteListItem> items;
    while (query.next())
    {
        const qint64 id = query.value(0).toLongLong();
        if (items.isEmpty() || items.constLast().id != id)
        {
            NoteListItem item;
            item.id = id;
            item.title = query.value(1).toString();
            if (withTime)
                item.modifiedTime = QDateTime::fromMSecsSinceEpoch(query.value(2).toLongLong());
            items.append(item);
        }
        if (withTags)
        {
            const QVariant tag = query.value(3);
            if (!tag.isNull())
                items.last().tags.append(tag.toString());
        }
    }
    if (query.lastError().isValid())
    {
        qCritical() << "Failed to finish reading the note list:" << query.lastError().text();
        return QVector<NoteListItem>{};
    }
    return items;
}

QVector<Note> SqlNoteRepository::getEncryptedNotes()
{
    QMutexLocker locker(&dbMutex_);
    return fetchNotes(db_, QStringLiteral("WHERE is_encrypted = 1 AND is_deleted = 0 ORDER BY created_time ASC"));
}
