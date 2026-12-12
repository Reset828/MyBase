#include "bookmarkcontroller.h"

#include "bookmarkservice.h"
#include "bookmark.h"
#include "notemanager.h"
#include "noteeditor.h"

#include <QCryptographicHash>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>

BookmarkController::BookmarkController(BookmarkService& service, NoteManager& notes, QWidget* dialogParent,
                                       CurrentEditorFn currentEditor, IsEncryptedOpenFn isEncryptedOpen,
                                       OpenNoteFn openNote, StatusMessageFn statusMessage,
                                       QObject* parent)
    : QObject(parent),
      service_(service),
      notes_(notes),
      dialogParent_(dialogParent),
      currentEditor_(std::move(currentEditor)),
      isEncryptedOpen_(std::move(isEncryptedOpen)),
      openNote_(std::move(openNote)),
      statusMessage_(std::move(statusMessage))
{
}

void BookmarkController::attachMenu(QMenu* toolsMenu)
{
    QAction* bookmarkAdd = toolsMenu->addAction(QStringLiteral("添加书签"));
    QAction* bookmarkList = toolsMenu->addAction(QStringLiteral("书签列表 / 删除书签"));
    connect(bookmarkAdd, &QAction::triggered, this, &BookmarkController::addBookmark);
    connect(bookmarkList, &QAction::triggered, this, &BookmarkController::showBookmarkList);
}

void BookmarkController::addBookmark()
{
    NoteEditor* editor = currentEditor_ ? currentEditor_() : nullptr;
    if (!editor || (isEncryptedOpen_ && isEncryptedOpen_(editor->currentNoteId())))
        return;
    bool ok = false;
    const QString label = QInputDialog::getText(dialogParent_, QStringLiteral("添加书签"), QStringLiteral("书签名称"), QLineEdit::Normal, QString(), &ok);
    if (!ok || label.trimmed().isEmpty())
        return;
    const QString markdown = editor->content();
    const int position = qBound(0, editor->cursorPosition(), markdown.size());
    const int lineStart = markdown.lastIndexOf(QLatin1Char('\n'), qMax(0, position - 1)) + 1;
    int lineEnd = markdown.indexOf(QLatin1Char('\n'), position);
    if (lineEnd < 0)
        lineEnd = markdown.size();
    const QString anchor = markdown.mid(lineStart, lineEnd - lineStart).trimmed();
    const QString fingerprint = QString::fromLatin1(QCryptographicHash::hash(anchor.toUtf8(), QCryptographicHash::Sha256).toHex());
    if (service_.addBookmark(editor->currentNoteId(), label, position, anchor, fingerprint) && statusMessage_)
        statusMessage_(QStringLiteral("书签已保存"), 0);
}

void BookmarkController::showBookmarkList()
{
    const auto items = service_.allBookmarks();
    QStringList labels;
    QVector<NoteBookmark> visibleBookmarks;
    for (const auto& item : items)
    {
        const Note note = notes_.getNote(item.noteId);
        if (note.id > 0 && !note.isEncrypted && !note.isDeleted)
        {
            visibleBookmarks.append(item);
            labels << QStringLiteral("%1 — %2").arg(note.title, item.label);
        }
    }
    if (labels.isEmpty())
    {
        QMessageBox::information(dialogParent_, QStringLiteral("书签"), QStringLiteral("没有可用书签"));
        return;
    }
    bool ok = false;
    const QString selected = QInputDialog::getItem(dialogParent_, QStringLiteral("跨笔记书签"), QStringLiteral("选择书签"), labels, 0, false, &ok);
    if (!ok)
        return;
    const int row = labels.indexOf(selected);
    if (row < 0 || row >= visibleBookmarks.size())
        return;
    const NoteBookmark bookmark = visibleBookmarks.at(row);
    NoteEditor* target = openNote_ ? openNote_(bookmark.noteId) : nullptr;
    if (!target)
        return;
    target->scrollToPosition(service_.resolvePosition(bookmark, target->content()));
    const QStringList operations{QStringLiteral("完成"), QStringLiteral("重命名"), QStringLiteral("删除")};
    const QString operation = QInputDialog::getItem(dialogParent_, QStringLiteral("书签"), QStringLiteral("操作"), operations, 0, false, &ok);
    if (!ok || operation == QStringLiteral("完成"))
        return;
    if (operation == QStringLiteral("删除"))
    {
        service_.removeBookmark(bookmark.id);
    }
    else
    {
        const QString newLabel = QInputDialog::getText(dialogParent_, QStringLiteral("重命名书签"), QStringLiteral("名称"), QLineEdit::Normal, bookmark.label, &ok);
        if (ok && !newLabel.trimmed().isEmpty())
            service_.renameBookmark(bookmark.id, newLabel);
    }
}
