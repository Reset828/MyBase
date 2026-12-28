#ifndef MYBASE_WORKDESK_H
#define MYBASE_WORKDESK_H

#include <QWidget>
#include <memory>

class IWorkDeskReader;
class WorkDeskController;
class WorkOrderService;
class NoteManager;
class WorkOrderBoard;
class WorkOverview;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTimer;
struct WorkDeskRequest;
struct WorkDeskResult;
struct WorkOverviewData;

class WorkDesk final : public QWidget
{
    Q_OBJECT

public:
    WorkDesk(WorkOrderService& service, NoteManager& notes, std::shared_ptr<const IWorkDeskReader> reader,
             QWidget* parent = nullptr);
    void showOverview();
    void showOrders();
    void reportFault();
    void refresh();

signals:
    void returnToNotes();
    void caseCreated();
    void openCaseNote(qint64 noteId);

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    QWidget* buildNavigation();
    QWidget* buildNotice();
    void selectPage(QWidget* page);
    void openOrder(qint64 id);
    void request(const WorkDeskRequest& query);
    void display(const WorkDeskRequest& query, const WorkDeskResult& result);
    void failed(const WorkDeskRequest& query, const QString& error);
    void checkActivity(const WorkOverviewData& data);
    void showNotice(const QString& message, qint64 orderId);

    const QString account_;
    WorkDeskController* controller_;
    QStackedWidget* pages_;
    WorkOverview* overview_;
    WorkOrderBoard* board_;
    QPushButton* overviewTab_;
    QPushButton* ordersTab_;
    QPushButton* autoRefresh_;
    QLabel* status_;
    QWidget* notice_;
    QLabel* message_;
    QPushButton* action_;
    QTimer* timer_;
    qint64 lastEvent_ = -1;
    qint64 noticeOrder_ = 0;
    bool detailError_ = false;
};

#endif
