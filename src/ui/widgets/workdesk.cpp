#include "workdesk.h"

#include "workdeskcontroller.h"
#include "workorderboard.h"
#include "workorderservice.h"
#include "workoverview.h"

#include <QApplication>
#include <QButtonGroup>
#include <QFrame>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QPushButton>
#include <QStackedWidget>
#include <QTime>
#include <QTimer>
#include <QVBoxLayout>
#include <utility>

WorkDesk::WorkDesk(WorkOrderService& service, NoteManager& notes, std::shared_ptr<const IWorkDeskReader> reader,
                   QWidget* parent)
    : QWidget(parent), account_(service.operatorName()),
      controller_(new WorkDeskController(std::move(reader), this)), pages_(new QStackedWidget),
      overview_(new WorkOverview), board_(new WorkOrderBoard(service, notes)), timer_(new QTimer(this))
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(buildNavigation());
    notice_ = buildNotice();
    layout->addWidget(notice_);
    notice_->hide();
    pages_->addWidget(overview_);
    pages_->addWidget(board_);
    layout->addWidget(pages_, 1);

    connect(overview_, &WorkOverview::queueRequested, this, [this](int status, int priority, bool mine) {
        selectPage(board_);
        board_->openQueue(status, priority, mine);
    });
    connect(overview_, &WorkOverview::orderRequested, this, &WorkDesk::openOrder);
    connect(overview_, &WorkOverview::reportRequested, this, &WorkDesk::reportFault);
    connect(overview_, &WorkOverview::handoverRequested, board_, &WorkOrderBoard::previewHandover);
    connect(board_, &WorkOrderBoard::readRequested, this, &WorkDesk::request);
    connect(board_, &WorkOrderBoard::invalidateRequested, controller_, &WorkDeskController::invalidate);
    connect(board_, &WorkOrderBoard::openCaseNote, this, &WorkDesk::openCaseNote);
    connect(board_, &WorkOrderBoard::caseCreated, this, &WorkDesk::caseCreated);
    connect(controller_, &WorkDeskController::loaded, this, &WorkDesk::display);
    connect(controller_, &WorkDeskController::failed, this, &WorkDesk::failed);

    timer_->setInterval(15000);
    connect(timer_, &QTimer::timeout, this, [this] {
        if (isVisible() && !window()->isMinimized() && !QApplication::activeModalWidget()
            && !QApplication::activePopupWidget() && !controller_->busy() && !board_->searchPending())
            refresh();
    });
}

QWidget* WorkDesk::buildNavigation()
{
    auto* bar = new QFrame;
    bar->setObjectName(QStringLiteral("deskNavigation"));
    bar->setStyleSheet(QStringLiteral(R"(
        QFrame#deskNavigation { background: #192F2C; }
        QLabel { color: #C3DCD6; font-size: 12px; }
        QLabel#deskBrand { color: white; font-size: 16px; font-weight: bold; }
        QPushButton { background: transparent; border: 1px solid transparent; color: #D6E7E3;
                      border-radius: 6px; padding: 6px 10px; }
        QPushButton:hover { background: #30504A; color: white; }
        QPushButton:checked { background: #DDF1EA; color: #105647; font-weight: bold; }
        QPushButton:focus { border-color: #7CCAB6; }
        QPushButton#autoRefresh:checked { background: #27534A; color: #AAEAD6; font-weight: normal; }
    )"));
    auto* row = new QHBoxLayout(bar);
    row->setContentsMargins(20, 10, 16, 10);
    row->setSpacing(6);
    auto* mark = new QLabel;
    mark->setPixmap(QIcon(QStringLiteral(":/mybase/art/mark.svg")).pixmap(28, 28));
    row->addWidget(mark);
    auto* brand = new QLabel(QApplication::applicationDisplayName());
    brand->setObjectName(QStringLiteral("deskBrand"));
    row->addWidget(brand);
    row->addSpacing(12);
    const auto button = [row](const QString& title, const QString& hint) {
        auto* item = new QPushButton(title);
        item->setToolTip(hint);
        item->setCursor(Qt::PointingHandCursor);
        row->addWidget(item);
        return item;
    };
    overviewTab_ = button(tr("运维工作台"), tr("值班概览 (Ctrl+0)"));
    ordersTab_ = button(tr("故障工单"), tr("查看工单列表 (Ctrl+1)"));
    auto* tabs = new QButtonGroup(bar);
    for (auto* tab : {overviewTab_, ordersTab_})
    {
        tab->setCheckable(true);
        tabs->addButton(tab);
    }
    overviewTab_->setChecked(true);
    auto* notes = button(tr("知识库"), tr("打开团队知识库 (Ctrl+2)"));
    row->addStretch();
    auto* account = new QLabel;
    account->setTextFormat(Qt::PlainText);
    account->setText(account->fontMetrics().elidedText(account_, Qt::ElideMiddle, 132));
    account->setToolTip(tr("登录账号 · %1").arg(account_));
    row->addWidget(account);
    row->addSpacing(10);
    status_ = new QLabel;
    status_->setMinimumWidth(status_->fontMetrics().horizontalAdvance(tr("更新于 00:00:00")));
    row->addWidget(status_);
    autoRefresh_ = button(tr("自动刷新"), tr("每 15 秒检查一次班组动态，编辑时暂停"));
    autoRefresh_->setObjectName(QStringLiteral("autoRefresh"));
    autoRefresh_->setCheckable(true);
    autoRefresh_->setChecked(true);
    auto* reload = button(tr("刷新"), tr("立即刷新当前页面 (F5)"));
    connect(overviewTab_, &QPushButton::clicked, this, &WorkDesk::showOverview);
    connect(ordersTab_, &QPushButton::clicked, this, &WorkDesk::showOrders);
    connect(notes, &QPushButton::clicked, this, &WorkDesk::returnToNotes);
    connect(reload, &QPushButton::clicked, this, &WorkDesk::refresh);
    connect(autoRefresh_, &QPushButton::toggled, this, [this](bool on) {
        if (on && isVisible())
            timer_->start();
        else
            timer_->stop();
    });
    return bar;
}

QWidget* WorkDesk::buildNotice()
{
    auto* notice = new QFrame;
    notice->setObjectName(QStringLiteral("deskNotice"));
    auto* row = new QHBoxLayout(notice);
    row->setContentsMargins(20, 5, 16, 5);
    message_ = new QLabel;
    message_->setTextFormat(Qt::PlainText);
    message_->setWordWrap(true);
    row->addWidget(message_, 1);
    action_ = new QPushButton;
    row->addWidget(action_);
    auto* dismiss = new QPushButton(tr("忽略"));
    row->addWidget(dismiss);
    connect(dismiss, &QPushButton::clicked, notice, &QWidget::hide);
    connect(action_, &QPushButton::clicked, this, [this] {
        notice_->hide();
        if (noticeOrder_)
            openOrder(noticeOrder_);
        else
            refresh();
    });
    return notice;
}

void WorkDesk::selectPage(QWidget* page)
{
    if (pages_->currentWidget() == page)
        return;
    controller_->invalidate();
    board_->suspend();
    notice_->hide();
    pages_->setCurrentWidget(page);
    (page == overview_ ? overviewTab_ : ordersTab_)->setChecked(true);
}

void WorkDesk::showOverview()
{
    selectPage(overview_);
    refresh();
}

void WorkDesk::showOrders()
{
    selectPage(board_);
    refresh();
}

void WorkDesk::openOrder(qint64 id)
{
    selectPage(board_);
    board_->openQueue(-1, -1, false, id);
}

void WorkDesk::reportFault()
{
    selectPage(board_);
    board_->reportFault();
}

void WorkDesk::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    if (autoRefresh_->isChecked())
        timer_->start();
    refresh();
}

void WorkDesk::hideEvent(QHideEvent* event)
{
    timer_->stop();
    controller_->invalidate();
    board_->suspend();
    QWidget::hideEvent(event);
}

void WorkDesk::refresh()
{
    if (!isVisible())
        return;
    if (pages_->currentWidget() == overview_)
        request(WorkDeskRequest{});
    else
        board_->refresh();
}

void WorkDesk::request(const WorkDeskRequest& query)
{
    if (query.kind != WorkDeskRequest::Kind::Detail)
        status_->setText(tr("更新中…"));
    controller_->request(query);
}

void WorkDesk::display(const WorkDeskRequest& query, const WorkDeskResult& result)
{
    if (query.kind == WorkDeskRequest::Kind::Overview)
        overview_->display(result.overview);
    else
        board_->display(query, result);

    // A successful detail read cannot vouch for the time or state of the whole page.
    if (query.kind == WorkDeskRequest::Kind::Detail)
    {
        if (detailError_)
            notice_->hide();
        return;
    }
    if (!noticeOrder_)
        notice_->hide();
    status_->setText(tr("更新于 %1").arg(QTime::currentTime().toString(QStringLiteral("HH:mm:ss"))));
    checkActivity(result.overview);
}

void WorkDesk::failed(const WorkDeskRequest& query, const QString& error)
{
    if (query.kind != WorkDeskRequest::Kind::Overview)
        board_->failed(query);
    detailError_ = query.kind == WorkDeskRequest::Kind::Detail;
    if (query.kind == WorkDeskRequest::Kind::Detail)
        showNotice(tr("详情暂时不可用。%1").arg(error), 0);
    else
    {
        status_->setText(tr("更新失败"));
        showNotice(error, 0);
    }
}

void WorkDesk::checkActivity(const WorkOverviewData& data)
{
    // The first successful snapshot is a baseline, including an empty workspace.
    const auto previous = lastEvent_;
    lastEvent_ = data.recent.isEmpty() ? 0 : data.recent.first().eventId;
    if (previous < 0)
        return;
    bool notified = false;
    for (const auto& item : data.recent)
    {
        if (item.eventId <= previous)
            break;
        if (item.actor == account_)
            continue;
        if (!notified)
        {
            showNotice(tr("班组动态  ·  %1  %2  %3").arg(item.actor, WorkOrderService::actionName(item.action),
                                                        WorkOrderService::number(item.orderId)), item.orderId);
            notified = true;
        }
        if (item.action == WorkAction::Verify)
        {
            emit caseCreated();
            break;
        }
    }
}

void WorkDesk::showNotice(const QString& message, qint64 orderId)
{
    noticeOrder_ = orderId;
    if (orderId)
        detailError_ = false;
    message_->setText(message);
    action_->setText(orderId ? tr("查看工单") : tr("重试"));
    notice_->setStyleSheet(orderId ? QStringLiteral("QFrame#deskNotice { background: #DDF1EA; }")
                                   : QStringLiteral("QFrame#deskNotice { background: #FFF1DB; }"));
    notice_->show();
}
