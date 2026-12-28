#ifndef MYBASE_SQL_REVISION_REPOSITORY_H
#define MYBASE_SQL_REVISION_REPOSITORY_H

#include <QSqlDatabase>
#include <QMutex>
#include "sqlrepositories.h"
#include "revisionrepository.h"

class SqlRevisionRepository final : private SqlRepositoryAdapterBase,
                                       public IRevisionRepository
{
public:
    SqlRevisionRepository(QSqlDatabase& database, QMutex& mutex)
        : SqlRepositoryAdapterBase(database, mutex)
    {
    }

    QVector<NoteRevision> revisions(qint64 noteId) const override;
};

#endif // MYBASE_SQL_REVISION_REPOSITORY_H
