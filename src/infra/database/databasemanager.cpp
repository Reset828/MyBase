#include "databasemanager.h"
#include "mysqlsearchrepository.h"

DatabaseManager::DatabaseManager(const QString& connectionName)
    : connectionName_(connectionName),
      noteRepository_(db_, dbMutex_),
      tagRepository_(db_, dbMutex_),
      noteTagRepository_(db_, dbMutex_),
      templateRepository_(db_, dbMutex_),
      bookmarkRepository_(db_, dbMutex_),
      revisionRepository_(db_, dbMutex_),
      workOrderRepository_(db_, dbMutex_)
{
}

DatabaseManager::~DatabaseManager()
{
    if (db_.connectionName() != connectionName_)
        return;
    db_.close();
    db_ = QSqlDatabase();
    QSqlDatabase::removeDatabase(connectionName_);
}

bool DatabaseManager::initializeMySql(const MySqlSettings& settings, QString& error)
{
    if (initialized_)
    {
        error = QStringLiteral("当前工作区已经打开。");
        return false;
    }
    QString id;
    int tokenSize = 0;
    if (!settings.open(db_, connectionName_, error, &id, &tokenSize))
        return false;
    mysql_ = settings;
    mysql_.workspaceId = id;
    mysql_.indexedTokenSize = tokenSize;
    searchRepository_ = std::make_unique<MySqlSearchRepository>(mysql_);
    initialized_ = true;
    return true;
}

qint64 DatabaseManager::insertNote(const Note& note)
{
    return noteRepository_.insertNote(note);
}

bool DatabaseManager::updateNote(const Note& note)
{
    return noteRepository_.updateNote(note);
}

bool DatabaseManager::softDeleteNote(qint64 noteId)
{
    return noteRepository_.softDeleteNote(noteId);
}

bool DatabaseManager::permanentlyDeleteNote(qint64 noteId)
{
    return noteRepository_.permanentlyDeleteNote(noteId);
}

bool DatabaseManager::cleanupTrash(int daysThreshold)
{
    return noteRepository_.cleanupTrash(daysThreshold);
}

Note DatabaseManager::getNote(qint64 noteId)
{
    return noteRepository_.getNote(noteId);
}

QVector<Note> DatabaseManager::getAllNotes(bool includeDeleted)
{
    return noteRepository_.getAllNotes(includeDeleted);
}

QVector<Note> DatabaseManager::getEncryptedNotes()
{
    return noteRepository_.getEncryptedNotes();
}

QVector<Note> DatabaseManager::getTrashNotes()
{
    return noteRepository_.getTrashNotes();
}

qint64 DatabaseManager::insertTag(const Tag& tag)
{
    return tagRepository_.insertTag(tag);
}

bool DatabaseManager::updateTag(const Tag& tag)
{
    return tagRepository_.updateTag(tag);
}

bool DatabaseManager::deleteTag(qint64 tagId)
{
    return tagRepository_.deleteTag(tagId);
}

bool DatabaseManager::mergeTags(qint64 sourceTagId, qint64 targetTagId)
{
    return tagRepository_.mergeTags(sourceTagId, targetTagId);
}

Tag DatabaseManager::getTag(qint64 tagId)
{
    return tagRepository_.getTag(tagId);
}

QVector<Tag> DatabaseManager::getAllTags()
{
    return tagRepository_.getAllTags();
}

qint64 DatabaseManager::getTagIdByName(const QString& name)
{
    return tagRepository_.getTagIdByName(name);
}

bool DatabaseManager::updateTagOrder(qint64 tagId, qint64 parentId, int sortOrder)
{
    return tagRepository_.updateTagOrder(tagId, parentId, sortOrder);
}

bool DatabaseManager::reorderTags(const QVector<TagOrderUpdate>& updates)
{
    return tagRepository_.reorderTags(updates);
}

QVector<Tag> DatabaseManager::getTagsByParent(qint64 parentId)
{
    return tagRepository_.getTagsByParent(parentId);
}

bool DatabaseManager::addNoteTag(qint64 noteId, qint64 tagId)
{
    return noteTagRepository_.addNoteTag(noteId, tagId);
}

bool DatabaseManager::removeNoteTag(qint64 noteId, qint64 tagId)
{
    return noteTagRepository_.removeNoteTag(noteId, tagId);
}

QVector<qint64> DatabaseManager::getNoteTagIds(qint64 noteId)
{
    return noteTagRepository_.getNoteTagIds(noteId);
}

QVector<qint64> DatabaseManager::getTagNoteIds(qint64 tagId)
{
    return noteTagRepository_.getTagNoteIds(tagId);
}

QVector<Tag> DatabaseManager::getTagsForNote(qint64 noteId)
{
    return noteTagRepository_.getTagsForNote(noteId);
}

SearchOutcome DatabaseManager::query(const QString& keywords, const QSet<qint64>& tagIds,
                                     TagMatchMode mode, int contextLength)
{
    if (!searchRepository_)
        return {{}, QStringLiteral("尚未连接工作区。")};
    return searchRepository_->query(keywords, tagIds, mode, contextLength);
}

QVector<SearchResult> DatabaseManager::searchNotes(const QString& keywords, int snippetContextLength)
{
    return query(keywords, {}, TagMatchMode::And, snippetContextLength).items;
}

QVector<SearchResult> DatabaseManager::searchNotesByTags(const QString& keywords,
                                                         const QSet<qint64>& tagIds,
                                                         TagMatchMode matchMode,
                                                         int snippetContextLength)
{
    return query(keywords, tagIds, matchMode, snippetContextLength).items;
}
