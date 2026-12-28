#ifndef MYBASE_WORKOVERVIEWDATA_H
#define MYBASE_WORKOVERVIEWDATA_H

#include "workorder.h"
#include <QDate>

struct WorkDay
{
    QDate date;
    int reported = 0;
    int closed = 0;
};

struct WorkActivity
{
    qint64 eventId = 0;
    qint64 orderId = 0;
    QString equipment;
    WorkAction action = WorkAction::Report;
    QString actor;
    qint64 time = 0;
};

struct WorkOverviewData
{
    int pending = 0;
    int active = 0;
    int review = 0;
    int stopped = 0;
    int mine = 0;
    QVector<WorkDay> days;
    QVector<WorkOrder> focus;
    QVector<WorkActivity> recent;
};

#endif
