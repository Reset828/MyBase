#include "sqlworkorderrepository.h"

#include "databasesqlhelpers.h"
#include "workdeskreader.h"

#include <QDateTime>
#include <QMutexLocker>
#include <QScopeGuard>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>
#include <algorithm>
#include <limits>

namespace
{
bool databaseError(QString& error, const QString& message, const QSqlError& cause)
{
    error = cause.isValid() ? message + QStringLiteral("：") + cause.text() : message;
    return false;
}

bool appendEvent(QSqlDatabase& db, qint64 orderId, const WorkEvent& event, QString& error)
{
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral(R"(
        INSERT INTO work_order_events(order_id, action, actor, details, event_time)
        VALUES (?, ?, ?, COALESCE(?, ''), ?)
    )")))
        return databaseError(error, QStringLiteral("工单记录写入准备失败"), query.lastError());
    query.addBindValue(orderId);
    query.addBindValue(static_cast<int>(event.action));
    query.addBindValue(event.actor);
    query.addBindValue(event.details);
    query.addBindValue(event.time);
    if (!query.exec() || query.numRowsAffected() != 1)
        return databaseError(error, QStringLiteral("工单记录写入失败"), query.lastError());
    return true;
}

// The archive and the work order must commit on the same connection.
bool insertArchive(QSqlDatabase& db, const QString& title, const QString& markdown,
                   qint64 time, qint64& noteId, QString& error)
{
    QSqlQuery query(db);
    if (!query.prepare(QStringLiteral(R"(
        INSERT INTO notes(title, content, created_time, modified_time)
        VALUES (?, ?, ?, ?)
    )")))
        return databaseError(error, QStringLiteral("维修案例归档准备失败"), query.lastError());
    query.addBindValue(title);
    query.addBindValue(markdown);
    query.addBindValue(time);
    query.addBindValue(time);
    if (!query.exec() || query.numRowsAffected() != 1)
        return databaseError(error, QStringLiteral("维修案例归档失败"), query.lastError());
    noteId = database_sql::lastInsertId(db, query);
    if (noteId <= 0)
        return databaseError(error, QStringLiteral("无法获取归档笔记编号"), query.lastError());
    return true;
}

QString orderSelect(bool details)
{
    QString sql = QStringLiteral(R"(
        SELECT w.id, w.equipment, w.fault_code, w.symptom, w.reporter, w.priority, w.status,
               w.owner, w.created_time, w.updated_time, w.closed_time, w.source_id, w.revision
    )");
    if (!details)
        return sql + QStringLiteral(" FROM work_orders w ");

    // An archived note is an independent copy. Never read its contents into the original order.
    return sql + QStringLiteral(R"(
             , w.cause, w.solution, w.reviewer, w.verification, n.id AS archive_id
        FROM work_orders w
        LEFT JOIN notes n ON n.id = w.note_id AND n.is_deleted = 0 AND n.is_encrypted = 0
    )");
}

WorkOrder readOrder(const QSqlQuery& query, bool details)
{
    WorkOrder order;
    order.id = query.value(0).toLongLong();
    order.equipment = query.value(1).toString();
    order.faultCode = query.value(2).toString();
    order.symptom = query.value(3).toString();
    order.reporter = query.value(4).toString();
    order.priority = static_cast<WorkPriority>(query.value(5).toInt());
    order.status = static_cast<WorkStatus>(query.value(6).toInt());
    order.owner = query.value(7).toString();
    order.createdAt = query.value(8).toLongLong();
    order.updatedAt = query.value(9).toLongLong();
    order.closedAt = query.value(10).toLongLong();
    order.sourceId = query.value(11).toLongLong();
    order.revision = query.value(12).toInt();
    if (details)
    {
        order.cause = query.value(13).toString();
        order.solution = query.value(14).toString();
        order.reviewer = query.value(15).toString();
        order.verification = query.value(16).toString();
        order.noteId = query.value(17).toLongLong();
    }
    return order;
}

WorkEvent readEvent(const QSqlQuery& query)
{
    WorkEvent event;
    event.action = static_cast<WorkAction>(query.value(QStringLiteral("action")).toInt());
    event.actor = query.value(QStringLiteral("actor")).toString();
    event.details = query.value(QStringLiteral("details")).toString();
    event.time = query.value(QStringLiteral("event_time")).toLongLong();
    return event;
}

bool fetchOrders(QSqlQuery& query, bool details, QVector<WorkOrder>& orders, QString& error)
{
    orders.clear();
    error.clear();
    if (!query.exec())
        return databaseError(error, QStringLiteral("工单查询失败"), query.lastError());
    while (query.next())
        orders.append(readOrder(query, details));
    if (query.lastError().isValid())
    {
        orders.clear();
        return databaseError(error, QStringLiteral("工单读取失败"), query.lastError());
    }
    return true;
}
} // namespace

bool SqlWorkOrderRepository::currentTime(qint64& milliseconds, QString& error) const
{
    QMutexLocker locker(&dbMutex_);
    error.clear();
    if (db_.driverName() == QStringLiteral("QSQLITE"))
    {
        milliseconds = QDateTime::currentMSecsSinceEpoch();
        return true;
    }

    // Use the MySQL server clock, including for clients with an inaccurate system clock.
    QSqlQuery query(db_);
    if (!query.exec(QStringLiteral("SELECT CAST(UNIX_TIMESTAMP(CURRENT_TIMESTAMP(3)) * 1000 AS SIGNED)"))
        || !query.next() || query.value(0).toLongLong() <= 0)
        return databaseError(error, QStringLiteral("无法获取服务器时间"), query.lastError());
    milliseconds = query.value(0).toLongLong();
    return true;
}

bool SqlWorkOrderRepository::create(WorkOrder& order, const WorkEvent& event, QString& error)
{
    QMutexLocker locker(&dbMutex_);
    error.clear();
    if (!db_.transaction())
        return databaseError(error, QStringLiteral("无法开始报修"), db_.lastError());
    auto rollback = qScopeGuard([this] { db_.rollback(); });

    QSqlQuery query(db_);
    if (!query.prepare(QStringLiteral(R"(
        INSERT INTO work_orders(equipment, fault_code, symptom, reporter, priority,
                                created_time, updated_time, source_id)
        VALUES (?, COALESCE(?, ''), ?, ?, ?, ?, ?, NULLIF(?, 0))
    )")))
        return databaseError(error, QStringLiteral("报修工单创建准备失败"), query.lastError());
    query.addBindValue(order.equipment);
    query.addBindValue(order.faultCode);
    query.addBindValue(order.symptom);
    query.addBindValue(order.reporter);
    query.addBindValue(static_cast<int>(order.priority));
    query.addBindValue(order.createdAt);
    query.addBindValue(order.updatedAt);
    query.addBindValue(order.sourceId);
    if (!query.exec() || query.numRowsAffected() != 1)
        return databaseError(error, QStringLiteral("报修工单创建失败"), query.lastError());
    const qint64 id = database_sql::lastInsertId(db_, query);
    if (id <= 0)
        return databaseError(error, QStringLiteral("无法获取工单编号"), query.lastError());
    if (!appendEvent(db_, id, event, error))
        return false;
    if (!db_.commit())
        return databaseError(error, QStringLiteral("报修工单提交失败"), db_.lastError());
    rollback.dismiss();
    order.id = id;
    order.revision = 1;
    order.noteId = 0;
    return true;
}

bool SqlWorkOrderRepository::update(WorkOrder& order, const WorkEvent& event,
                                       const QString& noteTitle, const QString& markdown, QString& error)
{
    QMutexLocker locker(&dbMutex_);
    error.clear();
    const bool verify = event.action == WorkAction::Verify;
    if (verify != (order.status == WorkStatus::Closed) ||
        (verify && (noteTitle.trimmed().isEmpty() || markdown.trimmed().isEmpty())))
    {
        error = QStringLiteral("验收结单必须同时生成维修案例");
        return false;
    }
    if (!db_.transaction())
        return databaseError(error, QStringLiteral("无法开始更新工单"), db_.lastError());
    auto rollback = qScopeGuard([this] { db_.rollback(); });

    qint64 noteId = 0;
    if (verify && !insertArchive(db_, noteTitle, markdown, order.closedAt, noteId, error))
        return false;

    QSqlQuery query(db_);
    if (!query.prepare(QStringLiteral(R"(
        UPDATE work_orders
        SET status = :status, owner = COALESCE(:owner, ''), cause = COALESCE(:cause, ''),
            solution = COALESCE(:solution, ''), reviewer = COALESCE(:reviewer, ''),
            verification = COALESCE(:verification, ''), updated_time = :updated,
            closed_time = :closed, note_id = NULLIF(:note, 0), revision = revision + 1
        WHERE id = :id AND revision = :revision AND status <> 3
    )")))
        return databaseError(error, QStringLiteral("工单更新准备失败"), query.lastError());
    query.bindValue(QStringLiteral(":status"), static_cast<int>(order.status));
    query.bindValue(QStringLiteral(":owner"), order.owner);
    query.bindValue(QStringLiteral(":cause"), order.cause);
    query.bindValue(QStringLiteral(":solution"), order.solution);
    query.bindValue(QStringLiteral(":reviewer"), order.reviewer);
    query.bindValue(QStringLiteral(":verification"), order.verification);
    query.bindValue(QStringLiteral(":updated"), order.updatedAt);
    query.bindValue(QStringLiteral(":closed"), order.closedAt);
    query.bindValue(QStringLiteral(":note"), noteId);
    query.bindValue(QStringLiteral(":id"), order.id);
    query.bindValue(QStringLiteral(":revision"), order.revision);
    if (!query.exec())
        return databaseError(error, QStringLiteral("工单更新失败"), query.lastError());
    if (query.numRowsAffected() != 1)
    {
        error = QStringLiteral("工单已变更或已结单，请刷新后重试");
        return false;
    }
    if (!appendEvent(db_, order.id, event, error))
        return false;
    if (!db_.commit())
        return databaseError(error, QStringLiteral("工单变更提交失败"), db_.lastError());
    rollback.dismiss();
    ++order.revision;
    order.noteId = noteId;
    return true;
}

bool SqlWorkOrderRepository::get(qint64 id, WorkOrder& order, QString& error) const
{
    QMutexLocker locker(&dbMutex_);
    error.clear();
    QSqlQuery query(db_);
    if (!query.prepare(orderSelect(true) + QStringLiteral(" WHERE w.id = ?")))
        return databaseError(error, QStringLiteral("工单查询准备失败"), query.lastError());
    query.addBindValue(id);
    if (!query.exec())
        return databaseError(error, QStringLiteral("工单查询失败"), query.lastError());
    if (!query.next())
        return databaseError(error, QStringLiteral("未找到该工单"), query.lastError());
    order = readOrder(query, true);
    return true;
}

namespace
{
// Keep queue counters, pagination, cross-page selection and the legacy list on
// the same predicates and deterministic ordering, including ties in updated_time.
const QString queueOrder = QStringLiteral(" ORDER BY (w.status = 3), w.priority DESC, w.updated_time DESC, w.id DESC");

struct QueueFilter
{
    QString where = QStringLiteral(" WHERE 1 = 1 ");
    QVariantList bindings;

    void restrictStatus(int status)
    {
        if (status == -2)
            where += QStringLiteral(" AND w.status <> 3 ");
        else if (status >= 0)
        {
            where += QStringLiteral(" AND w.status = ? ");
            bindings.append(status);
        }
    }

    bool prepare(QSqlQuery& query, const QString& prefix, const QString& suffix) const
    {
        if (!query.prepare(prefix + where + suffix))
            return false;
        for (const auto& value : bindings)
            query.addBindValue(value);
        return true;
    }
};

QueueFilter queueFilter(const WorkFilter& filter, bool sqlite)
{
    QueueFilter selection;
    if (filter.priority >= 0)
    {
        selection.where += QStringLiteral(" AND w.priority = ? ");
        selection.bindings.append(filter.priority);
    }
    const QString keyword = filter.keyword.trimmed();
    if (!keyword.isEmpty())
    {
        // LPAD truncates IDs larger than the requested width. Keep at least six digits.
        const QString number = !sqlite
                                   ? QStringLiteral("CONCAT('wo-', LPAD(w.id, GREATEST(6, CHAR_LENGTH(w.id)), '0'))")
                                   : QStringLiteral("printf('wo-%06lld', w.id)");
        const QStringList fields{number, QStringLiteral("w.equipment"), QStringLiteral("w.fault_code"),
                                 QStringLiteral("w.symptom"), QStringLiteral("w.reporter"), QStringLiteral("w.owner"),
                                 QStringLiteral("w.cause"), QStringLiteral("w.solution")};
        QStringList matches;
        for (const QString& field : fields)
        {
            matches.append(QStringLiteral("INSTR(LOWER(%1), LOWER(?)) > 0").arg(field));
            selection.bindings.append(keyword);
        }
        selection.where += QStringLiteral(" AND (") + matches.join(QStringLiteral(" OR ")) + QLatin1Char(')');
    }
    return selection;
}

bool loadPage(QSqlDatabase& db, const QueueFilter& selection, WorkDeskResult& result)
{
    QSqlQuery query(db);
    const QString limit = QStringLiteral(" LIMIT %1 OFFSET %2")
                              .arg(WorkDeskRequest::pageSize)
                              .arg(qint64(result.page) * WorkDeskRequest::pageSize);
    QString error;
    return selection.prepare(query, orderSelect(false), queueOrder + limit)
           && fetchOrders(query, false, result.orders, error);
}
} // namespace

bool SqlWorkOrderRepository::list(const WorkFilter& filter, QVector<WorkOrder>& orders, QString& error) const
{
    QMutexLocker locker(&dbMutex_);
    auto selection = queueFilter(filter, db_.driverName() == QStringLiteral("QSQLITE"));
    selection.restrictStatus(filter.status);
    QSqlQuery query(db_);
    if (!selection.prepare(query, orderSelect(false), queueOrder))
    {
        orders.clear();
        return databaseError(error, QStringLiteral("工单查询准备失败"), query.lastError());
    }
    return fetchOrders(query, false, orders, error);
}

bool SqlWorkOrderRepository::readFocus(QVector<WorkOrder>& orders) const
{
    QMutexLocker locker(&dbMutex_);
    QSqlQuery query(db_);
    QString error;
    return query.prepare(orderSelect(false) + QStringLiteral(" WHERE w.status <> 3 ") + queueOrder
                         + QStringLiteral(" LIMIT 5"))
           && fetchOrders(query, false, orders, error);
}

bool SqlWorkOrderRepository::readQueue(const WorkDeskRequest& request, const QString& account,
                                       WorkDeskResult& result) const
{
    QMutexLocker locker(&dbMutex_);
    auto selection = queueFilter(request.filter, false);
    if (request.mine)
    {
        selection.where += QStringLiteral(" AND w.status = 1 AND CAST(w.owner AS BINARY) = CAST(? AS BINARY) ");
        selection.bindings.append(account);
    }

    const int status = request.filter.status;
    int total = 0;
    int allStates = 0;
    QSqlQuery counts(db_);
    if (!selection.prepare(counts, QStringLiteral("SELECT w.status, COUNT(*) FROM work_orders w"),
                           QStringLiteral(" GROUP BY w.status")) || !counts.exec())
        return false;
    while (counts.next())
    {
        const int state = counts.value(0).toInt();
        if (state < 0 || state >= static_cast<int>(result.counts.size()))
            return false;
        const qint64 count = counts.value(1).toLongLong();
        if (count < 0 || count > (std::numeric_limits<int>::max)() - allStates)
            return false;
        result.counts[state] = static_cast<int>(count);
        allStates += result.counts[state];
        if (status == -1 || (status == -2 && state != static_cast<int>(WorkStatus::Closed)) || state == status)
            total += result.counts[state];
    }
    if (counts.lastError().isValid())
        return false;
    counts.finish();
    if (total == 0)
        return true;

    selection.restrictStatus(status);
    result.page = qBound(0, request.page, (total - 1) / WorkDeskRequest::pageSize);
    if (!loadPage(db_, selection, result))
        return false;
    // A routine refresh normally keeps the same page. Rank only on a miss.
    if (request.preferredId <= 0 || total <= WorkDeskRequest::pageSize ||
        std::any_of(result.orders.cbegin(), result.orders.cend(),
                    [&request](const WorkOrder& row) { return row.id == request.preferredId; }))
        return true;

    QSqlQuery rank(db_);
    const QString prefix = QStringLiteral("SELECT pos FROM (SELECT w.id, ROW_NUMBER() OVER (")
                           + queueOrder + QStringLiteral(") AS pos FROM work_orders w");
    if (!selection.prepare(rank, prefix, QStringLiteral(") AS ranked WHERE id = ?")))
        return false;
    rank.addBindValue(request.preferredId);
    if (!rank.exec())
        return false;
    if (!rank.next())
        return !rank.lastError().isValid();
    result.page = (rank.value(0).toInt() - 1) / WorkDeskRequest::pageSize;
    rank.finish();
    return loadPage(db_, selection, result);
}

bool SqlWorkOrderRepository::history(qint64 id, QVector<WorkEvent>& events, QString& error) const
{
    QMutexLocker locker(&dbMutex_);
    events.clear();
    error.clear();
    QSqlQuery query(db_);
    // A successful versioned UPDATE serializes events for one order, even across clients.
    const QString sort = db_.driverName() != QStringLiteral("QSQLITE") ? QStringLiteral("id")
                                                                       : QStringLiteral("event_time, id");
    if (!query.prepare(QStringLiteral("SELECT action, actor, details, event_time FROM work_order_events "
                                      "WHERE order_id = ? ORDER BY ") + sort))
        return databaseError(error, QStringLiteral("工单记录查询准备失败"), query.lastError());
    query.addBindValue(id);
    if (!query.exec())
        return databaseError(error, QStringLiteral("工单记录查询失败"), query.lastError());
    while (query.next())
        events.append(readEvent(query));
    if (query.lastError().isValid())
    {
        events.clear();
        return databaseError(error, QStringLiteral("工单记录读取失败"), query.lastError());
    }
    return true;
}

bool SqlWorkOrderRepository::handover(QVector<WorkHandover>& entries, QString& error) const
{
    QMutexLocker locker(&dbMutex_);
    entries.clear();
    error.clear();
    QSqlQuery query(db_);
    const QString sort = db_.driverName() != QStringLiteral("QSQLITE") ? QStringLiteral("id DESC")
                                                                       : QStringLiteral("event_time DESC, id DESC");
    const QString sql = QStringLiteral(R"(
        WITH pending AS (%1 WHERE w.status <> 3)
        SELECT p.*, e.action, e.actor, e.details, e.event_time
        FROM pending p
        LEFT JOIN work_order_events e ON e.id = (
            SELECT id FROM work_order_events WHERE order_id = p.id
            ORDER BY %2 LIMIT 1
        )
        ORDER BY p.priority DESC, p.updated_time DESC, p.id DESC
    )").arg(orderSelect(true), sort);
    if (!query.exec(sql))
        return databaseError(error, QStringLiteral("交接班清单查询失败"), query.lastError());
    while (query.next())
        entries.append(WorkHandover{readOrder(query, true), readEvent(query)});
    if (query.lastError().isValid())
    {
        entries.clear();
        return databaseError(error, QStringLiteral("交接班清单读取失败"), query.lastError());
    }
    return true;
}

bool SqlWorkOrderRepository::related(const QString& equipment, const QString& faultCode,
                                        qint64 excludeId, QVector<WorkOrder>& orders, QString& error) const
{
    QMutexLocker locker(&dbMutex_);
    QSqlQuery query(db_);
    if (!query.prepare(orderSelect(true) + QStringLiteral(R"(
        WHERE w.status = 3 AND w.id <> ?
          AND (w.equipment = NULLIF(?, '') OR w.fault_code = NULLIF(?, ''))
        ORDER BY (w.equipment = ? AND w.fault_code = NULLIF(?, '')) DESC,
                 w.closed_time DESC, w.id DESC
        LIMIT 5
    )")))
    {
        orders.clear();
        return databaseError(error, QStringLiteral("历史案例查询准备失败"), query.lastError());
    }
    query.addBindValue(excludeId);
    query.addBindValue(equipment.trimmed());
    query.addBindValue(faultCode.trimmed());
    query.addBindValue(equipment.trimmed());
    query.addBindValue(faultCode.trimmed());
    return fetchOrders(query, true, orders, error);
}
