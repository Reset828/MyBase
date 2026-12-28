#ifndef NOTEMANAGER_H
#define NOTEMANAGER_H

#include <QObject>
#include "note.h"
#include "noteentry.h"
#include "repositories.h"

class INoteTagRepository;

class NoteManager : public QObject
{
    Q_OBJECT

public:
    explicit NoteManager(INoteRepository& noteRepository, INoteTagRepository* noteTagRepository = nullptr,
                         QObject* parent = nullptr);

    // 列表查询入口：集中过滤已删除和加密笔记并汇总标签。
    QVector<NoteListItem> noteListItems();
    // 标题补全和内部链接仅需普通笔记的 ID、标题。
    QVector<NoteListItem> noteTitles();

    qint64 createNote(const QString& title, const QString& content);
    bool updateNote(qint64 noteId, const QString& title, const QString& content, qint64 expectedRevision = 0);
    bool updateNote(Note original, const QString& title, const QString& content);
    bool deleteNote(qint64 noteId);
    Note getNote(qint64 noteId);
    QVector<Note> getAllNotes(bool includeDeleted = false);

    bool moveToTrash(qint64 noteId);
    bool restoreFromTrash(qint64 noteId);
    bool permanentlyDelete(qint64 noteId);
    QVector<Note> getTrashNotes();
    int cleanupTrash(int daysThreshold = 30);

    bool encryptNote(qint64 noteId, const QString& password);
    bool decryptNote(qint64 noteId, const QString& password);
    bool isNoteEncrypted(qint64 noteId);
    QByteArray decryptNoteContent(qint64 noteId, const QString& password);
    QVector<Note> getEncryptedNotes();

signals:
    void noteCreated(qint64 noteId);
    void noteUpdated(qint64 noteId);
    void noteDeleted(qint64 noteId);
    void noteListChanged();
    void noteMovedToTrash(qint64 noteId);
    void noteRestoredFromTrash(qint64 noteId);
    void noteEncrypted(qint64 noteId);
    void noteDecrypted(qint64 noteId);

private:
    QVector<NoteListItem> visibleNotes(NoteListFields fields);
    INoteRepository& noteRepository_;
    INoteTagRepository* noteTagRepository_ = nullptr;
};

#endif // NOTEMANAGER_H
