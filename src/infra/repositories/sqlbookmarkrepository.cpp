#include "sqlbookmarkrepository.h"

#include <QDateTime>
#include <QSqlQuery>
#include <QVariant>

bool SqlBookmarkRepository::addBookmark(qint64 noteId, const QString& label, int position,
                                           const QString& anchor, const QString& fingerprint)
{
    QSqlQuery query(db_);
    query.prepare(QStringLiteral("INSERT INTO bookmarks(note_id,label,`position`,anchor,content_fingerprint,created_time) "
                                 "VALUES(:note,COALESCE(:label,''),:position,COALESCE(:anchor,''),COALESCE(:fingerprint,''),:time)"));
    query.bindValue(QStringLiteral(":note"), noteId);
    query.bindValue(QStringLiteral(":label"), label);
    query.bindValue(QStringLiteral(":position"), qMax(0, position));
    query.bindValue(QStringLiteral(":anchor"), anchor);
    query.bindValue(QStringLiteral(":fingerprint"), fingerprint);
    query.bindValue(QStringLiteral(":time"), QDateTime::currentMSecsSinceEpoch());
    return query.exec();
}

QVector<NoteBookmark> SqlBookmarkRepository::bookmarks(qint64 noteId) const
{
    QVector<NoteBookmark> result;
    QSqlQuery query(db_);
    query.prepare(QStringLiteral("SELECT id,label,`position`,anchor,content_fingerprint,created_time FROM bookmarks WHERE note_id=:id ORDER BY created_time"));
    query.bindValue(QStringLiteral(":id"), noteId);
    if (!query.exec())
        return result;
    while (query.next())
    {
        NoteBookmark bookmark;
        bookmark.id = query.value(0).toLongLong();
        bookmark.noteId = noteId;
        bookmark.label = query.value(1).toString();
        bookmark.position = query.value(2).toInt();
        bookmark.anchor = query.value(3).toString();
        bookmark.contentFingerprint = query.value(4).toString();
        bookmark.createdTime = query.value(5).toLongLong();
        result.append(bookmark);
    }
    return result;
}

QVector<NoteBookmark> SqlBookmarkRepository::allBookmarks() const
{
    QVector<NoteBookmark> result;
    QSqlQuery query(db_);
    if (!query.exec(QStringLiteral("SELECT id,note_id,label,`position`,anchor,content_fingerprint,created_time FROM bookmarks ORDER BY created_time DESC")))
        return result;
    while (query.next())
    {
        NoteBookmark bookmark;
        bookmark.id = query.value(0).toLongLong();
        bookmark.noteId = query.value(1).toLongLong();
        bookmark.label = query.value(2).toString();
        bookmark.position = query.value(3).toInt();
        bookmark.anchor = query.value(4).toString();
        bookmark.contentFingerprint = query.value(5).toString();
        bookmark.createdTime = query.value(6).toLongLong();
        result.append(bookmark);
    }
    return result;
}

bool SqlBookmarkRepository::renameBookmark(qint64 bookmarkId, const QString& label)
{
    QSqlQuery query(db_);
    query.prepare(QStringLiteral("UPDATE bookmarks SET label=COALESCE(:label,'') WHERE id=:id"));
    query.bindValue(QStringLiteral(":label"), label.trimmed());
    query.bindValue(QStringLiteral(":id"), bookmarkId);
    return query.exec() && query.numRowsAffected() > 0;
}

bool SqlBookmarkRepository::updateBookmarkPosition(qint64 bookmarkId, int position, const QString& anchor,
                                                      const QString& fingerprint)
{
    QSqlQuery query(db_);
    query.prepare(QStringLiteral("UPDATE bookmarks SET `position`=:position,anchor=COALESCE(:anchor,''),"
                                 "content_fingerprint=COALESCE(:fingerprint,'') WHERE id=:id"));
    query.bindValue(QStringLiteral(":position"), qMax(0, position));
    query.bindValue(QStringLiteral(":anchor"), anchor);
    query.bindValue(QStringLiteral(":fingerprint"), fingerprint);
    query.bindValue(QStringLiteral(":id"), bookmarkId);
    return query.exec() && query.numRowsAffected() > 0;
}

bool SqlBookmarkRepository::removeBookmark(qint64 bookmarkId)
{
    QSqlQuery query(db_);
    query.prepare(QStringLiteral("DELETE FROM bookmarks WHERE id=:id"));
    query.bindValue(QStringLiteral(":id"), bookmarkId);
    return query.exec() && query.numRowsAffected() > 0;
}
