#include "mysqlworkdeskreader.h"

#include "sqlworkorderrepository.h"

#include <QMutex>
#include <QScopeGuard>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>
#include <algorithm>
#include <utility>

namespace
{
bool readActivity(QSqlDatabase& db, WorkOverviewData& overview)
{
    QSqlQuery query(db);
    if (!query.exec(QStringLiteral(R"(
        SELECT e.id, e.order_id, w.equipment, e.action, e.actor, e.event_time
        FROM work_order_events e JOIN work_orders w ON w.id = e.order_id
        ORDER BY e.id DESC LIMIT 6
    )")))
        return false;
    while (query.next())
    {
        overview.recent.append(WorkActivity{query.value(0).toLongLong(), query.value(1).toLongLong(),
                                            query.value(2).toString(), static_cast<WorkAction>(query.value(3).toInt()),
                                            query.value(4).toString(), query.value(5).toLongLong()});
    }
    return !query.lastError().isValid();
}

bool readOverview(QSqlDatabase& db, const QString& account, WorkOverviewData& overview)
{
    QSqlQuery totals(db);
    if (!totals.prepare(QStringLiteral(R"(
        SELECT CURRENT_DATE(), SUM(status = 0), SUM(status = 1), SUM(status = 2),
               SUM(priority = 2), SUM(status = 1 AND CAST(owner AS BINARY) = CAST(? AS BINARY))
        FROM work_orders WHERE status <> 3
    )")))
        return false;
    totals.addBindValue(account);
    if (!totals.exec() || !totals.next())
        return false;
    const QDate firstDay = totals.value(0).toDate().addDays(-6);
    if (!firstDay.isValid())
        return false;
    overview.pending = totals.value(1).toInt();
    overview.active = totals.value(2).toInt();
    overview.review = totals.value(3).toInt();
    overview.stopped = totals.value(4).toInt();
    overview.mine = totals.value(5).toInt();
    totals.finish();

    // Use MySQL's calendar for both boundaries and grouping, even across DST.
    // A ticket may be opened and closed on different days.
    for (int i = 0; i < 7; ++i)
        overview.days.append(WorkDay{firstDay.addDays(i)});
    QSqlQuery trend(db);
    if (!trend.prepare(QStringLiteral(R"(
        SELECT DATE(FROM_UNIXTIME(created_time DIV 1000)) AS event_day, COUNT(*), 0
        FROM work_orders WHERE created_time >= UNIX_TIMESTAMP(?) * 1000
        GROUP BY event_day
        UNION ALL
        SELECT DATE(FROM_UNIXTIME(closed_time DIV 1000)) AS event_day, 0, COUNT(*)
        FROM work_orders WHERE status = 3 AND closed_time >= UNIX_TIMESTAMP(?) * 1000
        GROUP BY event_day
    )")))
        return false;
    trend.addBindValue(firstDay.toString(Qt::ISODate));
    trend.addBindValue(firstDay.toString(Qt::ISODate));
    if (!trend.exec())
        return false;
    while (trend.next())
    {
        const QDate eventDay = trend.value(0).toDate();
        if (!eventDay.isValid())
            return false;
        const auto day = firstDay.daysTo(eventDay);
        if (day >= 0 && day < overview.days.size())
        {
            auto& bucket = overview.days[static_cast<int>(day)];
            bucket.reported += trend.value(1).toInt();
            bucket.closed += trend.value(2).toInt();
        }
    }
    return !trend.lastError().isValid();
}

bool readDetail(SqlWorkOrderRepository& repository, qint64 id, WorkDeskResult& result)
{
    auto& order = result.order;
    auto& cases = result.cases;
    QString error;
    if (!repository.get(id, order, error) || !repository.history(id, result.events, error)
        || !repository.related(order.equipment, order.faultCode, id, cases, error))
        return false;

    // A source ticket stays pinned even if it no longer matches the equipment or code.
    if (order.sourceId)
    {
        const auto source = std::find_if(cases.begin(), cases.end(),
                                         [&order](const WorkOrder& item) { return item.id == order.sourceId; });
        if (source == cases.end())
        {
            WorkOrder original;
            if (!repository.get(order.sourceId, original, error))
                return false;
            cases.prepend(original);
        }
        else
            std::rotate(cases.begin(), source, source + 1);
    }
    return true;
}

bool readSnapshot(QSqlDatabase& db, const QString& account, const WorkDeskRequest& request, WorkDeskResult& result)
{
    QMutex mutex;
    SqlWorkOrderRepository repository(db, mutex);
    switch (request.kind)
    {
    case WorkDeskRequest::Kind::Overview:
        return readOverview(db, account, result.overview) && repository.readFocus(result.overview.focus)
               && readActivity(db, result.overview);
    case WorkDeskRequest::Kind::Queue:
    {
        if (!repository.readQueue(request, account, result) || !readActivity(db, result.overview))
            return false;
        if (result.orders.isEmpty())
            return true;
        const auto match = std::find_if(result.orders.cbegin(), result.orders.cend(),
                                        [&request](const WorkOrder& row) { return row.id == request.preferredId; });
        const auto id = match == result.orders.cend() ? result.orders.first().id : match->id;
        return readDetail(repository, id, result);
    }
    case WorkDeskRequest::Kind::Detail:
        return request.preferredId > 0 && readDetail(repository, request.preferredId, result);
    }
    return false;
}
} // namespace

MySqlWorkDeskReader::MySqlWorkDeskReader(MySqlSettings settings) : settings_(std::move(settings))
{
}

WorkDeskResult MySqlWorkDeskReader::read(const WorkDeskRequest& request) const
{
    WorkDeskResult result;
    const QString name = QStringLiteral("mybase-desk-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QSqlDatabase db;
    if (!settings_.open(db, name, result.error))
        return result;
    const auto close = qScopeGuard([&] {
        db.close();
        db = QSqlDatabase();
        QSqlDatabase::removeDatabase(name);
    });

    // Use a single InnoDB snapshot for counters, selected row, details and activity.
    // SET TRANSACTION applies only to this read, not to a future ODBC pool user.
    if (!QSqlQuery(db).exec(QStringLiteral("SET TRANSACTION ISOLATION LEVEL REPEATABLE READ, READ ONLY"))
        || !db.transaction())
    {
        result.error = QStringLiteral("无法开始读取工单，请检查数据库连接后重试。");
        return result;
    }
    auto rollback = qScopeGuard([&] { db.rollback(); });
    if (!readSnapshot(db, settings_.user, request, result) || !db.commit())
    {
        // Never expose raw driver messages or render a partially populated page.
        result = {};
        result.error = QStringLiteral("工单读取失败，请检查网络及工作区权限后重试。");
        return result;
    }
    rollback.dismiss();
    return result;
}
