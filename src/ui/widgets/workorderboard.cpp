#include "workorderboard.h"

#include "notemanager.h"
#include "workorderdetails.h"
#include "workorderform.h"
#include "workorderlistmodel.h"
#include "workorderservice.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QIcon>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScopedValueRollback>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <numeric>

namespace
{
QString filterTitle(int status)
{
    if (status == -2)
        return QStringLiteral("未关闭");
    return status < 0 ? QStringLiteral("全部") : WorkOrderService::statusName(static_cast<WorkStatus>(status));
}

QLabel* label(const QString& text = {})
{
    auto* result = new QLabel;
    result->setTextFormat(Qt::PlainText);
    result->setText(text);
    return result;
}
} // namespace

WorkOrderBoard::WorkOrderBoard(WorkOrderService& service, NoteManager& notes, QWidget* parent)
    : QWidget(parent), service_(service), notes_(notes)
{
    model_ = new WorkOrderListModel(this);
    debounce_ = new QTimer(this);
    debounce_->setSingleShot(true);
    debounce_->setInterval(220);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 14, 20, 16);
    layout->setSpacing(12);
    buildHeader(layout);
    auto* columns = new QSplitter(Qt::Horizontal);
    columns->setChildrenCollapsible(false);
    columns->addWidget(buildQueue());
    columns->addWidget(buildDetailPane());
    columns->setStretchFactor(1, 1);
    columns->setSizes({398, 728});
    layout->addWidget(columns, 1);

    connect(debounce_, &QTimer::timeout, this, &WorkOrderBoard::resetPage);
    connect(list_->selectionModel(), &QItemSelectionModel::currentChanged, this,
            [this](const QModelIndex& index) {
                if (applyingPage_ || !list_->isEnabled() || !index.isValid())
                    return;
                preferred_ = index.data(Qt::UserRole).toLongLong();
                details_->setEnabled(false);
                if (pagePending_)
                {
                    requestPage(preferred_);
                    return;
                }
                WorkDeskRequest request;
                request.kind = WorkDeskRequest::Kind::Detail;
                request.preferredId = preferred_;
                emit readRequested(request);
            });
}

void WorkOrderBoard::buildHeader(QVBoxLayout* layout)
{
    auto* toolbar = new QHBoxLayout;
    auto* title = label(tr("故障工单"));
    title->setStyleSheet(QStringLiteral("font-size: 21px; font-weight: bold;"));
    auto* handover = new QPushButton(tr("交接班清单"));
    handover->setToolTip(tr("预览全部未关闭工单，与当前筛选条件无关"));
    auto* report = new QPushButton(tr("＋ 登记故障"));
    report->setToolTip(tr("登记故障 (Ctrl+Shift+N)"));
    report->setObjectName(QStringLiteral("primaryButton"));
    toolbar->addWidget(title);
    toolbar->addStretch();
    toolbar->addWidget(handover);
    toolbar->addWidget(report);
    layout->addLayout(toolbar);
    connect(report, &QPushButton::clicked, this, &WorkOrderBoard::reportFault);
    connect(handover, &QPushButton::clicked, this, &WorkOrderBoard::previewHandover);

    auto* filters = new QHBoxLayout;
    filters->setSpacing(3);
    statuses_ = new QButtonGroup(this);
    for (int status : {-1, -2, 0, 1, 2, 3})
    {
        auto* button = new QPushButton(filterTitle(status));
        button->setCheckable(true);
        button->setChecked(status == -1);
        button->setStyleSheet(QStringLiteral(R"(
            QPushButton {padding: 7px 9px; color: #405D57; border: none; background: transparent;}
            QPushButton:hover {background: #EBF3F0;}
            QPushButton:checked {background: #DDF1EA; color: #126B5B; font-weight: bold;}
            QPushButton:focus {border: 1px solid #126B5B; padding: 6px 8px;}
        )"));
        statuses_->addButton(button, status + 2);
        filters->addWidget(button);
    }
    filters->addStretch();
    mine_ = new QCheckBox(tr("仅我处理中"));
    mine_->setToolTip(tr("显示当前账号已接单且正在处理的工单"));
    filters->addWidget(mine_);
    layout->addLayout(filters);
    connect(statuses_, &QButtonGroup::idClicked, this, [this](int id) {
        if (id - 2 != static_cast<int>(WorkStatus::InProgress))
            mine_->setChecked(false);
        resetPage();
    });
    connect(mine_, &QCheckBox::clicked, this, [this](bool mine) {
        if (mine)
            statuses_->button(static_cast<int>(WorkStatus::InProgress) + 2)->setChecked(true);
        resetPage();
    });
}

QWidget* WorkOrderBoard::buildQueue()
{
    auto* panel = new QWidget;
    panel->setMinimumWidth(296);
    auto* layout = new QVBoxLayout(panel);
    layout->setContentsMargins(0, 0, 12, 0);
    layout->setSpacing(10);
    auto* search = new QHBoxLayout;
    keyword_ = new QLineEdit;
    keyword_->setClearButtonEnabled(true);
    keyword_->setMaxLength(160);
    keyword_->setPlaceholderText(tr("工单号、设备、故障码或关键词"));
    keyword_->setAccessibleName(tr("搜索工单"));
    priority_ = new QComboBox;
    priority_->setAccessibleName(tr("优先级"));
    priority_->addItem(tr("所有优先级"), -1);
    for (const auto priority : {WorkPriority::Stopped, WorkPriority::Urgent, WorkPriority::Routine})
        priority_->addItem(WorkOrderService::priorityName(priority), static_cast<int>(priority));
    search->addWidget(keyword_, 1);
    search->addWidget(priority_);
    layout->addLayout(search);
    list_ = new QListView;
    model_->configureView(list_);
    layout->addWidget(list_, 1);
    auto* pager = new QHBoxLayout;
    previous_ = new QPushButton(tr("上一页"));
    next_ = new QPushButton(tr("下一页"));
    previous_->setEnabled(false);
    next_->setEnabled(false);
    pagination_ = label();
    pagination_->setAlignment(Qt::AlignCenter);
    pagination_->setStyleSheet(QStringLiteral("color: #586F6B; font-size: 12px;"));
    pager->addWidget(previous_);
    pager->addWidget(pagination_, 1);
    pager->addWidget(next_);
    layout->addLayout(pager);
    connect(previous_, &QPushButton::clicked, this, [this] { --page_; requestPage(0); });
    connect(next_, &QPushButton::clicked, this, [this] { ++page_; requestPage(0); });
    connect(keyword_, &QLineEdit::textChanged, this, [this] {
        emit invalidateRequested();
        lockQueue();
        debounce_->start();
    });
    connect(keyword_, &QLineEdit::returnPressed, this, &WorkOrderBoard::resetPage);
    connect(priority_, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &WorkOrderBoard::resetPage);
    return panel;
}

QWidget* WorkOrderBoard::buildDetailPane()
{
    pages_ = new QStackedWidget;
    pages_->setContentsMargins(14, 0, 0, 0);
    placeholder_ = new QWidget;
    auto* layout = new QVBoxLayout(placeholder_);
    layout->addStretch();
    auto* image = new QLabel;
    image->setPixmap(QIcon(QStringLiteral(":/mybase/art/maintenance.svg")).pixmap(184, 110));
    layout->addWidget(image, 0, Qt::AlignHCenter);
    heading_ = label();
    heading_->setObjectName(QStringLiteral("dialogTitle"));
    heading_->setAlignment(Qt::AlignCenter);
    layout->addWidget(heading_);
    hint_ = label();
    hint_->setWordWrap(true);
    hint_->setAlignment(Qt::AlignCenter);
    hint_->setStyleSheet(QStringLiteral("color: #586F6B; padding: 4px;"));
    layout->addWidget(hint_);
    reset_ = new QPushButton(tr("清除筛选"));
    layout->addWidget(reset_, 0, Qt::AlignHCenter);
    layout->addStretch();
    pages_->addWidget(placeholder_);
    details_ = new WorkOrderDetails;
    details_->setOperatorName(service_.operatorName());
    pages_->addWidget(details_);
    connect(reset_, &QPushButton::clicked, this, [this] { openQueue(-1, -1, false); });
    connect(details_, &WorkOrderDetails::actionRequested, this, [this](WorkAction action) {
        if (details_->isEnabled() && current_.id && current_.id == selectedId())
            edit(current_, action);
    });
    connect(details_, &WorkOrderDetails::reuseRequested, this, &WorkOrderBoard::reuse);
    connect(details_, &WorkOrderDetails::openNoteRequested, this, &WorkOrderBoard::openCaseNote);
    return pages_;
}

void WorkOrderBoard::showPlaceholder(const QString& title, const QString& message)
{
    current_ = {};
    heading_->setText(title);
    hint_->setText(message);
    reset_->setVisible(selectedStatus() != -1 || !keyword_->text().isEmpty() || priority_->currentIndex() != 0);
    pages_->setCurrentWidget(placeholder_);
}

int WorkOrderBoard::selectedStatus() const
{
    return statuses_->checkedId() - 2;
}

qint64 WorkOrderBoard::selectedId() const
{
    return list_->currentIndex().data(Qt::UserRole).toLongLong();
}

bool WorkOrderBoard::accepts(const WorkDeskRequest& request) const
{
    if (searchPending() || request.preferredId != preferred_)
        return false;
    if (request.kind == WorkDeskRequest::Kind::Queue)
        return pagePending_ && request.page == page_;
    return request.kind == WorkDeskRequest::Kind::Detail && !pagePending_ && list_->isEnabled()
           && selectedId() == preferred_;
}

void WorkOrderBoard::lockQueue()
{
    list_->setEnabled(false);
    details_->setEnabled(false);
    previous_->setEnabled(false);
    next_->setEnabled(false);
}

bool WorkOrderBoard::searchPending() const
{
    return debounce_->isActive();
}

void WorkOrderBoard::suspend()
{
    pagePending_ = false;
    lockQueue();
    if (debounce_->isActive())
    {
        debounce_->stop();
        page_ = 0;
        preferred_ = 0;
    }
}

void WorkOrderBoard::openQueue(int status, int priority, bool mine, qint64 orderId)
{
    suspend();
    const QSignalBlocker blockPriority(priority_);
    const QSignalBlocker blockKeyword(keyword_);
    keyword_->clear();
    priority_->setCurrentIndex(qMax(0, priority_->findData(priority)));
    mine_->setChecked(mine);
    if (mine)
        status = static_cast<int>(WorkStatus::InProgress);
    if (auto* button = statuses_->button(status + 2))
        button->setChecked(true);
    page_ = 0;
    requestPage(orderId);
}

void WorkOrderBoard::resetPage()
{
    page_ = 0;
    requestPage(0);
}

void WorkOrderBoard::refresh()
{
    if (editing_)
        return;
    if (debounce_->isActive())
        resetPage();
    else
        requestPage(preferred_);
}

void WorkOrderBoard::requestPage(qint64 id)
{
    debounce_->stop();
    preferred_ = id;
    WorkDeskRequest request;
    request.kind = WorkDeskRequest::Kind::Queue;
    request.filter.keyword = keyword_->text().trimmed();
    request.filter.priority = priority_->currentData().toInt();
    request.filter.status = selectedStatus();
    request.mine = mine_->isChecked();
    request.page = page_;
    request.preferredId = id;
    pagePending_ = true;
    if (!id || id != selectedId())
        lockQueue();
    emit readRequested(request);
}

void WorkOrderBoard::reloadUpdated(const WorkOrder& order)
{
    const int status = static_cast<int>(order.status);
    if (order.status != WorkStatus::InProgress)
        mine_->setChecked(false);
    if (selectedStatus() >= 0 || (selectedStatus() == -2 && order.status == WorkStatus::Closed))
        statuses_->button(status + 2)->setChecked(true);
    requestPage(order.id);
}

void WorkOrderBoard::display(const WorkDeskRequest& request, const WorkDeskResult& result)
{
    if (!accepts(request))
        return;
    if (request.kind == WorkDeskRequest::Kind::Detail
        && (result.order.id != selectedId() || !model_->hasRevision(result.order.id, result.order.revision)))
    {
        // Another member changed the ticket after this page was read. Its
        // status, sort position and eligibility under the filter may all differ.
        details_->setEnabled(false);
        requestPage(preferred_);
        return;
    }
    if (request.kind == WorkDeskRequest::Kind::Queue)
    {
        pagePending_ = false;
        const auto count = [&result](int status) {
            const int total = std::accumulate(result.counts.begin(), result.counts.end(), 0);
            if (status == -2)
                return total - result.counts.at(static_cast<int>(WorkStatus::Closed));
            return status < 0 ? total : result.counts.at(status);
        };
        for (auto* button : statuses_->buttons())
        {
            const int status = statuses_->id(button) - 2;
            // Other tabs clear "mine" when clicked, so their totals are unknown here.
            button->setText(request.mine && status != static_cast<int>(WorkStatus::InProgress)
                                ? filterTitle(status)
                                : tr("%1  %2").arg(filterTitle(status)).arg(count(status)));
        }
        page_ = result.page;
        const int total = count(request.filter.status);
        const int pageCount = total ? 1 + (total - 1) / WorkDeskRequest::pageSize : 0;
        pagination_->setText(tr("%1 / %2  ·  %3 单").arg(total ? page_ + 1 : 0).arg(pageCount).arg(total));
        previous_->setEnabled(page_ > 0);
        next_->setEnabled(page_ + 1 < pageCount);

        // Keep Qt's selection notifications for painting, but skip our own detail request.
        const QScopedValueRollback<bool> applying(applyingPage_, true);
        const bool changed = selectedId() != result.order.id;
        model_->setOrders(result.orders);
        list_->setEnabled(true);
        // Another operator may have taken the selected ticket out of this filter.
        // Do not silently transfer its action buttons to the first remaining row.
        if (request.preferredId && request.preferredId != result.order.id && !result.orders.isEmpty())
        {
            list_->selectionModel()->clear();
            details_->setEnabled(false);
            showPlaceholder(tr("当前工单已不在列表中"), tr("请选择其他工单，或清除筛选后查看。"));
            return;
        }
        const int row = model_->rowForId(result.order.id);
        if (row >= 0)
        {
            const auto index = model_->index(row);
            if (list_->currentIndex() != index || !list_->selectionModel()->isSelected(index))
                list_->setCurrentIndex(index);
            if (changed)
                list_->scrollTo(index);
        }
        else if (!result.orders.isEmpty() || result.order.id)
        {
            details_->setEnabled(false);
            showPlaceholder(tr("工单列表已变化"), tr("请重新选择工单或刷新列表。"));
            return;
        }
    }
    preferred_ = result.order.id;
    if (!preferred_)
    {
        if (selectedStatus() != -1 || !keyword_->text().isEmpty() || priority_->currentIndex() != 0)
            showPlaceholder(tr("没有符合条件的工单"), tr("可调整关键词、优先级或工单状态。"));
        else
            showPlaceholder(tr("从登记第一张故障工单开始"),
                            tr("填写设备编号和现场现象。复核关闭后，处理方案将保存为可检索的维修案例。"));
        return;
    }
    current_ = result.order;
    details_->setEnabled(true);
    details_->display(current_, result.events, result.cases);
    pages_->setCurrentWidget(details_);
}

void WorkOrderBoard::failed(const WorkDeskRequest& request)
{
    if (!accepts(request))
        return;
    // Keep the last snapshot legible but don't allow actions against a different row.
    pagePending_ = false;
    if (request.kind == WorkDeskRequest::Kind::Detail || !list_->isEnabled() || !current_.id
        || current_.id != selectedId())
        showPlaceholder(tr("暂时无法读取工单"), tr("请检查连接后重试。"));
    details_->setEnabled(false);
}

void WorkOrderBoard::reportFault()
{
    edit({}, WorkAction::Report);
}

void WorkOrderBoard::reuse(qint64 id)
{
    WorkOrder source;
    QString error;
    if (!service_.get(id, source, error))
    {
        QMessageBox::warning(this, tr("无法读取参考工单"), error);
        return;
    }
    WorkOrder draft;
    draft.sourceId = source.id;
    draft.equipment = source.equipment;
    draft.faultCode = source.faultCode;
    draft.solution = source.solution;
    edit(draft, WorkAction::Report);
}

void WorkOrderBoard::edit(const WorkOrder& initial, WorkAction action)
{
    if (editing_)
        return;
    const QScopedValueRollback<bool> editing(editing_, true);
    QString reason;
    if (!service_.checkOperator(initial, action, reason))
    {
        QMessageBox::information(this, tr("当前账号无法执行此操作"), reason);
        return;
    }

    // A pending search must not replace the selected order during a modal edit.
    emit invalidateRequested();
    suspend();
    WorkOrderForm form(initial, action, service_.operatorName(), this);
    while (form.exec() == QDialog::Accepted)
    {
        WorkOrder order = form.order();
        QString error;
        const bool ok = action == WorkAction::Report ? service_.report(order, error)
                                                     : service_.apply(order, form.change(), error);
        if (!ok)
        {
            WorkOrder latest;
            QString readError;
            if (order.id && service_.get(order.id, latest, readError) && latest.revision != order.revision)
            {
                QMessageBox::warning(this, tr("工单已更新"), error);
                reloadUpdated(latest);
                return;
            }
            form.showError(error);
            continue;
        }
        if (action == WorkAction::Verify)
            emit caseCreated();
        if (action == WorkAction::Report)
            openQueue(-1, -1, false, order.id);
        else
            reloadUpdated(order);
        return;
    }
    requestPage(preferred_);
}

void WorkOrderBoard::previewHandover()
{
    QString title;
    QString markdown;
    QString error;
    if (!service_.handover(title, markdown, error))
    {
        QMessageBox::warning(this, tr("无法生成交接班清单"), error);
        return;
    }
    if (markdown.isEmpty())
    {
        QMessageBox::information(this, tr("交接班清单"), tr("目前没有未关闭的工单。"));
        return;
    }

    QDialog dialog(this);
    dialog.setWindowTitle(tr("交接班清单预览"));
    dialog.resize(650, 520);
    auto* layout = new QVBoxLayout(&dialog);
    auto* hint = label(tr("包含全部未关闭工单，保存后生成一篇普通笔记。后续工单变化不会改写这份清单。"));
    hint->setWordWrap(true);
    layout->addWidget(hint);
    auto* preview = new QPlainTextEdit;
    preview->setReadOnly(true);
    preview->setPlainText(markdown);
    layout->addWidget(preview, 1);
    auto* buttons = new QDialogButtonBox;
    auto* save = buttons->addButton(tr("保存并打开笔记"), QDialogButtonBox::AcceptRole);
    save->setObjectName(QStringLiteral("primaryButton"));
    buttons->addButton(tr("取消"), QDialogButtonBox::RejectRole);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    layout->addWidget(buttons);
    if (dialog.exec() != QDialog::Accepted)
        return;
    const qint64 id = notes_.createNote(title, markdown);
    if (id > 0)
        emit openCaseNote(id);
    else
        QMessageBox::warning(this, tr("保存失败"), tr("交接班清单未写入笔记，请检查数据库后重试。"));
}
