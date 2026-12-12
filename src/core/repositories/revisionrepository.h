#ifndef MYBASE_REVISION_REPOSITORY_H
#define MYBASE_REVISION_REPOSITORY_H

#include <QVector>
#include "revision.h"

class IRevisionRepository
{
public:
    virtual ~IRevisionRepository() = default;

    virtual QVector<NoteRevision> revisions(qint64 noteId) const = 0;
};

#endif // MYBASE_REVISION_REPOSITORY_H
