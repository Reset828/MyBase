#ifndef MYBASE_WORKORDERDETAILS_H
#define MYBASE_WORKORDERDETAILS_H

#include "workorder.h"
#include <QWidget>

class QLabel;
class QPushButton;
class QTabWidget;
class QTextBrowser;
class WorkOrderTimeline;

class WorkOrderDetails final : public QWidget
{
    Q_OBJECT

public:
    explicit WorkOrderDetails(QWidget* parent = nullptr);
    void setOperatorName(const QString& name);
    void display(const WorkOrder& order, const QVector<WorkEvent>& events,
                 const QVector<WorkOrder>& cases);

signals:
    void actionRequested(WorkAction action);
    void reuseRequested(qint64 orderId);
    void openNoteRequested(qint64 noteId);

private:
    void updateActions();

    QLabel* number_;
    QLabel* status_;
    QLabel* actionHint_;
    QTabWidget* tabs_;
    QTextBrowser* summary_;
    WorkOrderTimeline* history_;
    QTextBrowser* related_;
    QPushButton* mainAction_;
    QPushButton* secondAction_;
    QString operatorName_;
    QString lastSummary_;
    QString lastRelated_;
    WorkOrder current_;
};

#endif
