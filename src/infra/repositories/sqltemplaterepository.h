#ifndef MYBASE_SQL_TEMPLATE_REPOSITORY_H
#define MYBASE_SQL_TEMPLATE_REPOSITORY_H

#include <QSqlDatabase>
#include <QMutex>
#include "sqlrepositories.h"
#include "templaterepository.h"

class SqlTemplateRepository final : private SqlRepositoryAdapterBase,
                                       public ITemplateRepository
{
public:
    SqlTemplateRepository(QSqlDatabase& database, QMutex& mutex)
        : SqlRepositoryAdapterBase(database, mutex)
    {
    }

    QVector<NoteTemplate> templates() const override;
    bool saveTemplate(const NoteTemplate& item, QString* error = nullptr) override;
    bool removeTemplate(qint64 templateId) override;
    bool upsertBuiltIn(const NoteTemplate& item) override;
};

#endif // MYBASE_SQL_TEMPLATE_REPOSITORY_H
