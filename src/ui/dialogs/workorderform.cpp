#include "workorderform.h"
#include "workorderservice.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVariant>
#include <QVBoxLayout>

namespace
{
QLabel* plainLabel(const QString& text)
{
    auto* label = new QLabel;
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setText(text);
    return label;
}

QLineEdit* lineField(QFormLayout* form, const QString& label, const QString& hint,
                     const QString& value = {})
{
    auto* field = new QLineEdit;
    field->setMaxLength(64);
    field->setPlaceholderText(hint);
    field->setText(value);
    form->addRow(label, field);
    return field;
}

QPlainTextEdit* textField(QFormLayout* form, const QString& label, const QString& hint,
                          const QString& value = {})
{
    auto* field = new QPlainTextEdit;
    field->setTabChangesFocus(true);
    field->setPlaceholderText(hint);
    field->setPlainText(value);
    field->setMinimumHeight(80);
    field->setMaximumHeight(112);
    form->addRow(label, field);
    return field;
}

void addReference(QFormLayout* form, const QString& label, const QString& solution)
{
    auto* reference = textField(form, label, {}, solution);
    reference->setReadOnly(true);
    reference->setFixedHeight(80);
    reference->setStyleSheet(QStringLiteral("background: #F5F8F7; color: #405D57;"));
}
} // namespace

WorkOrderForm::WorkOrderForm(const WorkOrder& initial, WorkAction action, const QString& operatorName,
                             QWidget* parent)
    : QDialog(parent), initial_(initial), action_(action), operatorName_(operatorName)
{
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setMinimumWidth(490);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(24, 22, 24, 20);
    layout->setSpacing(14);

    QString title;
    QString hint;
    switch (action_)
    {
    case WorkAction::Report:
        title = tr("登记故障");
        hint = initial_.sourceId > 0
                   ? tr("参考案例 %1。请根据本次现场情况填写故障现象。").arg(WorkOrderService::number(initial_.sourceId))
                   : tr("工单以明文保存，关闭后会生成案例笔记。请勿填写口令等机密信息。");
        break;
    case WorkAction::Assign:
        title = tr("确认接单");
        hint = tr("接单后，只有你的账号可以提交复核。请由其他成员验证或退回工单。");
        break;
    case WorkAction::Record:
        title = tr("追加处理记录");
        hint = tr("记录本次排查进展，供下一班次查阅。");
        break;
    case WorkAction::Submit:
        title = tr("提交复核");
        hint = tr("请说明故障原因和实际采取的措施。提交后须由其他成员复核。");
        break;
    case WorkAction::Reject:
        title = tr("退回处理");
        hint = tr("复核人需与处理人不同。退回后，原处理人可以补充方案并再次提交。");
        break;
    case WorkAction::Verify:
        title = tr("验证并关闭");
        hint = tr("复核人需与处理人不同。关闭后将生成一篇普通 Markdown 笔记，工单独立保留。");
        break;
    }
    setWindowTitle(title);
    auto* heading = plainLabel(action_ == WorkAction::Report
                                   ? title
                                   : tr("%1 · %2").arg(title, WorkOrderService::number(initial_.id)));
    heading->setObjectName(QStringLiteral("dialogTitle"));
    layout->addWidget(heading);
    auto* subtitle = plainLabel(hint);
    subtitle->setStyleSheet(QStringLiteral("color: #586F6B;"));
    layout->addWidget(subtitle);

    auto* form = new QFormLayout;
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form->setHorizontalSpacing(16);
    form->setVerticalSpacing(10);
    layout->addLayout(form);
    if (action_ == WorkAction::Report)
        addReportFields(form);
    else
        addActionFields(form);

    error_ = plainLabel({});
    error_->setStyleSheet(QStringLiteral("color: #B13B3F; background: #FFF1F0; padding: 8px; border-radius: 6px;"));
    error_->hide();
    layout->addWidget(error_);

    auto* buttons = new QHBoxLayout;
    buttons->addStretch();
    auto* cancel = new QPushButton(tr("取消"));
    auto* confirm = new QPushButton(title);
    confirm->setObjectName(action_ == WorkAction::Reject ? QStringLiteral("destructiveButton")
                                                        : QStringLiteral("primaryButton"));
    confirm->setDefault(true);
    buttons->addWidget(cancel);
    buttons->addWidget(confirm);
    layout->addLayout(buttons);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(confirm, &QPushButton::clicked, this, &QDialog::accept);
}

void WorkOrderForm::addReportFields(QFormLayout* form)
{
    equipment_ = lineField(form, tr("设备编号"), tr("例如 AC-03"), initial_.equipment);
    faultCode_ = lineField(form, tr("故障码"), tr("选填，例如 E104"), initial_.faultCode);
    priority_ = new QComboBox;
    for (auto priority : {WorkPriority::Routine, WorkPriority::Urgent, WorkPriority::Stopped})
        priority_->addItem(WorkOrderService::priorityName(priority), static_cast<int>(priority));
    form->addRow(tr("优先级"), priority_);
    if (initial_.sourceId > 0)
        addReference(form, tr("参考方案"), initial_.solution);
    details_ = textField(form, tr("故障现象"), tr("描述发生时间、异常表现和影响范围，最多 500 字"));
    form->addRow(tr("报障账号"), plainLabel(operatorName_));
    if (initial_.sourceId > 0)
        details_->setFocus();
}

void WorkOrderForm::addActionFields(QFormLayout* form)
{
    form->addRow(tr("设备编号"), plainLabel(initial_.equipment));
    if (action_ == WorkAction::Assign)
    {
        form->addRow(tr("接单账号"), plainLabel(operatorName_));
        details_ = textField(form, tr("接单说明"), tr("选填，可记录初步判断和处理计划"));
        details_->setFocus();
    }
    else if (action_ == WorkAction::Record)
    {
        form->addRow(tr("记录账号"), plainLabel(operatorName_));
        details_ = textField(form, tr("处理记录"), tr("已完成的检查、当前结果及下一步安排"));
        details_->setFocus();
    }
    else if (action_ == WorkAction::Submit)
    {
        form->addRow(tr("提交账号"), plainLabel(operatorName_));
        cause_ = textField(form, tr("故障根因"), tr("填写定位依据和故障原因"), initial_.cause);
        solution_ = textField(form, tr("处理方案"), tr("填写处置步骤和恢复情况"), initial_.solution);
    }
    else
    {
        form->addRow(tr("处理人"), plainLabel(initial_.owner));
        addReference(form, tr("处理方案"), initial_.solution);
        form->addRow(tr("复核账号"), plainLabel(operatorName_));
        details_ = action_ == WorkAction::Verify
                       ? textField(form, tr("验证结果"), tr("填写验证方式、观察结果和恢复依据"))
                       : textField(form, tr("退回原因"), tr("指出未解决的问题和需要补充的内容"));
        details_->setFocus();
    }
}

WorkOrder WorkOrderForm::order() const
{
    if (action_ != WorkAction::Report)
        return initial_;

    // 复用只建立来源关联，处理结论和原有人员信息不能带入新单。
    WorkOrder result;
    result.sourceId = initial_.sourceId;
    result.equipment = equipment_->text().trimmed();
    result.faultCode = faultCode_->text().trimmed();
    result.priority = static_cast<WorkPriority>(priority_->currentData().toInt());
    result.symptom = details_->toPlainText().trimmed();
    result.reporter = operatorName_;
    return result;
}

WorkChange WorkOrderForm::change() const
{
    WorkChange result;
    result.action = action_;
    result.actor = operatorName_;
    if (details_)
        result.details = details_->toPlainText().trimmed();
    if (cause_)
        result.cause = cause_->toPlainText().trimmed();
    if (solution_)
        result.solution = solution_->toPlainText().trimmed();
    return result;
}

void WorkOrderForm::showError(const QString& error)
{
    error_->setText(error);
    error_->setVisible(!error.isEmpty());
    adjustSize();
}
