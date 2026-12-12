#ifndef MYBASE_SQLITE_BOOKMARK_REPOSITORY_H
#define MYBASE_SQLITE_BOOKMARK_REPOSITORY_H

#include <QSqlDatabase>
#include <QMutex>
#include "sqliterepositories.h"
#include "bookmarkrepository.h"

class SqliteBookmarkRepository final : private SqliteRepositoryAdapterBase,
                                       public IBookmarkRepository
{
public:
    SqliteBookmarkRepository(QSqlDatabase& database, QMutex& mutex)
        : SqliteRepositoryAdapterBase(database, mutex)
    {
    }

    bool addBookmark(qint64 noteId, const QString& label, int position,
                     const QString& anchor = QString(), const QString& fingerprint = QString()) override;
    bool renameBookmark(qint64 bookmarkId, const QString& label) override;
    bool updateBookmarkPosition(qint64 bookmarkId, int position, const QString& anchor,
                                const QString& fingerprint) override;
    QVector<NoteBookmark> bookmarks(qint64 noteId) const override;
    QVector<NoteBookmark> allBookmarks() const override;
    bool removeBookmark(qint64 bookmarkId) override;
};

#endif // MYBASE_SQLITE_BOOKMARK_REPOSITORY_H
