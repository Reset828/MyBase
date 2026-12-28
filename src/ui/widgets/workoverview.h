#ifndef MYBASE_WORKOVERVIEW_H
#define MYBASE_WORKOVERVIEW_H

#include <QWidget>
#include <array>

class QBoxLayout;
class QLabel;
struct WorkOverviewData;

class WorkOverview final : public QWidget
{
    Q_OBJECT

public:
    explicit WorkOverview(QWidget* parent = nullptr);
    void display(const WorkOverviewData& data);

signals:
    void queueRequested(int status, int priority, bool mine);
    void orderRequested(qint64 id);
    void reportRequested();
    void handoverRequested();

protected:
    void resizeEvent(QResizeEvent* event) override;

private:
    class Trend;
    class Entry;

    QLabel* date_;
    QBoxLayout* columns_;
    Trend* trend_;
    std::array<QLabel*, 5> counts_{};
    std::array<Entry*, 5> focus_{};
    std::array<Entry*, 6> recent_{};
    QWidget* noOrders_;
    QLabel* noActivity_;
};

#endif
