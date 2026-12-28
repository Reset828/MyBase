#include "workoverview.h"

#include "workorderservice.h"
#include "workoverviewdata.h"

#include <QAbstractButton>
#include <QBoxLayout>
#include <QDateTime>
#include <QFrame>
#include <QIcon>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QStringList>
#include <QTextDocument>
#include <QToolTip>

namespace
{
const QColor ink("#192F2C");
const QColor muted("#586F6B");
const QColor green("#126B5B");
const QColor blue("#497CB4");
const QColor red("#B13B3F");

QLabel* label(const QString& text, const QString& style = {})
{
    auto* result = new QLabel(text);
    result->setTextFormat(Qt::PlainText);
    result->setAttribute(Qt::WA_TransparentForMouseEvents);
    if (!style.isEmpty())
        result->setStyleSheet(style);
    return result;
}

QVBoxLayout* section(QBoxLayout* parent, const QString& title, QWidget* extra = nullptr)
{
    auto* panel = new QFrame;
    panel->setObjectName(QStringLiteral("overviewSection"));
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(4);
    auto* header = new QHBoxLayout;
    header->addWidget(label(title, QStringLiteral("font-size:15px;font-weight:bold;")));
    header->addStretch();
    if (extra)
        header->addWidget(extra);
    layout->addLayout(header);
    parent->addWidget(panel);
    return layout;
}
} // namespace

// Dates and values come from the same snapshot as the queue. Never invent
// days from the workstation clock when a query is pending or has failed.
class WorkOverview::Trend final : public QWidget
{
public:
    explicit Trend(QLabel* legend) : legend_(legend)
    {
        setMouseTracking(true);
        setMinimumSize(325, 124);
        setAccessibleName(tr("近七日报障和关闭工单数"));
    }

    void setDays(const QVector<WorkDay>& days)
    {
        days_ = days;
        maximum_ = 0;
        qint64 reported = 0;
        qint64 closed = 0;
        QStringList description;
        for (const auto& day : days_)
        {
            maximum_ = qMax<qint64>(maximum_, qMax(day.reported, day.closed));
            reported += day.reported;
            closed += day.closed;
            description.append(values(day));
        }
        const QString legend = QStringLiteral("<span style='color:#126B5B'>■ 报障 %1</span>"
                                              "　　 <span style='color:#497CB4'>■ 关闭 %2</span>")
                                   .arg(reported).arg(closed);
        legend_->setText(days_.isEmpty() ? QString() : legend);
        setAccessibleDescription(description.join(QLatin1Char('\n')));
        if (hovered_ >= 0)
            QToolTip::hideText();
        hovered_ = -1;
        update();
    }

private:
    static QString values(const WorkDay& day)
    {
        return tr("%1　报障 %2 单　关闭 %3 单")
            .arg(day.date.toString(QStringLiteral("MM-dd"))).arg(day.reported).arg(day.closed);
    }

    QRectF chart() const
    {
        const int inset = fontMetrics().horizontalAdvance(QString::number(scaleTop())) + 10;
        return QRectF(rect()).adjusted(inset, 14, -3, -fontMetrics().height() - 6);
    }

    qint64 scaleTop() const
    {
        return qMax<qint64>(2, maximum_ + maximum_ % 2);
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        const QRectF area = chart();
        const int index = days_.isEmpty() || !area.contains(event->pos()) ? -1
            : qMin(days_.size() - 1, int((event->x() - area.left()) * days_.size() / area.width()));
        if (index == hovered_)
            return;
        hovered_ = index;
        if (index < 0)
            QToolTip::hideText();
        else
            QToolTip::showText(event->globalPos(), values(days_.at(index)), this);
        update();
    }

    void leaveEvent(QEvent*) override
    {
        if (hovered_ >= 0)
            QToolTip::hideText();
        hovered_ = -1;
        update();
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setPen(muted);
        if (days_.isEmpty())
        {
            p.drawText(rect(), Qt::AlignCenter, tr("暂无趋势数据"));
            return;
        }
        const QRectF area = chart();
        const qreal column = area.width() / days_.size();
        const qreal bar = qMin<qreal>(16, column * 0.26);
        if (hovered_ >= 0)
            p.fillRect(QRectF(area.left() + hovered_ * column, area.top(), column, area.height()), QColor("#F1F7F5"));
        for (int i = 0; i <= 2; ++i)
        {
            const qreal y = area.bottom() - area.height() * i / 2;
            p.setPen(QColor("#E3ECE9"));
            p.drawLine(QPointF(area.left(), y), QPointF(area.right(), y));
            p.setPen(muted);
            p.drawText(QRectF(0, y - 12, area.left() - 8, 24), Qt::AlignRight | Qt::AlignVCenter,
                       QString::number(scaleTop() * i / 2));
        }
        for (int i = 0; i < days_.size(); ++i)
        {
            const auto& day = days_.at(i);
            const qreal x = area.left() + column * (i + 0.5);
            const qreal unit = area.height() / scaleTop();
            const auto drawBar = [&](qreal left, int count, const QColor& color) {
                if (count > 0)
                {
                    const qreal h = qMax<qreal>(1, count * unit);
                    p.fillRect(QRectF(left, area.bottom() - h, bar, h), color);
                }
            };
            drawBar(x - bar - 1.5, day.reported, green);
            drawBar(x + 1.5, day.closed, blue);
            p.setPen(i == hovered_ ? green : muted);
            p.drawText(QRectF(x - column / 2, area.bottom() + 5, column, fontMetrics().height()),
                       Qt::AlignCenter, day.date.toString(QStringLiteral("M/d")));
        }
        if (!maximum_)
        {
            const QString text = tr("近七天暂无报障或关闭记录");
            const int span = fontMetrics().horizontalAdvance(text) + 22;
            const QRectF box(area.center().x() - span / 2, area.center().y() - 14, span, 28);
            p.fillRect(box, Qt::white);
            p.drawText(box, Qt::AlignCenter, text);
        }
    }

    QLabel* legend_;
    QVector<WorkDay> days_;
    qint64 maximum_ = 0;
    int hovered_ = -1;
};

// A fixed number of reusable rows keeps keyboard focus stable on refresh.
class WorkOverview::Entry final : public QAbstractButton
{
public:
    explicit Entry(bool compact) : compact_(compact)
    {
        setCursor(Qt::PointingHandCursor);
        setFocusPolicy(Qt::StrongFocus);
        setFixedHeight(compact ? fontMetrics().height() + 16 : fontMetrics().height() * 2 + 28);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        hide();
    }

    void bind(qint64 id, const QString& title, const QString& detail, const QString& trailing, const QColor& color)
    {
        if (id != orderId)
            setDown(false);
        orderId = id;
        title_ = title;
        detail_ = detail;
        trailing_ = trailing;
        color_ = color;
        setAccessibleName(title + QStringLiteral("　") + detail + QStringLiteral("　") + trailing);
        setToolTip(Qt::convertFromPlainText(accessibleName(), Qt::WhiteSpaceNormal));
        show();
        update();
    }

    qint64 orderId = 0;

private:
    void enterEvent(QEvent* event) override
    {
        QAbstractButton::enterEvent(event);
        update();
    }

    void leaveEvent(QEvent* event) override
    {
        QAbstractButton::leaveEvent(event);
        update();
    }

    void paintEvent(QPaintEvent*) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QColor("#E8EFED"));
        p.drawLine(4, 0, width() - 4, 0);
        if (underMouse() || hasFocus() || isDown())
        {
            p.setPen(hasFocus() ? QPen(green) : QPen(Qt::NoPen));
            p.setBrush(isDown() ? QColor("#DDF1EA") : QColor("#F1F7F5"));
            p.drawRoundedRect(rect().adjusted(1, 1, -1, -1), 6, 6);
        }
        const int line = fontMetrics().height();
        const int y = compact_ ? height() / 2 : height() / 2 - line / 2 - 3;
        const int end = width() - 8;
        p.setPen(Qt::NoPen);
        p.setBrush(color_);
        p.drawEllipse(QPoint(10, y), 4, 4);
        const int tail = end - fontMetrics().horizontalAdvance(trailing_);
        p.setPen(compact_ ? muted : color_);
        p.drawText(QRect(tail, y - line / 2, end - tail, line), Qt::AlignVCenter | Qt::AlignRight, trailing_);
        const auto draw = [&](int x, int center, int space, const QString& text, const QColor& color) {
            if (space <= 0)
                return;
            p.setPen(color);
            p.drawText(QRect(x, center - line / 2, space, line), Qt::AlignVCenter | Qt::AlignLeft,
                       p.fontMetrics().elidedText(text, Qt::ElideRight, space));
        };
        QFont heading(font());
        heading.setWeight(QFont::DemiBold);
        p.setFont(heading);
        const int titleWidth = compact_ ? qMin(p.fontMetrics().horizontalAdvance(title_), (tail - 36) / 2) : tail - 32;
        draw(24, y, titleWidth, title_, ink);
        p.setFont(font());
        if (compact_)
            draw(34 + titleWidth, y, tail - titleWidth - 42, detail_, muted);
        else
            draw(24, y + line + 6, end - 24, detail_, muted);
    }

    bool compact_;
    QString title_, detail_, trailing_;
    QColor color_;
};

WorkOverview::WorkOverview(QWidget* parent) : QWidget(parent)
{
    setStyleSheet(QStringLiteral(R"(
        QWidget#overviewBody { background: #F5F8F7; }
        QFrame#overviewSection, QPushButton#overviewMetric {
            background: white; border: 1px solid #DDE7E4; border-radius: 9px;
        }
        QPushButton#overviewMetric { padding: 0; }
        QPushButton#overviewMetric:hover, QPushButton#overviewMetric:focus {
            border-color: #126B5B; background: #F4FCF9;
        }
        QPushButton#overviewMetric:pressed { background: #DDF1EA; }
    )"));
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    outer->addWidget(scroll);
    auto* body = new QWidget;
    body->setObjectName(QStringLiteral("overviewBody"));
    auto* layout = new QVBoxLayout(body);
    layout->setContentsMargins(20, 14, 20, 16);
    layout->setSpacing(14);
    auto* header = new QHBoxLayout;
    header->addWidget(label(tr("值班概览"), QStringLiteral("font-size:20px;font-weight:bold;")));
    date_ = label({}, QStringLiteral("color:#586F6B;padding-left:8px;"));
    header->addWidget(date_);
    header->addStretch();
    auto* handover = new QPushButton(tr("交接班清单"));
    auto* report = new QPushButton(tr("＋ 登记故障"));
    report->setObjectName(QStringLiteral("primaryButton"));
    header->addWidget(handover);
    header->addWidget(report);
    connect(handover, &QPushButton::clicked, this, &WorkOverview::handoverRequested);
    connect(report, &QPushButton::clicked, this, &WorkOverview::reportRequested);
    layout->addLayout(header);

    auto* metrics = new QHBoxLayout;
    metrics->setSpacing(10);
    layout->addLayout(metrics);
    const auto addMetric = [this, metrics](int index, const QString& name, const QColor& color,
                                            int status, int priority = -1, bool mine = false) {
        auto* button = new QPushButton;
        button->setObjectName(QStringLiteral("overviewMetric"));
        button->setAccessibleName(name);
        button->setCursor(Qt::PointingHandCursor);
        auto* column = new QVBoxLayout(button);
        column->setContentsMargins(13, 10, 13, 9);
        column->setSpacing(1);
        auto* row = new QHBoxLayout;
        row->addWidget(label(name, QStringLiteral("color:#435D57;")));
        row->addStretch();
        row->addWidget(label(QStringLiteral("›"), QStringLiteral("color:#748F88;font-size:16px;")));
        column->addLayout(row);
        counts_[index] = label(QStringLiteral("—"), QStringLiteral("font-size:25px;font-weight:bold;color:%1;").arg(color.name()));
        column->addWidget(counts_[index]);
        button->setMinimumSize(column->minimumSize() + QSize(2, 6));
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
        connect(button, &QPushButton::clicked, this, [this, status, priority, mine] {
            emit queueRequested(status, priority, mine);
        });
        metrics->addWidget(button, 1);
    };
    addMetric(0, WorkOrderService::statusName(WorkStatus::Reported), QColor("#955A10"), static_cast<int>(WorkStatus::Reported));
    addMetric(1, WorkOrderService::statusName(WorkStatus::InProgress), blue, static_cast<int>(WorkStatus::InProgress));
    addMetric(2, WorkOrderService::statusName(WorkStatus::PendingReview), QColor("#754D9B"), static_cast<int>(WorkStatus::PendingReview));
    addMetric(3, tr("停机未结"), red, -2, static_cast<int>(WorkPriority::Stopped));
    addMetric(4, tr("我在处理"), green, static_cast<int>(WorkStatus::InProgress), -1, true);

    columns_ = new QHBoxLayout;
    columns_->setSpacing(14);
    layout->addLayout(columns_, 1);
    auto* queue = new QPushButton(tr("全部未结工单  ›"));
    queue->setStyleSheet(QStringLiteral("QPushButton { color:#126B5B; border:0; padding:4px 8px; }"
                                        "QPushButton:focus { background:#DDF1EA; }"));
    connect(queue, &QPushButton::clicked, this, [this] { emit queueRequested(-2, -1, false); });
    auto* focus = section(columns_, tr("优先处理"), queue);
    const auto addEntries = [this](auto& entries, QVBoxLayout* panel, bool compact) {
        for (auto*& entry : entries)
        {
            entry = new Entry(compact);
            panel->addWidget(entry);
            connect(entry, &QAbstractButton::clicked, this, [this, entry] { emit orderRequested(entry->orderId); });
        }
    };
    addEntries(focus_, focus, false);
    noOrders_ = new QWidget;
    auto* empty = new QVBoxLayout(noOrders_);
    empty->setAlignment(Qt::AlignCenter);
    auto* image = label({});
    image->setPixmap(QIcon(QStringLiteral(":/mybase/art/maintenance.svg")).pixmap(192, 114));
    empty->addWidget(image, 0, Qt::AlignCenter);
    empty->addWidget(label(tr("当前没有未结工单"), QStringLiteral("font-weight:bold;")), 0, Qt::AlignCenter);
    empty->addWidget(label(tr("发现设备异常时，点击「登记故障」创建工单。"),
                           QStringLiteral("color:#586F6B;")), 0, Qt::AlignCenter);
    focus->addWidget(noOrders_, 1);
    noOrders_->hide();
    focus->addStretch();

    auto* right = new QVBoxLayout;
    right->setSpacing(14);
    columns_->addLayout(right);
    columns_->setStretch(0, 11);
    columns_->setStretch(1, 10);
    auto* legend = label({});
    legend->setTextFormat(Qt::RichText);
    auto* chart = section(right, tr("近七天工单趋势"), legend);
    trend_ = new Trend(legend);
    chart->addWidget(trend_, 1);
    auto* activity = section(right, tr("班组动态"));
    addEntries(recent_, activity, true);
    noActivity_ = label(tr("登记、接单和复核记录将在这里显示。"), QStringLiteral("color:#586F6B;"));
    noActivity_->setAlignment(Qt::AlignCenter);
    noActivity_->setMinimumHeight(72);
    activity->addWidget(noActivity_, 1);
    noActivity_->hide();
    activity->addStretch();
    right->setStretch(0, 4);
    right->setStretch(1, 5);
    scroll->setWidget(body);
}

void WorkOverview::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    columns_->setDirection(event->size().width() < 870 ? QBoxLayout::TopToBottom : QBoxLayout::LeftToRight);
}

void WorkOverview::display(const WorkOverviewData& data)
{
    date_->setText(data.days.isEmpty() ? QString() : data.days.last().date.toString(QStringLiteral("yyyy 年 M 月 d 日")));
    const int counts[] = {data.pending, data.active, data.review, data.stopped, data.mine};
    for (std::size_t i = 0; i < counts_.size(); ++i)
    {
        counts_[i]->setText(QString::number(counts[i]));
        auto* metric = counts_[i]->parentWidget();
        metric->setAccessibleDescription(tr("%1 单").arg(counts[i]));
        metric->setMinimumSize(metric->layout()->minimumSize() + QSize(2, 6));
    }
    trend_->setDays(data.days);
    noOrders_->setVisible(data.focus.isEmpty());
    noActivity_->setVisible(data.recent.isEmpty());
    for (int i = 0; i < int(focus_.size()); ++i)
    {
        if (i >= data.focus.size())
        {
            focus_[i]->hide();
            continue;
        }
        const auto& order = data.focus.at(i);
        const auto color = order.priority == WorkPriority::Stopped ? red
            : order.priority == WorkPriority::Urgent ? QColor("#955A10") : muted;
        const QString title = order.faultCode.isEmpty() ? order.equipment : order.equipment + QStringLiteral("  /  ") + order.faultCode;
        focus_[i]->bind(order.id, title, WorkOrderService::number(order.id) + QStringLiteral("　") + order.symptom.simplified(),
                        WorkOrderService::priorityName(order.priority) + QStringLiteral(" · ") + WorkOrderService::statusName(order.status), color);
    }
    for (int i = 0; i < int(recent_.size()); ++i)
    {
        if (i >= data.recent.size())
        {
            recent_[i]->hide();
            continue;
        }
        const auto& item = data.recent.at(i);
        const auto stamp = QDateTime::fromMSecsSinceEpoch(item.time).toString(QStringLiteral("MM-dd HH:mm"));
        recent_[i]->bind(item.orderId, item.equipment, WorkOrderService::actionName(item.action) + QStringLiteral(" · ") + item.actor,
                         stamp, item.action == WorkAction::Reject ? red : green);
    }
}
