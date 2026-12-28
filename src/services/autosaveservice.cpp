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

void AutoSaveService::trackOpenedNote(const Note& note)
{
    if (note.id > 0 && !note.isEncrypted && !note.isDeleted && !pending_.contains(note.id))
    {
        revisions_.insert(note.id, note.revision);
        conflicts_.remove(note.id);
    }
}

void AutoSaveService::restoreDraft(qint64 noteId, const QString& content, qint64 originalRevision)
{
    // Keep the token that was active at edit time, including 0 for legacy drafts.
    revisions_.insert(noteId, originalRevision);
    scheduleSave(noteId, content);
}

QMap<qint64, qint64> AutoSaveService::pendingRevisions() const
{
    QMap<qint64, qint64> result;
    for (auto it = pending_.cbegin(); it != pending_.cend(); ++it)
        result.insert(it.key(), revisions_.value(it.key()));
    return result;
}

void AutoSaveService::scheduleSave(qint64 noteId, const QString& content)
{
    pending_.insert(noteId, content);
    timer_->start();
}

bool AutoSaveService::conflict(qint64 noteId)
{
    if (!conflicts_.contains(noteId))
    {
        conflicts_.insert(noteId);
        emit saveConflict(noteId);
    }
    return false;
}

bool AutoSaveService::save(qint64 noteId, const QString& content, const QString* replacementTitle)
{
    const Note current = notes_.getNote(noteId);
    if (current.id <= 0 || current.isEncrypted || current.isDeleted)
        return conflict(noteId);

    // Two collaboration clients can independently reach exactly the same text.
    // A matching document needs no write and is safe to use as the new base.
    if (current.content == content && (!replacementTitle || current.title == *replacementTitle))
    {
        revisions_.insert(noteId, current.revision);
        conflicts_.remove(noteId);
        return true;
    }

    const qint64 expected = revisions_.value(noteId);
    if (current.revision != expected)
        return conflict(noteId);
    if (!notes_.updateNote(current, replacementTitle ? *replacementTitle : current.title, content))
    {
        // Distinguish a lost conditional update from an ordinary write failure.
        const Note latest = notes_.getNote(noteId);
        if (latest.id <= 0 || latest.isEncrypted || latest.isDeleted || latest.revision != expected)
            return conflict(noteId);
        return false;
    }
    // Never re-read the token after a successful write. Another client may
    // already have committed a newer document that this editor has not seen.
    revisions_.insert(noteId, expected > 0 ? expected + 1 : 0);
    conflicts_.remove(noteId);
    return true;
}

bool AutoSaveService::saveRevision(qint64 noteId, const QString& title, const QString& content)
{
    if ((excluded_ && excluded_(noteId)) || !save(noteId, content, &title))
        return false;
    discardPendingSave(noteId);
    return true;
}

bool AutoSaveService::flushPendingSaves()
{
    timer_->stop();
    bool success = true;
    const auto pending = pending_;
    for (auto it = pending.cbegin(); it != pending.cend(); ++it)
    {
        if (!pending_.contains(it.key()) || pending_.value(it.key()) != it.value())
            continue;
        if (excluded_ && excluded_(it.key()))
        {
            discardPendingSave(it.key());
            continue;
        }
        if (!save(it.key(), it.value(), nullptr))
        {
            success = false;
            continue;
        }
        if (pending_.value(it.key()) == it.value())
        {
            pending_.remove(it.key());
        }
    }
    return success && pending_.isEmpty();
}

void AutoSaveService::discardPendingSave(qint64 noteId)
{
    pending_.remove(noteId);
    conflicts_.remove(noteId);
    if (pending_.isEmpty())
        timer_->stop();
}

void AutoSaveService::discardPendingSaves()
{
    timer_->stop();
    pending_.clear();
    conflicts_.clear();
}
