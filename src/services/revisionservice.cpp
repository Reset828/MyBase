#include "revisionservice.h"

#include "revisionrepository.h"

RevisionService::RevisionService(IRevisionRepository& repository) : repository_(repository)
{
}

QVector<NoteRevision> RevisionService::revisions(qint64 noteId) const
{
    if (noteId <= 0)
        return {};
    return repository_.revisions(noteId);
}
