#ifndef MYBASE_WORKORDER_H
#define MYBASE_WORKORDER_H

#include <QString>
#include <QVector>

enum class WorkStatus { Reported = 0, InProgress = 1, PendingReview = 2, Closed = 3 };
enum class WorkPriority { Routine = 0, Urgent = 1, Stopped = 2 };
enum class WorkAction { Report = 0, Assign = 1, Record = 2, Submit = 3, Reject = 4, Verify = 5 };

struct WorkOrder
{
    qint64 id = 0;
    QString equipment;
    QString faultCode;
    QString symptom;
    QString reporter;
    WorkPriority priority = WorkPriority::Routine;
    WorkStatus status = WorkStatus::Reported;
    QString owner;
    QString cause;
    QString solution;
    QString reviewer;
    QString verification;
    qint64 createdAt = 0;
    qint64 updatedAt = 0;
    qint64 closedAt = 0;
    qint64 sourceId = 0;
    qint64 noteId = 0;
    int revision = 0;
};

struct WorkEvent
{
    WorkAction action = WorkAction::Report;
    QString actor;
    QString details;
    qint64 time = 0;
};

struct WorkHandover
{
    WorkOrder order;
    WorkEvent latest;
};

struct WorkChange
{
    WorkAction action = WorkAction::Record;
    QString actor;
    QString details;
    QString cause;
    QString solution;
};

struct WorkFilter
{
    QString keyword;
    int status = -1; // -1 = all, -2 = not closed
    int priority = -1;
};

#endif
