#ifndef BOOKMARKCONTROLLER_H
#define BOOKMARKCONTROLLER_H

#include <QObject>
#include <QString>
#include <functional>

class QMenu;
class NoteEditor;
class BookmarkService;
class NoteManager;

// 书签交互：添加、定位、重命名与删除，通过当前编辑器和打开笔记的回调完成跳转。
class BookmarkController final : public QObject
{
    Q_OBJECT
public:
    using CurrentEditorFn = std::function<NoteEditor*()>;
    using IsEncryptedOpenFn = std::function<bool(qint64)>;
    using OpenNoteFn = std::function<NoteEditor*(qint64)>;
    using StatusMessageFn = std::function<void(const QString&, int)>;

    BookmarkController(BookmarkService& service, NoteManager& notes, QWidget* dialogParent,
                       CurrentEditorFn currentEditor, IsEncryptedOpenFn isEncryptedOpen,
                       OpenNoteFn openNote, StatusMessageFn statusMessage,
                       QObject* parent = nullptr);

    void attachMenu(QMenu* toolsMenu);

private slots:
    void addBookmark();
    void showBookmarkList();

private:
    BookmarkService& service_;
    NoteManager& notes_;
    QWidget* dialogParent_;
    CurrentEditorFn currentEditor_;
    IsEncryptedOpenFn isEncryptedOpen_;
    OpenNoteFn openNote_;
    StatusMessageFn statusMessage_;
};

#endif // BOOKMARKCONTROLLER_H
