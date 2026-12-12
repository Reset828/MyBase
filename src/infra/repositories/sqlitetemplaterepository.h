#ifndef MYBASE_SQLITE_TEMPLATE_REPOSITORY_H
#define MYBASE_SQLITE_TEMPLATE_REPOSITORY_H

#include <QSqlDatabase>
#include <QMutex>
#include "sqliterepositories.h"
#include "templaterepository.h"

class SqliteTemplateRepository final : private SqliteRepositoryAdapterBase,
                                       public ITemplateRepository
{
public:
    SqliteTemplateRepository(QSqlDatabase& database, QMutex& mutex)
        : SqliteRepositoryAdapterBase(database, mutex)
    {
    }

    QVector<NoteTemplate> templates() const override;
    bool saveTemplate(const NoteTemplate& item, QString* error = nullptr) override;
    bool removeTemplate(qint64 templateId) override;
    bool upsertBuiltIn(const NoteTemplate& item) override;
};

#endif // MYBASE_SQLITE_TEMPLATE_REPOSITORY_H
