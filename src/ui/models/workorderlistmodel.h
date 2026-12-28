#ifndef MYBASE_WORKORDERLISTMODEL_H
#define MYBASE_WORKORDERLISTMODEL_H

#include "workorder.h"
#include <QAbstractListModel>
#include <QPointer>

class QListView;

class WorkOrderListModel final : public QAbstractListModel
{
    Q_OBJECT

public:
    explicit WorkOrderListModel(QObject* parent = nullptr);

    void configureView(QListView* view);
    void setOrders(QVector<WorkOrder> orders);
    int rowForId(qint64 id) const;
    bool hasRevision(qint64 id, int revision) const;

    int rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

private:
    void reconcileRows(const QVector<WorkOrder>& page);

    QPointer<QListView> view_;
    QVector<WorkOrder> orders_;
};

#endif
