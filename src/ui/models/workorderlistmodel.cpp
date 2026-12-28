#include "workorderlistmodel.h"
#include "workorderservice.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QDateTime>
#include <QFont>
#include <QKeySequence>
#include <QListView>
#include <QPainter>
#include <QPen>
#include <QScrollBar>
#include <QSet>
#include <QStringList>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QStyleOptionViewItem>
#include <QToolTip>
#include <QVariant>
#include <algorithm>

namespace
{
enum Roles
{
    EquipmentRole = Qt::UserRole + 1,
    FaultCodeRole,
    PriorityRole,
    StatusRole,
    SymptomRole,
    OwnerRole,
    UpdatedRole
};

bool sameSummary(const WorkOrder& a, const WorkOrder& b)
{
    return a.equipment == b.equipment && a.faultCode == b.faultCode && a.priority == b.priority
        && a.status == b.status && a.symptom == b.symptom && a.owner == b.owner
        && a.reporter == b.reporter && a.updatedAt == b.updatedAt && a.revision == b.revision;
}

struct LabelColors
{
    QColor ink;
    QColor paper;
};

LabelColors priorityColors(WorkPriority priority)
{
    switch (priority)
    {
    case WorkPriority::Stopped:
        return {QColor("#AC3038"), QColor("#FCE7E7")};
    case WorkPriority::Urgent:
        return {QColor("#92500D"), QColor("#FFEDCF")};
    default:
        return {QColor("#526B65"), QColor("#EEF3F1")};
    }
}

LabelColors statusColors(WorkStatus status)
{
    switch (status)
    {
    case WorkStatus::Reported:
        return {QColor("#87581E"), QColor("#FFF2D9")};
    case WorkStatus::InProgress:
        return {QColor("#285CA2"), QColor("#E6F0FF")};
    case WorkStatus::PendingReview:
        return {QColor("#70469B"), QColor("#F2EAFB")};
    default:
        return {QColor("#126B5B"), QColor("#DCF2E9")};
    }
}

// 从右向左排布标记，给设备编号和故障码留出剩余宽度。
void drawBadge(QPainter* painter, QRect& line, const QString& text, const LabelColors& colors)
{
    const int width = painter->fontMetrics().horizontalAdvance(text) + 14;
    const QRect badge(line.right() - width + 1, line.top(), width, line.height());
    painter->setPen(Qt::NoPen);
    painter->setBrush(colors.paper);
    painter->drawRoundedRect(badge, 5, 5);
    painter->setPen(colors.ink);
    painter->drawText(badge, Qt::AlignCenter, text);
    line.setRight(badge.left() - 6);
}

void drawElided(QPainter* painter, const QRect& line, const QString& text,
                Qt::TextElideMode mode = Qt::ElideRight)
{
    if (line.width() > 0)
        painter->drawText(line, Qt::AlignLeft | Qt::AlignVCenter,
                          painter->fontMetrics().elidedText(text, mode, line.width()));
}

class WorkOrderDelegate final : public QStyledItemDelegate
{
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex&) const override
    {
        return QSize(220, option.fontMetrics.height() * 3 + 38);
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        painter->save();
        painter->setClipRect(option.rect, Qt::IntersectClip);
        const bool selected = option.state.testFlag(QStyle::State_Selected);
        const bool hover = option.state.testFlag(QStyle::State_MouseOver);
        const QColor accent("#126B5B");
        const QColor ink("#192F2C");
        const QColor muted("#586F6B");
        const QRect tile = option.rect.adjusted(4, 2, -4, -2);
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setPen(option.state.testFlag(QStyle::State_HasFocus) ? QPen(accent) : QPen(Qt::NoPen));
        painter->setBrush(selected ? QColor("#E3F3ED") : hover ? QColor("#F5F8F7") : QColor("#FFFFFF"));
        painter->drawRoundedRect(tile, 7, 7);
        if (selected)
            painter->fillRect(tile.left(), tile.top() + 12, 3, tile.height() - 24, accent);
        else if (!hover)
            painter->fillRect(tile.left() + 12, tile.bottom() + 2, tile.width() - 24, 1, QColor("#EDF2F0"));

        const int height = option.fontMetrics.height();
        const QRect area = tile.adjusted(12, 9, -12, -9);
        QRect top(area.left(), area.top(), area.width(), height + 4);
        const QRect middle(area.left(), top.bottom() + 7, area.width(), height);
        QRect bottom(area.left(), area.bottom() - height + 1, area.width(), height);
        const auto priority = static_cast<WorkPriority>(index.data(PriorityRole).toInt());
        const auto status = static_cast<WorkStatus>(index.data(StatusRole).toInt());
        QFont caption(option.font);
        if (caption.pixelSize() > 12)
            caption.setPixelSize(caption.pixelSize() - 1);
        painter->setFont(caption);
        drawBadge(painter, top, WorkOrderService::statusName(status), statusColors(status));
        drawBadge(painter, top, WorkOrderService::priorityName(priority), priorityColors(priority));
        QFont heading(option.font);
        heading.setWeight(QFont::DemiBold);
        painter->setFont(heading);
        painter->setPen(selected ? accent : ink);
        // Reserve room for the diagnostic code even with a long equipment identifier.
        const QString equipment = index.data(EquipmentRole).toString();
        const QString code = index.data(FaultCodeRole).toString();
        if (!code.isEmpty() && top.width() > 0)
        {
            const int half = top.width() / 2;
            const int codeWidth = qMin(half, painter->fontMetrics().horizontalAdvance(code));
            const int nameWidth = qMin(top.width() - codeWidth - 12,
                                       painter->fontMetrics().horizontalAdvance(equipment));
            QRect nameArea = top;
            nameArea.setWidth(nameWidth);
            drawElided(painter, nameArea, equipment, Qt::ElideMiddle);
            top.setLeft(nameArea.right() + 12);
            painter->setFont(caption);
            painter->setPen(muted);
            drawElided(painter, top, code, Qt::ElideMiddle);
        }
        else
            drawElided(painter, top, equipment, Qt::ElideMiddle);
        painter->setFont(option.font);
        painter->setPen(ink);
        drawElided(painter, middle, index.data(SymptomRole).toString());
        painter->setFont(caption);
        painter->setPen(muted);
        const QString updated = index.data(UpdatedRole).toString();
        painter->drawText(bottom, Qt::AlignVCenter | Qt::AlignRight, updated);
        bottom.setRight(bottom.right() - painter->fontMetrics().horizontalAdvance(updated) - 8);
        const QString number = WorkOrderService::number(index.data(Qt::UserRole).toLongLong());
        const int numberWidth = painter->fontMetrics().horizontalAdvance(number);
        if (bottom.width() > numberWidth + 32)
            drawElided(painter, bottom, number + QStringLiteral("  ·  ") + index.data(OwnerRole).toString());
        else
            drawElided(painter, bottom, number, Qt::ElideMiddle);
        painter->restore();
    }
};
} // namespace

WorkOrderListModel::WorkOrderListModel(QObject* parent) : QAbstractListModel(parent)
{
}

void WorkOrderListModel::configureView(QListView* view)
{
    view_ = view;
    view->setModel(this);
    view->setItemDelegate(new WorkOrderDelegate(view));
    view->setAccessibleName(tr("工单列表"));
    view->setMouseTracking(true);
    view->setUniformItemSizes(true);
    view->setSelectionMode(QAbstractItemView::SingleSelection);
    view->setEditTriggers(QAbstractItemView::NoEditTriggers);
    view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view->setResizeMode(QListView::Adjust);

    auto* copy = new QAction(tr("复制工单号"), view);
    copy->setShortcut(QKeySequence::Copy);
    copy->setShortcutContext(Qt::WidgetShortcut);
    view->addAction(copy);
    view->setContextMenuPolicy(Qt::ActionsContextMenu);
    connect(copy, &QAction::triggered, view, [view] {
        const QModelIndex index = view->currentIndex();
        if (!index.isValid())
            return;
        const QString number = WorkOrderService::number(index.data(Qt::UserRole).toLongLong());
        QApplication::clipboard()->setText(number);
        const QPoint center = view->visualRect(index).intersected(view->viewport()->rect()).center();
        QToolTip::showText(view->viewport()->mapToGlobal(center), tr("已复制 %1").arg(number), view);
    });
}

void WorkOrderListModel::setOrders(QVector<WorkOrder> orders)
{
    const bool sameSequence = std::equal(orders.cbegin(), orders.cend(), orders_.cbegin(), orders_.cend(),
                                         [](const WorkOrder& a, const WorkOrder& b) { return a.id == b.id; });
    if (!sameSequence)
    {
        // Anchor the visible selection, or the first visible row if the user scrolled away.
        QPersistentModelIndex anchor;
        int offset = 0;
        if (view_ && view_->isVisible())
        {
            QModelIndex candidate = view_->currentIndex();
            if (!view_->visualRect(candidate).intersects(view_->viewport()->rect()))
                candidate = view_->indexAt(QPoint(1, 1));
            anchor = candidate;
            offset = view_->visualRect(candidate).top();
        }
        reconcileRows(orders);
        if (view_ && anchor.isValid())
        {
            view_->doItemsLayout();
            auto* scroll = view_->verticalScrollBar();
            scroll->setValue(scroll->value() + view_->visualRect(anchor).top() - offset);
        }
    }
    for (int row = 0; row < orders.size(); ++row)
    {
        if (sameSummary(orders_.at(row), orders.at(row)))
            continue;
        orders_[row] = orders.at(row);
        emit dataChanged(index(row), index(row));
    }
}

void WorkOrderListModel::reconcileRows(const QVector<WorkOrder>& page)
{
    QSet<qint64> wanted;
    for (const auto& order : page)
        wanted.insert(order.id);
    for (int last = orders_.size() - 1; last >= 0; --last)
    {
        if (wanted.contains(orders_.at(last).id))
            continue;
        int first = last;
        while (first > 0 && !wanted.contains(orders_.at(first - 1).id))
            --first;
        beginRemoveRows({}, first, last);
        orders_.remove(first, last - first + 1);
        endRemoveRows();
        last = first;
    }

    // The query returns a unique, bounded page in its final display order.
    // Keep the matched prefix intact and move surviving rows only towards the front.
    for (int row = 0; row < page.size(); ++row)
    {
        if (row < orders_.size() && orders_.at(row).id == page.at(row).id)
            continue;
        const int source = rowForId(page.at(row).id);
        if (source > row)
        {
            beginMoveRows({}, source, source, {}, row);
            orders_.move(source, row);
            endMoveRows();
            continue;
        }
        int last = row;
        while (last + 1 < page.size() && rowForId(page.at(last + 1).id) < 0)
            ++last;
        beginInsertRows({}, row, last);
        for (int i = row; i <= last; ++i)
            orders_.insert(i, page.at(i));
        endInsertRows();
        row = last;
    }
}

int WorkOrderListModel::rowForId(qint64 id) const
{
    for (int row = 0; row < orders_.size(); ++row)
        if (orders_.at(row).id == id)
            return row;
    return -1;
}

bool WorkOrderListModel::hasRevision(qint64 id, int revision) const
{
    const int row = rowForId(id);
    return row >= 0 && orders_.at(row).revision == revision;
}

int WorkOrderListModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : orders_.size();
}

QVariant WorkOrderListModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid() || index.model() != this || index.column() != 0 || index.row() >= rowCount())
        return {};
    const WorkOrder& order = orders_.at(index.row());
    switch (role)
    {
    case Qt::UserRole:
        return order.id;
    case EquipmentRole:
        return order.equipment;
    case FaultCodeRole:
        return order.faultCode;
    case PriorityRole:
        return static_cast<int>(order.priority);
    case StatusRole:
        return static_cast<int>(order.status);
    case SymptomRole:
        return order.symptom.simplified();
    case OwnerRole:
        return order.owner.isEmpty() ? tr("报障人 %1").arg(order.reporter) : order.owner;
    case UpdatedRole:
        return QDateTime::fromMSecsSinceEpoch(order.updatedAt).toString(QStringLiteral("MM-dd HH:mm"));
    case Qt::DisplayRole:
    case Qt::AccessibleTextRole:
        return QStringList{WorkOrderService::number(order.id), order.equipment, order.faultCode,
                           WorkOrderService::priorityName(order.priority), WorkOrderService::statusName(order.status),
                           order.symptom.simplified(), data(index, OwnerRole).toString(),
                           data(index, UpdatedRole).toString()}.join(QLatin1Char(' '));
    case Qt::ToolTipRole:
        return QStringLiteral("<qt>%1<br>%2</qt>")
            .arg(data(index, Qt::DisplayRole).toString().toHtmlEscaped(),
                 tr("Ctrl+C 复制工单号"));
    default:
        return {};
    }
}
