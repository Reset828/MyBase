#include "workorderdetails.h"
#include "workorderservice.h"

#include <QAbstractListModel>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QDateTime>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QKeySequence>
#include <QLabel>
#include <QListView>
#include <QMenu>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QTabWidget>
#include <QTextBrowser>
#include <QTextDocument>
#include <QTextLayout>
#include <QTextOption>
#include <QUrl>
#include <QVBoxLayout>
#include <QtMath>

namespace
{
QString stamp(qint64 time)
{
    return QDateTime::fromMSecsSinceEpoch(time).toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}

QString duration(qint64 milliseconds)
{
    const auto minutes = milliseconds / 60000;
    if (minutes == 0)
        return QStringLiteral("不足 1 分钟");
    if (minutes < 60)
        return QStringLiteral("%1 分钟").arg(minutes);
    return QStringLiteral("%1 小时 %2 分钟").arg(minutes / 60).arg(minutes % 60);
}

// Only the links generated below are interactive. Treat all field values as plain text.
QString escaped(const QString& input)
{
    return input.toHtmlEscaped().replace(QLatin1Char('\n'), QStringLiteral("<br>"));
}

QString field(const QString& name, const QString& value)
{
    return QStringLiteral("<p class='label'>%1</p><p>%2</p>").arg(escaped(name), escaped(value));
}

QString summaryHtml(const WorkOrder& order, const QVector<WorkEvent>& events)
{
    QString html = QStringLiteral("<h2>%1</h2>").arg(escaped(order.equipment));
    html += QStringLiteral("<p class='meta'>故障码　%1　　报障时间　%2</p>")
                .arg(order.faultCode.isEmpty() ? QStringLiteral("未填写") : escaped(order.faultCode),
                     stamp(order.createdAt));
    html += QStringLiteral("<p class='meta'>报障人　%1　　处理人　%2</p>")
                .arg(escaped(order.reporter), order.owner.isEmpty() ? QStringLiteral("待接单") : escaped(order.owner));
    for (const auto& event : events)
    {
        if (event.action != WorkAction::Assign)
            continue;
        html += QStringLiteral("<p class='meta'>报障至接单　%1").arg(duration(event.time - order.createdAt));
        if (order.closedAt)
            html += QStringLiteral("　　报障至关闭　%1").arg(duration(order.closedAt - order.createdAt));
        html += QStringLiteral("</p>");
        break;
    }
    if (order.sourceId)
        html += QStringLiteral("<p class='meta'>参考工单　%1　·　可在历史案例中查看</p>")
                    .arg(WorkOrderService::number(order.sourceId));
    html += field(QStringLiteral("故障现象"), order.symptom);
    if (order.status == WorkStatus::InProgress && !events.isEmpty())
    {
        const WorkEvent& last = events.last();
        // Keep the return reason visible after the next shift adds more progress notes.
        if (!order.solution.isEmpty())
        {
            for (auto it = events.crbegin(); it != events.crend(); ++it)
            {
                if (it->action != WorkAction::Reject)
                    continue;
                html += QStringLiteral("<p class='warning'>复核退回　%1　·　%2</p><p>%3</p>")
                            .arg(escaped(it->actor), stamp(it->time), escaped(it->details));
                break;
            }
        }
        if (last.action == WorkAction::Record || (last.action == WorkAction::Assign && !last.details.isEmpty()))
            html += field(QStringLiteral("最新进展　·　") + last.actor + QStringLiteral("　") + stamp(last.time),
                          last.details);
    }
    if (!order.cause.isEmpty())
    {
        const bool returned = order.status == WorkStatus::InProgress;
        html += field(returned ? QStringLiteral("上次提交的根因") : QStringLiteral("故障根因"), order.cause);
        html += field(returned ? QStringLiteral("上次提交的方案") : QStringLiteral("处理方案"), order.solution);
    }
    if (order.status == WorkStatus::Closed)
    {
        html += field(QStringLiteral("验证结果　·　") + order.reviewer + QStringLiteral("　") + stamp(order.closedAt),
                      order.verification);
        if (!order.noteId)
            html += QStringLiteral("<p class='meta'>关联笔记已删除或加密。原工单及处理记录仍可查阅。</p>");
    }
    return html;
}

class EventModel final : public QAbstractListModel
{
public:
    using QAbstractListModel::QAbstractListModel;
    enum Role { ActionRole = Qt::UserRole, MetadataRole, DetailsRole };

    int rowCount(const QModelIndex& parent = {}) const override
    {
        return parent.isValid() ? 0 : events_.size();
    }

    QVariant data(const QModelIndex& index, int role) const override
    {
        if (!index.isValid() || index.model() != this || index.row() >= events_.size())
            return {};
        const auto& event = events_.at(events_.size() - 1 - index.row());
        switch (role)
        {
        case ActionRole:
            return static_cast<int>(event.action);
        case MetadataRole:
            return event.actor + QStringLiteral("  ·  ") + stamp(event.time);
        case DetailsRole:
            return event.details;
        case Qt::DisplayRole:
        case Qt::AccessibleTextRole:
            return WorkOrderService::actionName(event.action) + QStringLiteral("  ")
                   + data(index, MetadataRole).toString()
                   + (event.details.isEmpty() ? QString() : QLatin1Char('\n') + event.details);
        default:
            return {};
        }
    }

    void setEvents(const QVector<WorkEvent>& events, bool sameOrder)
    {
        // The repository returns the per-order event log in append order.
        if (sameOrder && events.size() > events_.size())
        {
            beginInsertRows({}, 0, events.size() - events_.size() - 1);
            events_ = events;
            endInsertRows();
            return;
        }
        beginResetModel();
        events_ = events;
        endResetModel();
    }

private:
    QVector<WorkEvent> events_;
};

// Use the same line layout for measuring and painting, including unbroken fault codes.
int textBlock(QPainter* painter, QString text, const QFont& font, const QColor& color,
              int top, int width)
{
    text.replace(QStringLiteral("\r\n"), QStringLiteral("\n"));
    text.replace(QLatin1Char('\n'), QChar::LineSeparator);
    QTextLayout layout(text, font);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);
    layout.beginLayout();
    qreal height = 0;
    for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine())
    {
        line.setLineWidth(width);
        line.setPosition(QPointF(0, height));
        height += line.height() + 2;
    }
    layout.endLayout();
    if (painter)
    {
        painter->setPen(color);
        layout.draw(painter, QPointF(42, top));
    }
    return top + qCeil(height);
}

class EventDelegate final : public QStyledItemDelegate
{
public:
    explicit EventDelegate(QListView* view) : QStyledItemDelegate(view), view_(view) {}

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        const int width = view_->viewport()->width();
        return {width, layoutEvent(nullptr, option, index, width)};
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        painter->save();
        painter->setClipRect(option.rect, Qt::IntersectClip);
        painter->translate(option.rect.topLeft());
        layoutEvent(painter, option, index, option.rect.width());
        painter->restore();
    }

private:
    static int layoutEvent(QPainter* painter, const QStyleOptionViewItem& option,
                           const QModelIndex& index, int width)
    {
        const auto action = static_cast<WorkAction>(index.data(EventModel::ActionRole).toInt());
        const bool returned = action == WorkAction::Reject;
        const QColor accent(returned ? "#B13B3F" : "#126B5B");
        QFont title(option.font);
        title.setWeight(QFont::DemiBold);
        if (painter)
        {
            const int height = option.rect.height();
            const int center = 13 + QFontMetrics(title).height() / 2;
            const bool selected = option.state.testFlag(QStyle::State_Selected);
            const bool hover = option.state.testFlag(QStyle::State_MouseOver);
            painter->setRenderHint(QPainter::Antialiasing);
            painter->setPen(QPen(QColor("#CEE2DB"), 2));
            painter->drawLine(22, index.row() == 0 ? center : 0, 22,
                              index.row() + 1 == index.model()->rowCount() ? center : height);
            painter->setPen(Qt::NoPen);
            painter->setBrush(returned ? QColor("#FCE7E7") : QColor("#DDF1EA"));
            painter->drawEllipse(QPoint(22, center), 8, 8);
            painter->setBrush(accent);
            painter->drawEllipse(QPoint(22, center), 4, 4);
            if (selected || returned || hover)
            {
                painter->setBrush(selected ? QColor("#DDF1EA")
                                           : returned ? QColor("#FFF2F2") : QColor("#F5F8F7"));
                painter->drawRoundedRect(QRect(34, 4, width - 43, height - 8), 6, 6);
            }
        }
        const int contentWidth = qMax(1, width - 60);
        int top = textBlock(painter, WorkOrderService::actionName(action), title, accent, 12, contentWidth);
        top = textBlock(painter, index.data(EventModel::MetadataRole).toString(), option.font,
                        QColor("#586F6B"), top + 1, contentWidth);
        const QString body = index.data(EventModel::DetailsRole).toString();
        if (!body.isEmpty())
            top = textBlock(painter, body, option.font, QColor("#192F2C"), top + 5, contentWidth);
        return top + 12;
    }

    QListView* view_;
};

QString relatedHtml(const WorkOrder& order, const QVector<WorkOrder>& cases)
{
    if (cases.isEmpty())
        return QStringLiteral("<p class='meta'>暂无同设备或同故障码的已关闭工单。</p>");
    QString html;
    for (const auto& item : cases)
    {
        QStringList reasons;
        if (item.id == order.sourceId)
            reasons << QStringLiteral("报障时参考");
        if (order.equipment.compare(item.equipment, Qt::CaseInsensitive) == 0)
            reasons << QStringLiteral("同设备");
        if (!order.faultCode.isEmpty() && order.faultCode.compare(item.faultCode, Qt::CaseInsensitive) == 0)
            reasons << QStringLiteral("同故障码");
        html += QStringLiteral("<h3>%1　%2</h3><p class='meta'>%3　·　%4　·　%5</p>")
                    .arg(escaped(item.equipment), escaped(item.faultCode), WorkOrderService::number(item.id),
                         stamp(item.closedAt), reasons.join(QStringLiteral(" / ")));
        html += field(QStringLiteral("故障现象"), item.symptom);
        html += field(QStringLiteral("故障根因"), item.cause);
        html += field(QStringLiteral("处理方案"), item.solution);
        html += field(QStringLiteral("验证结果"), item.verification);
        html += QStringLiteral("<p><a href='reuse:%1'>参考此单报障</a>").arg(item.id);
        if (item.noteId)
            html += QStringLiteral("　　 <a href='note:%1'>打开案例笔记</a>").arg(item.noteId);
        html += QStringLiteral("</p><hr>");
    }
    return html;
}

QTextBrowser* addPage(QTabWidget* tabs, const QString& title)
{
    auto* view = new QTextBrowser;
    view->setOpenLinks(false);
    view->setOpenExternalLinks(false);
    view->setStyleSheet(QStringLiteral("QTextBrowser {border: none; padding: 0; background: white;}"));
    view->document()->setDocumentMargin(16);
    view->document()->setDefaultStyleSheet(QStringLiteral(R"(
        p { color: #192F2C; margin: 5px 0 9px 0; line-height: 145%; }
        h2, h3 { color: #192F2C; margin: 4px 0 10px 0; }
        .label, .warning { color: #126B5B; font-weight: bold; margin: 16px 0 2px 0; }
        .warning { color: #B13B3F; }
        .meta { color: #586F6B; font-size: 12px; margin: 2px 0 5px 0; }
        a { color: #126B5B; }
    )"));
    tabs->addTab(view, title);
    return view;
}

void updatePage(QTextBrowser* browser, QString& previous, const QString& html, bool sameOrder)
{
    if (sameOrder && previous == html)
        return;
    const int position = sameOrder ? browser->verticalScrollBar()->value() : 0;
    previous = html;
    browser->setHtml(html);
    browser->verticalScrollBar()->setValue(position);
}
} // namespace

class WorkOrderTimeline final : public QListView
{
public:
    explicit WorkOrderTimeline(QWidget* parent) : QListView(parent), events_(new EventModel(this))
    {
        setModel(events_);
        setItemDelegate(new EventDelegate(this));
        setResizeMode(QListView::Adjust);
        setEditTriggers(QAbstractItemView::NoEditTriggers);
        setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        setSelectionMode(QAbstractItemView::SingleSelection);
        setMouseTracking(true);
        setAccessibleName(tr("工单处理时间轴，最新记录在前"));
        setToolTip(tr("选中记录后按 Ctrl+C 复制全文"));
        setStyleSheet(QStringLiteral("QListView {border: none; background: white;}"));
        auto* copy = new QAction(tr("复制处理记录"), this);
        copy->setShortcut(QKeySequence::Copy);
        copy->setShortcutContext(Qt::WidgetShortcut);
        addAction(copy);
        connect(copy, &QAction::triggered, this, [this] {
            if (currentIndex().isValid())
                QApplication::clipboard()->setText(currentIndex().data().toString());
        });
        setContextMenuPolicy(Qt::CustomContextMenu);
        connect(this, &QWidget::customContextMenuRequested, this, [this, copy](const QPoint& point) {
            const auto row = indexAt(point);
            if (!row.isValid())
                return;
            setCurrentIndex(row);
            QMenu menu(this);
            menu.addAction(copy);
            menu.exec(viewport()->mapToGlobal(point));
        });
    }

    void display(const QVector<WorkEvent>& events, bool sameOrder)
    {
        if (sameOrder && events_->rowCount() == events.size())
            return;
        // When new records arrive, keep the same text in view unless already at the top.
        QPersistentModelIndex anchor;
        if (sameOrder && verticalScrollBar()->value() > 0)
            anchor = indexAt(QPoint(1, 0));
        const int offset = anchor.isValid() ? visualRect(anchor).top() : 0;
        events_->setEvents(events, sameOrder);
        if (anchor.isValid())
        {
            doItemsLayout();
            verticalScrollBar()->setValue(verticalScrollBar()->value() + visualRect(anchor).top() - offset);
        }
        else
            scrollToTop();
    }

private:
    EventModel* events_;
};

WorkOrderDetails::WorkOrderDetails(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);
    auto* heading = new QHBoxLayout;
    number_ = new QLabel;
    number_->setObjectName(QStringLiteral("dialogTitle"));
    number_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    status_ = new QLabel;
    heading->addWidget(number_);
    heading->addStretch();
    heading->addWidget(status_);
    layout->addLayout(heading);
    tabs_ = new QTabWidget;
    tabs_->setDocumentMode(true);
    tabs_->setUsesScrollButtons(true);
    summary_ = addPage(tabs_, tr("工单详情"));
    history_ = new WorkOrderTimeline(tabs_);
    tabs_->addTab(history_, tr("处理记录"));
    related_ = addPage(tabs_, tr("历史案例"));
    layout->addWidget(tabs_, 1);
    actionHint_ = new QLabel;
    actionHint_->setTextFormat(Qt::PlainText);
    actionHint_->setWordWrap(true);
    actionHint_->setStyleSheet(QStringLiteral("color: #586F6B; font-size: 12px;"));
    actionHint_->hide();
    layout->addWidget(actionHint_);
    auto* actions = new QHBoxLayout;
    secondAction_ = new QPushButton;
    mainAction_ = new QPushButton;
    mainAction_->setObjectName(QStringLiteral("primaryButton"));
    actions->addStretch();
    actions->addWidget(secondAction_);
    actions->addWidget(mainAction_);
    layout->addLayout(actions);

    connect(related_, &QTextBrowser::anchorClicked, this, [this](const QUrl& link) {
        const qint64 id = link.path().toLongLong();
        if (id <= 0)
            return;
        if (link.scheme() == QStringLiteral("reuse"))
            emit reuseRequested(id);
        else if (link.scheme() == QStringLiteral("note"))
            emit openNoteRequested(id);
    });
    connect(mainAction_, &QPushButton::clicked, this, [this] {
        switch (current_.status)
        {
        case WorkStatus::Reported: emit actionRequested(WorkAction::Assign); break;
        case WorkStatus::InProgress: emit actionRequested(WorkAction::Submit); break;
        case WorkStatus::PendingReview: emit actionRequested(WorkAction::Verify); break;
        case WorkStatus::Closed:
            if (current_.noteId)
                emit openNoteRequested(current_.noteId);
            else
                emit reuseRequested(current_.id);
            break;
        }
    });
    connect(secondAction_, &QPushButton::clicked, this, [this] {
        if (current_.status == WorkStatus::InProgress)
            emit actionRequested(WorkAction::Record);
        else if (current_.status == WorkStatus::PendingReview)
            emit actionRequested(WorkAction::Reject);
        else if (current_.status == WorkStatus::Closed)
            emit reuseRequested(current_.id);
    });
}

void WorkOrderDetails::setOperatorName(const QString& name)
{
    operatorName_ = name;
    if (current_.id > 0)
        updateActions();
}

void WorkOrderDetails::display(const WorkOrder& order, const QVector<WorkEvent>& events,
                               const QVector<WorkOrder>& cases)
{
    const bool sameOrder = current_.id > 0 && current_.id == order.id;
    current_ = order;
    number_->setText(WorkOrderService::number(order.id));
    status_->setText(WorkOrderService::priorityName(order.priority) + QStringLiteral("　·　")
                     + WorkOrderService::statusName(order.status));
    const bool stopped = order.priority == WorkPriority::Stopped && order.status != WorkStatus::Closed;
    status_->setStyleSheet(QStringLiteral("font-weight: bold; padding: 5px 10px; border-radius: 6px; ")
                           + (stopped ? QStringLiteral("color: #B13B3F; background: #FCE7E7;")
                                      : QStringLiteral("color: #126B5B; background: #DDF1EA;")));
    if (!sameOrder)
        tabs_->setCurrentIndex(0);
    updatePage(summary_, lastSummary_, summaryHtml(order, events), sameOrder);
    history_->display(events, sameOrder);
    updatePage(related_, lastRelated_, relatedHtml(order, cases), sameOrder);
    tabs_->setTabText(1, tr("处理记录 %1").arg(events.size()));
    tabs_->setTabText(2, tr("历史案例 %1").arg(cases.size()));
    updateActions();
}

void WorkOrderDetails::updateActions()
{
    QString secondary;
    WorkAction primaryAction = WorkAction::Assign;
    WorkAction secondaryAction = WorkAction::Record;
    switch (current_.status)
    {
    case WorkStatus::Reported:
        mainAction_->setText(tr("接单"));
        break;
    case WorkStatus::InProgress:
        mainAction_->setText(tr("提交复核"));
        primaryAction = WorkAction::Submit;
        secondary = tr("追加处理记录");
        break;
    case WorkStatus::PendingReview:
        mainAction_->setText(tr("验证并关闭"));
        primaryAction = WorkAction::Verify;
        secondary = tr("退回处理");
        secondaryAction = WorkAction::Reject;
        break;
    case WorkStatus::Closed:
        mainAction_->setText(current_.noteId ? tr("打开案例笔记") : tr("参考此单报障"));
        if (current_.noteId)
            secondary = tr("参考此单报障");
        break;
    }
    secondAction_->setText(secondary);
    secondAction_->setVisible(!secondary.isEmpty());
    secondAction_->setStyleSheet(current_.status == WorkStatus::PendingReview
        ? QStringLiteral("QPushButton:enabled {color: #B13B3F; border-color: #EBCACB;}") : QString());
    QString primaryReason;
    QString secondaryReason;
    const bool closed = current_.status == WorkStatus::Closed;
    mainAction_->setEnabled(closed
                            || WorkOrderService::checkOperator(current_, primaryAction, operatorName_, primaryReason));
    secondAction_->setEnabled(closed || secondary.isEmpty()
                              || WorkOrderService::checkOperator(current_, secondaryAction, operatorName_,
                                                                 secondaryReason));
    mainAction_->setToolTip(primaryReason);
    secondAction_->setToolTip(secondaryReason);
    actionHint_->setText(primaryReason.isEmpty() ? secondaryReason : primaryReason);
    actionHint_->setVisible(!actionHint_->text().isEmpty());
}
