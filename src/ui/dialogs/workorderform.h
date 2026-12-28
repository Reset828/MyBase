#ifndef MYBASE_WORKORDERFORM_H
#define MYBASE_WORKORDERFORM_H

#include "workorder.h"
#include <QDialog>

class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;

class WorkOrderForm final : public QDialog
{
    Q_OBJECT

public:
    WorkOrderForm(const WorkOrder& initial, WorkAction action, const QString& operatorName,
                  QWidget* parent = nullptr);

    WorkOrder order() const;
    WorkChange change() const;
    void showError(const QString& error);

private:
    void addReportFields(QFormLayout* form);
    void addActionFields(QFormLayout* form);

    WorkOrder initial_;
    WorkAction action_;
    QString operatorName_;
    QLabel* error_ = nullptr;
    QLineEdit* equipment_ = nullptr;
    QLineEdit* faultCode_ = nullptr;
    QComboBox* priority_ = nullptr;
    QPlainTextEdit* details_ = nullptr;
    QPlainTextEdit* cause_ = nullptr;
    QPlainTextEdit* solution_ = nullptr;
};

#endif
