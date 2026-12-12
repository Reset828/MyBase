#ifndef MYBASE_BOOKMARK_REPOSITORY_H
#define MYBASE_BOOKMARK_REPOSITORY_H

#include <QString>
#include <QVector>
#include "bookmark.h"

class IBookmarkRepository
{
public:
    virtual ~IBookmarkRepository() = default;

    virtual bool addBookmark(qint64 noteId, const QString& label, int position,
                             const QString& anchor = QString(), const QString& fingerprint = QString()) = 0;
    virtual bool renameBookmark(qint64 bookmarkId, const QString& label) = 0;
    virtual bool updateBookmarkPosition(qint64 bookmarkId, int position, const QString& anchor,
                                        const QString& fingerprint) = 0;
    virtual QVector<NoteBookmark> bookmarks(qint64 noteId) const = 0;
    virtual QVector<NoteBookmark> allBookmarks() const = 0;
    virtual bool removeBookmark(qint64 bookmarkId) = 0;
};

#endif // MYBASE_BOOKMARK_REPOSITORY_H
