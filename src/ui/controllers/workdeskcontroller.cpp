#include "workdeskcontroller.h"

#include <QtConcurrent/QtConcurrentRun>
#include <utility>

WorkDeskController::WorkDeskController(std::shared_ptr<const IWorkDeskReader> reader, QObject* parent)
    : QObject(parent), reader_(std::move(reader))
{
    connect(&watcher_, &QFutureWatcher<WorkDeskResult>::finished, this, &WorkDeskController::finished);
}

WorkDeskController::~WorkDeskController()
{
    // Finish closing the worker's named SQL connection before Qt unloads plugins.
    watcher_.waitForFinished();
}

void WorkDeskController::request(const WorkDeskRequest& request)
{
    if (!reader_)
    {
        emit failed(request, tr("请先登录团队工作区。"));
        return;
    }
    if (running_)
    {
        pending_ = request;
        obsolete_ = true;
        return;
    }
    start(request);
}

void WorkDeskController::invalidate()
{
    // Also called during debounce and modal editing when there is no replacement yet.
    pending_.reset();
    obsolete_ = true;
}

void WorkDeskController::start(const WorkDeskRequest& request)
{
    active_ = request;
    running_ = true;
    obsolete_ = false;
    watcher_.setFuture(QtConcurrent::run([reader = reader_, request]() {
        return reader->read(request);
    }));
}

void WorkDeskController::finished()
{
    running_ = false;
    if (pending_)
    {
        const auto next = *pending_;
        pending_.reset();
        start(next);
        return;
    }
    if (obsolete_)
        return;

    const auto completed = active_;
    const auto result = watcher_.result();
    if (!result.error.isEmpty())
        emit failed(completed, result.error);
    else
        emit loaded(completed, result);
}
