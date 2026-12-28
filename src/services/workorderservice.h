#ifndef MYBASE_WORKORDERSERVICE_H
#define MYBASE_WORKORDERSERVICE_H

#include "workorder.h"

class IWorkOrderRepository;

class WorkOrderService final
{
public:
    explicit WorkOrderService(IWorkOrderRepository& repository);

    void setOperatorName(const QString& name);
    const QString& operatorName() const;
    bool checkOperator(const WorkOrder& order, WorkAction action, QString& error) const;
    static bool checkOperator(const WorkOrder& order, WorkAction action, const QString& name, QString& error);

    // 仅在工单、事件和可选的归档笔记全部提交后回写调用方的工单。
    bool report(WorkOrder& order, QString& error);
    bool apply(WorkOrder& order, const WorkChange& change, QString& error);
    bool get(qint64 id, WorkOrder& order, QString& error) const;
    bool list(const WorkFilter& filter, QVector<WorkOrder>& orders, QString& error) const;
    bool history(qint64 id, QVector<WorkEvent>& events, QString& error) const;
    bool related(const QString& equipment, const QString& faultCode, qint64 excludeId,
                 QVector<WorkOrder>& orders, QString& error) const;
    bool handover(QString& title, QString& markdown, QString& error) const;

    static QString number(qint64 id);
    static QString statusName(WorkStatus status);
    static QString priorityName(WorkPriority priority);
    static QString actionName(WorkAction action);

private:
    IWorkOrderRepository& repository_;
    QString operatorName_;
};

#endif // MYBASE_WORKORDERSERVICE_H
