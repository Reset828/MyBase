#ifndef BOOKMARKSERVICE_H
#define BOOKMARKSERVICE_H

#include <QString>
#include <QVector>

class IBookmarkRepository;
struct NoteBookmark;

// 书签业务规则：读写书签记录并集中处理定位规则。
class BookmarkService final
{
public:
    explicit BookmarkService(IBookmarkRepository& repository);

    bool addBookmark(qint64 noteId, const QString& label, int position,
                     const QString& anchor = QString(), const QString& fingerprint = QString());
    bool renameBookmark(qint64 bookmarkId, const QString& label);
    bool removeBookmark(qint64 bookmarkId);
    QVector<NoteBookmark> bookmarks(qint64 noteId) const;
    QVector<NoteBookmark> allBookmarks() const;

    // 定位规则：优先按锚文本在当前内容中定位，找不到时回退到记录的位置。
    int resolvePosition(const NoteBookmark& bookmark, const QString& content) const;

private:
    IBookmarkRepository& repository_;
};

#endif // BOOKMARKSERVICE_H
