#include "workorderservice.h"

#include "workorderrepository.h"

#include <QDateTime>

namespace
{
bool fail(QString& error, const QString& reason)
{
    error = reason;
    return false;
}

bool validateLine(const QString& value, const QString& field, QString& error, bool optional = false)
{
    if (!optional && value.isEmpty())
        return fail(error, field + QStringLiteral("不能为空。"));
    if (value.size() > 64)
        return fail(error, field + QStringLiteral("不能超过 64 字。"));
    for (const QChar c : value)
    {
        if (c.category() == QChar::Other_Control || c == QChar::LineSeparator || c == QChar::ParagraphSeparator)
            return fail(error, field + QStringLiteral("请使用单行文本。"));
    }
    return true;
}

bool validateText(const QString& value, const QString& field, QString& error, int limit = 4000)
{
    if (value.isEmpty())
        return fail(error, field + QStringLiteral("不能为空。"));
    if (value.size() > limit)
        return fail(error, QStringLiteral("%1不能超过 %2 字。").arg(field).arg(limit));
    if (value.contains(QChar::Null))
        return fail(error, field + QStringLiteral("含有无效字符。"));
    return true;
}

bool canApply(WorkStatus status, WorkAction action)
{
    switch (status)
    {
    case WorkStatus::Reported:
        return action == WorkAction::Assign;
    case WorkStatus::InProgress:
        return action == WorkAction::Record || action == WorkAction::Submit;
    case WorkStatus::PendingReview:
        return action == WorkAction::Reject || action == WorkAction::Verify;
    case WorkStatus::Closed:
        return false;
    }
    return false;
}

bool validateActor(const WorkOrder& order, WorkAction action, const QString& actor, QString& error)
{
    if (!validateLine(actor, QStringLiteral("操作人"), error))
        return false;
    if (action == WorkAction::Submit && actor != order.owner)
        return fail(error, QStringLiteral("只有接单人可以提交复核。其他成员可以追加处理记录。"));
    if ((action == WorkAction::Reject || action == WorkAction::Verify)
        && actor.compare(order.owner, Qt::CaseInsensitive) == 0)
        return fail(error, QStringLiteral("接单人不能复核自己的工单，请由其他成员验证或退回。"));
    return true;
}

bool applyChange(WorkOrder& order, const WorkChange& change, WorkEvent& event, QString& error)
{
    if (!canApply(order.status, change.action))
        return fail(error, QStringLiteral("工单当前状态不允许此操作，请刷新后重试。"));
    if (!validateActor(order, change.action, event.actor, error))
        return false;

    switch (change.action)
    {
    case WorkAction::Assign:
        if (!event.details.isEmpty() && !validateText(event.details, QStringLiteral("接单说明"), error))
            return false;
        order.owner = event.actor;
        order.status = WorkStatus::InProgress;
        return true;

    case WorkAction::Record:
        return validateText(event.details, QStringLiteral("处理记录"), error);

    case WorkAction::Submit:
        order.cause = change.cause.trimmed();
        order.solution = change.solution.trimmed();
        if (!validateText(order.cause, QStringLiteral("故障根因"), error) ||
            !validateText(order.solution, QStringLiteral("处理方案"), error))
            return false;
        // 每次提交保留独立快照，后续修改不会覆盖被退回的方案。
        event.details = QStringLiteral("故障根因：%1\n处理方案：%2").arg(order.cause, order.solution);
        order.status = WorkStatus::PendingReview;
        return true;

    case WorkAction::Reject:
    case WorkAction::Verify:
        if (change.action == WorkAction::Reject)
        {
            if (!validateText(event.details, QStringLiteral("退回原因"), error))
                return false;
            order.status = WorkStatus::InProgress;
            return true;
        }
        if (!validateText(event.details, QStringLiteral("验证结果"), error))
            return false;
        order.reviewer = event.actor;
        order.verification = event.details;
        order.closedAt = event.time;
        order.status = WorkStatus::Closed;
        return true;

    case WorkAction::Report:
        return fail(error, QStringLiteral("请通过登记故障创建新工单。"));
    }
    return fail(error, QStringLiteral("无效的工单操作。"));
}

QString timestamp(qint64 time)
{
    return QDateTime::fromMSecsSinceEpoch(time).toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

QString markdownText(const QString& text)
{
    // 预览器支持内嵌 HTML 和链接。现场录入的内容仅作为文本写入。
    QString escaped = text.toHtmlEscaped();
    escaped.replace(QLatin1Char('#'), QStringLiteral("&#35;"));
    escaped.replace(QLatin1Char('['), QStringLiteral("&#91;"));
    escaped.replace(QLatin1Char('*'), QStringLiteral("&#42;"));
    escaped.replace(QLatin1Char('$'), QStringLiteral("&#36;"));
    escaped.replace(QLatin1Char('~'), QStringLiteral("&#126;"));
    escaped.replace(QLatin1Char('|'), QStringLiteral("&#124;"));
    escaped.replace(QLatin1Char('`'), QStringLiteral("&#96;"));
    return escaped;
}

QString equipmentName(const WorkOrder& order)
{
    return order.faultCode.isEmpty() ? order.equipment
                                     : order.equipment + QStringLiteral(" / ") + order.faultCode;
}

QString caseMarkdown(const WorkOrder& order, const QString& title)
{
    QString body = QStringLiteral("# %1\n\n").arg(markdownText(title));
    body += QStringLiteral("- 设备编号：%1\n- 故障码：%2\n- 优先级：%3\n")
                .arg(markdownText(order.equipment),
                     order.faultCode.isEmpty() ? QStringLiteral("未提供") : markdownText(order.faultCode),
                     WorkOrderService::priorityName(order.priority));
    body += QStringLiteral("- 报障：%1 · %2\n- 处理人：%3\n- 复核关闭：%4 · %5\n")
                .arg(markdownText(order.reporter), timestamp(order.createdAt), markdownText(order.owner),
                     markdownText(order.reviewer), timestamp(order.closedAt));
    if (order.sourceId > 0)
        body += QStringLiteral("- 参考工单：%1\n").arg(WorkOrderService::number(order.sourceId));
    body += QStringLiteral("\n## 故障现象\n\n%1\n\n## 故障根因\n\n%2\n\n## 处理方案\n\n%3\n\n## 验证结果\n\n%4\n")
                .arg(markdownText(order.symptom), markdownText(order.cause),
                     markdownText(order.solution), markdownText(order.verification));
    return body;
}

QString nextStep(const WorkHandover& entry)
{
    switch (entry.order.status)
    {
    case WorkStatus::Reported:
        return QStringLiteral("确认接单并开始排查");
    case WorkStatus::InProgress:
        return entry.latest.action == WorkAction::Reject
                   ? QStringLiteral("按退回意见补充处理后再次提交复核")
                   : QStringLiteral("继续排查，记录处理结果并提交复核");
    case WorkStatus::PendingReview:
        return QStringLiteral("由其他人员验证，确认关闭或退回处理");
    case WorkStatus::Closed:
        return {};
    }
    return {};
}

QString handoverItem(const WorkHandover& entry)
{
    const auto& order = entry.order;
    const auto& latest = entry.latest;
    QString item = QStringLiteral("\n## %1 · %2 · %3\n\n")
                       .arg(WorkOrderService::number(order.id), WorkOrderService::priorityName(order.priority),
                            markdownText(equipmentName(order)));
    item += QStringLiteral("- %1：%2\n").arg(WorkOrderService::statusName(order.status), nextStep(entry));
    item += order.owner.isEmpty() ? QStringLiteral("- 报障人：%1\n").arg(markdownText(order.reporter))
                                  : QStringLiteral("- 处理人：%1\n").arg(markdownText(order.owner));
    item += QStringLiteral("- 故障现象：%1\n").arg(markdownText(order.symptom));
    if (latest.action == WorkAction::Report)
        item += QStringLiteral("- 报障时间：%1\n").arg(timestamp(order.createdAt));
    else
    {
        item += QStringLiteral("- 最新进展：%1 · %2 · %3\n")
                    .arg(timestamp(latest.time), markdownText(latest.actor), WorkOrderService::actionName(latest.action));
        if (!latest.details.isEmpty())
            item += QStringLiteral("\n%1\n").arg(markdownText(latest.details));
    }
    return item;
}
} // namespace

WorkOrderService::WorkOrderService(IWorkOrderRepository& repository) : repository_(repository)
{
}

void WorkOrderService::setOperatorName(const QString& name)
{
    operatorName_ = name.trimmed();
}

const QString& WorkOrderService::operatorName() const
{
    return operatorName_;
}

bool WorkOrderService::checkOperator(const WorkOrder& order, WorkAction action, QString& error) const
{
    return checkOperator(order, action, operatorName_, error);
}

bool WorkOrderService::checkOperator(const WorkOrder& order, WorkAction action, const QString& name, QString& error)
{
    // 界面先提示权限限制，实际写入时仍按数据库中的最新接单人校验。
    if (name.isEmpty())
        return fail(error, QStringLiteral("无法确认当前账号，请重新登录后再操作。"));
    return validateActor(order, action, name, error);
}

bool WorkOrderService::report(WorkOrder& order, QString& error)
{
    // 新单只接收报障字段和可选的案例引用，原单的处理结论不作为本次诊断。
    WorkOrder draft;
    draft.equipment = order.equipment.trimmed();
    draft.faultCode = order.faultCode.trimmed();
    draft.symptom = order.symptom.trimmed();
    draft.reporter = operatorName_.isEmpty() ? order.reporter.trimmed() : operatorName_;
    draft.priority = order.priority;
    draft.sourceId = order.sourceId;
    if (!validateLine(draft.equipment, QStringLiteral("设备编号"), error) ||
        !validateLine(draft.faultCode, QStringLiteral("故障码"), error, true) ||
        !validateText(draft.symptom, QStringLiteral("故障现象"), error, 500) ||
        !validateLine(draft.reporter, QStringLiteral("报障人"), error))
        return false;
    if (draft.priority < WorkPriority::Routine || draft.priority > WorkPriority::Stopped)
        return fail(error, QStringLiteral("请选择有效的优先级。"));
    if (draft.sourceId != 0)
    {
        WorkOrder source;
        if (!get(draft.sourceId, source, error))
            return false;
        if (source.status != WorkStatus::Closed)
            return fail(error, QStringLiteral("只能参考已关闭的工单。"));
    }

    if (!repository_.currentTime(draft.createdAt, error))
        return false;
    draft.updatedAt = draft.createdAt;
    WorkEvent event{WorkAction::Report, draft.reporter, draft.symptom, draft.createdAt};
    if (draft.sourceId > 0)
        event.details += QStringLiteral("\n参考工单：%1").arg(number(draft.sourceId));
    if (!repository_.create(draft, event, error))
        return false;
    order = draft;
    return true;
}

bool WorkOrderService::apply(WorkOrder& order, const WorkChange& change, QString& error)
{
    WorkOrder current;
    if (!get(order.id, current, error))
        return false;
    if (current.revision != order.revision)
        return fail(error, QStringLiteral("工单已有新的处理记录，请刷新后重试。"));

    qint64 now = 0;
    if (!repository_.currentTime(now, error))
        return false;
    current.updatedAt = qMax(current.updatedAt, now);
    const QString actor = operatorName_.isEmpty() ? change.actor.trimmed() : operatorName_;
    WorkEvent event{change.action, actor, change.details.trimmed(), current.updatedAt};
    if (!applyChange(current, change, event, error))
        return false;

    QString title;
    QString markdown;
    if (current.status == WorkStatus::Closed)
    {
        title = QStringLiteral("维修案例 · %1 · %2").arg(equipmentName(current), number(current.id));
        markdown = caseMarkdown(current, title);
    }
    if (!repository_.update(current, event, title, markdown, error))
        return false;
    order = current;
    return true;
}

bool WorkOrderService::get(qint64 id, WorkOrder& order, QString& error) const
{
    if (id <= 0)
        return fail(error, QStringLiteral("无效的工单编号。"));
    return repository_.get(id, order, error);
}

bool WorkOrderService::list(const WorkFilter& filter, QVector<WorkOrder>& orders, QString& error) const
{
    return repository_.list(filter, orders, error);
}

bool WorkOrderService::history(qint64 id, QVector<WorkEvent>& events, QString& error) const
{
    return repository_.history(id, events, error);
}

bool WorkOrderService::related(const QString& equipment, const QString& faultCode, qint64 excludeId,
                               QVector<WorkOrder>& orders, QString& error) const
{
    return repository_.related(equipment, faultCode, excludeId, orders, error);
}

bool WorkOrderService::handover(QString& title, QString& markdown, QString& error) const
{
    title.clear();
    markdown.clear();
    QVector<WorkHandover> entries;
    if (!repository_.handover(entries, error))
        return false;
    if (entries.isEmpty())
        return true;

    int stopped = 0;
    for (const auto& entry : entries)
        if (entry.order.priority == WorkPriority::Stopped)
            ++stopped;

    qint64 now = 0;
    if (!repository_.currentTime(now, error))
        return false;
    title = QStringLiteral("值班交接 · %1").arg(timestamp(now));
    markdown = QStringLiteral("# %1\n\n未关闭工单 %2 单，其中停机 %3 单。以下为生成时的记录，后续进展以工单台账为准。\n")
                   .arg(title).arg(entries.size()).arg(stopped);
    for (const auto& entry : entries)
        markdown += handoverItem(entry);
    return true;
}

QString WorkOrderService::number(qint64 id)
{
    return QStringLiteral("WO-%1").arg(id, 6, 10, QLatin1Char('0'));
}

QString WorkOrderService::statusName(WorkStatus status)
{
    switch (status)
    {
    case WorkStatus::Reported:
        return QStringLiteral("待接单");
    case WorkStatus::InProgress:
        return QStringLiteral("处理中");
    case WorkStatus::PendingReview:
        return QStringLiteral("待复核");
    case WorkStatus::Closed:
        return QStringLiteral("已关闭");
    }
    return QStringLiteral("未知状态");
}

QString WorkOrderService::priorityName(WorkPriority priority)
{
    switch (priority)
    {
    case WorkPriority::Routine:
        return QStringLiteral("普通");
    case WorkPriority::Urgent:
        return QStringLiteral("紧急");
    case WorkPriority::Stopped:
        return QStringLiteral("停机");
    }
    return QStringLiteral("未知优先级");
}

QString WorkOrderService::actionName(WorkAction action)
{
    switch (action)
    {
    case WorkAction::Report:
        return QStringLiteral("登记故障");
    case WorkAction::Assign:
        return QStringLiteral("接单");
    case WorkAction::Record:
        return QStringLiteral("追加处理记录");
    case WorkAction::Submit:
        return QStringLiteral("提交复核");
    case WorkAction::Reject:
        return QStringLiteral("退回处理");
    case WorkAction::Verify:
        return QStringLiteral("验证并关闭");
    }
    return QStringLiteral("未知操作");
}
