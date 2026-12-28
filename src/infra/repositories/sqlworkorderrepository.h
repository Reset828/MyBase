#ifndef MYBASE_SQLWORKORDERREPOSITORY_H
#define MYBASE_SQLWORKORDERREPOSITORY_H

#include "sqlrepositories.h"
#include "workorderrepository.h"

struct WorkDeskRequest;
struct WorkDeskResult;

class SqlWorkOrderRepository final : private SqlRepositoryAdapterBase,
                                        public IWorkOrderRepository
{
public:
    SqlWorkOrderRepository(QSqlDatabase& database, QMutex& mutex)
        : SqlRepositoryAdapterBase(database, mutex)
    {
    }

    bool currentTime(qint64& milliseconds, QString& error) const override;
    bool create(WorkOrder& order, const WorkEvent& event, QString& error) override;
    bool update(WorkOrder& order, const WorkEvent& event, const QString& noteTitle,
                const QString& markdown, QString& error) override;
    bool get(qint64 id, WorkOrder& order, QString& error) const override;
    bool list(const WorkFilter& filter, QVector<WorkOrder>& orders, QString& error) const override;
    // The desk reader runs these queries inside its own read-only snapshot.
    bool readQueue(const WorkDeskRequest& request, const QString& account, WorkDeskResult& result) const;
    bool readFocus(QVector<WorkOrder>& orders) const;
    bool history(qint64 id, QVector<WorkEvent>& events, QString& error) const override;
    bool handover(QVector<WorkHandover>& entries, QString& error) const override;
    bool related(const QString& equipment, const QString& faultCode, qint64 excludeId,
                 QVector<WorkOrder>& orders, QString& error) const override;
};

#endif // MYBASE_SQLWORKORDERREPOSITORY_H
