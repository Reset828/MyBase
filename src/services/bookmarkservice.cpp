#include "bookmarkservice.h"

#include "bookmarkrepository.h"

BookmarkService::BookmarkService(IBookmarkRepository& repository) : repository_(repository)
{
}

bool BookmarkService::addBookmark(qint64 noteId, const QString& label, int position,
                                  const QString& anchor, const QString& fingerprint)
{
    return repository_.addBookmark(noteId, label, position, anchor, fingerprint);
}

bool BookmarkService::renameBookmark(qint64 bookmarkId, const QString& label)
{
    return repository_.renameBookmark(bookmarkId, label);
}

bool BookmarkService::removeBookmark(qint64 bookmarkId)
{
    return repository_.removeBookmark(bookmarkId);
}

QVector<NoteBookmark> BookmarkService::bookmarks(qint64 noteId) const
{
    return repository_.bookmarks(noteId);
}

QVector<NoteBookmark> BookmarkService::allBookmarks() const
{
    return repository_.allBookmarks();
}

int BookmarkService::resolvePosition(const NoteBookmark& bookmark, const QString& content) const
{
    if (!bookmark.anchor.isEmpty())
    {
        const int anchoredPosition = content.indexOf(bookmark.anchor);
        if (anchoredPosition >= 0)
            return anchoredPosition;
    }
    return bookmark.position;
}
