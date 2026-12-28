#ifndef MYBASE_WORKORDERBOARD_H
#define MYBASE_WORKORDERBOARD_H

#include "workdeskreader.h"
#include <QWidget>

class NoteManager;
class WorkOrderService;
class WorkOrderListModel;
class WorkOrderDetails;
class QButtonGroup;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QListView;
class QPushButton;
class QStackedWidget;
class QTimer;
class QVBoxLayout;

class WorkOrderBoard final : public QWidget
{
    Q_OBJECT

public:
    WorkOrderBoard(WorkOrderService& service, NoteManager& notes, QWidget* parent = nullptr);
    void refresh();
    void reportFault();
    void previewHandover();
    void openQueue(int status, int priority, bool mine, qint64 orderId = 0);
    void display(const WorkDeskRequest& request, const WorkDeskResult& result);
    void failed(const WorkDeskRequest& request);
    void suspend();
    bool searchPending() const;

signals:
    void readRequested(const WorkDeskRequest& request);
    void invalidateRequested();
    void caseCreated();
    void openCaseNote(qint64 noteId);

private:
    void buildHeader(QVBoxLayout* layout);
    QWidget* buildQueue();
    QWidget* buildDetailPane();
    int selectedStatus() const;
    qint64 selectedId() const;
    bool accepts(const WorkDeskRequest& request) const;
    void lockQueue();
    void resetPage();
    void requestPage(qint64 id);
    void reloadUpdated(const WorkOrder& order);
    void showPlaceholder(const QString& title, const QString& message);
    void edit(const WorkOrder& initial, WorkAction action);
    void reuse(qint64 id);

    WorkOrderService& service_;
    NoteManager& notes_;
    WorkOrder current_;
    QButtonGroup* statuses_;
    QCheckBox* mine_;
    QLineEdit* keyword_;
    QLabel* pagination_;
    QPushButton* previous_;
    QPushButton* next_;
    int page_ = 0;
    qint64 preferred_ = 0;
    bool pagePending_ = false;
    bool applyingPage_ = false;
    bool editing_ = false;
    QComboBox* priority_;
    QTimer* debounce_;
    WorkOrderListModel* model_;
    QListView* list_;
    QStackedWidget* pages_;
    QWidget* placeholder_;
    QLabel* heading_;
    QLabel* hint_;
    QPushButton* reset_;
    WorkOrderDetails* details_;
};

#endif
