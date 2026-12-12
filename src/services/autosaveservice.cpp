#include "autosaveservice.h"

#include "notemanager.h"

#include <QTimer>

AutoSaveService::AutoSaveService(NoteManager& notes, QObject* parent)
    : QObject(parent), notes_(notes)
{
    timer_ = new QTimer(this);
    timer_->setSingleShot(true);
    timer_->setInterval(700);
    connect(timer_, &QTimer::timeout, this, &AutoSaveService::flushPendingSaves);
}

void AutoSaveService::setExclusionFilter(ExclusionFilter filter)
{
    excluded_ = std::move(filter);
}

void AutoSaveService::scheduleSave(qint64 noteId, const QString& content)
{
    pending_.insert(noteId, content);
    timer_->start();
}

bool AutoSaveService::flushPendingSaves()
{
    timer_->stop();
    bool success = true;
    const auto pending = pending_;
    for (auto it = pending.cbegin(); it != pending.cend(); ++it)
    {
        const Note note = notes_.getNote(it.key());
        if (excluded_ && excluded_(it.key()))
        {
            pending_.remove(it.key());
            continue;
        }
        if (note.id == -1 || (note.content != it.value() &&
                              !notes_.updateNote(it.key(), note.title, it.value())))
        {
            success = false;
            continue;
        }
        if (pending_.value(it.key()) == it.value())
        {
            pending_.remove(it.key());
        }
    }
    return success;
}

void AutoSaveService::discardPendingSaves()
{
    timer_->stop();
    pending_.clear();
}
