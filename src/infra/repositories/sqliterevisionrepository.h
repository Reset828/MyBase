#ifndef MYBASE_SQLITE_REVISION_REPOSITORY_H
#define MYBASE_SQLITE_REVISION_REPOSITORY_H

#include <QSqlDatabase>
#include <QMutex>
#include "sqliterepositories.h"
#include "revisionrepository.h"

class SqliteRevisionRepository final : private SqliteRepositoryAdapterBase,
                                       public IRevisionRepository
{
public:
    SqliteRevisionRepository(QSqlDatabase& database, QMutex& mutex)
        : SqliteRepositoryAdapterBase(database, mutex)
    {
    }

    QVector<NoteRevision> revisions(qint64 noteId) const override;
};

#endif // MYBASE_SQLITE_REVISION_REPOSITORY_H
