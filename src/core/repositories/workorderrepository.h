#ifndef MYBASE_WORKORDERREPOSITORY_H
#define MYBASE_WORKORDERREPOSITORY_H

#include "workorder.h"

class IWorkOrderRepository
{
public:
    virtual ~IWorkOrderRepository() = default;
    // Shared orders and their Markdown archives must use the same clock.
    virtual bool currentTime(qint64& milliseconds, QString& error) const = 0;
    virtual bool create(WorkOrder& order, const WorkEvent& event, QString& error) = 0;
    virtual bool update(WorkOrder& order, const WorkEvent& event, const QString& noteTitle,
                        const QString& markdown, QString& error) = 0;
    virtual bool get(qint64 id, WorkOrder& order, QString& error) const = 0;
    virtual bool list(const WorkFilter& filter, QVector<WorkOrder>& orders, QString& error) const = 0;
    virtual bool history(qint64 id, QVector<WorkEvent>& events, QString& error) const = 0;
    virtual bool handover(QVector<WorkHandover>& entries, QString& error) const = 0;
    virtual bool related(const QString& equipment, const QString& faultCode, qint64 excludeId,
                         QVector<WorkOrder>& orders, QString& error) const = 0;
};

#endif
