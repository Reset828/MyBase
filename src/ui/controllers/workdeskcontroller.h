#ifndef MYBASE_WORKDESKCONTROLLER_H
#define MYBASE_WORKDESKCONTROLLER_H

#include "workdeskreader.h"
#include <QFutureWatcher>
#include <memory>
#include <optional>

class WorkDeskController final : public QObject
{
    Q_OBJECT
public:
    explicit WorkDeskController(std::shared_ptr<const IWorkDeskReader> reader, QObject* parent);
    ~WorkDeskController() override;

    void request(const WorkDeskRequest& request);
    void invalidate();
    bool busy() const { return running_; }

signals:
    void loaded(const WorkDeskRequest& request, const WorkDeskResult& result);
    void failed(const WorkDeskRequest& request, const QString& message);

private:
    void start(const WorkDeskRequest& request);
    void finished();

    std::shared_ptr<const IWorkDeskReader> reader_;
    QFutureWatcher<WorkDeskResult> watcher_;
    std::optional<WorkDeskRequest> pending_;
    WorkDeskRequest active_;
    bool running_ = false;
    bool obsolete_ = false;
};

#endif
