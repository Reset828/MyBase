#ifndef MYBASE_WORKDESKREADER_H
#define MYBASE_WORKDESKREADER_H

#include "workoverviewdata.h"
#include <array>

struct WorkDeskRequest
{
    enum class Kind { Overview, Queue, Detail };
    Kind kind = Kind::Overview;
    WorkFilter filter;
    bool mine = false;
    static constexpr int pageSize = 50;
    int page = 0; // zero based
    qint64 preferredId = 0;
};

struct WorkDeskResult
{
    QString error;
    WorkOverviewData overview;
    std::array<int, 4> counts{};
    int page = 0;
    QVector<WorkOrder> orders;
    WorkOrder order;
    QVector<WorkEvent> events;
    QVector<WorkOrder> cases;
};

// Implementations own their connection settings and may outlive the window.
// read() is called on a worker thread and returns only value types.
class IWorkDeskReader
{
public:
    virtual ~IWorkDeskReader() = default;
    virtual WorkDeskResult read(const WorkDeskRequest& request) const = 0;
};

#endif
