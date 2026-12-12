#ifndef REVISIONSERVICE_H
#define REVISIONSERVICE_H

#include <QVector>

class IRevisionRepository;
struct NoteRevision;

// 历史版本业务规则：读取笔记修订记录。
class RevisionService final
{
public:
    explicit RevisionService(IRevisionRepository& repository);

    QVector<NoteRevision> revisions(qint64 noteId) const;

private:
    IRevisionRepository& repository_;
};

#endif // REVISIONSERVICE_H
