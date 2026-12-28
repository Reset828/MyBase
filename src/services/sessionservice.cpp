#include "sessionservice.h"

#include "appsettings.h"
#include "notemanager.h"
#include "sessionstate.h"

#include <QSettings>
#include <QTimer>
#include <QDebug>

SessionService::SessionService(AppSettings& settings, NoteManager& notes, QObject* parent)
    : QObject(parent), settings_(settings), notes_(notes)
{
}

void SessionService::markSessionActive()
{
    settings_.qSettings().setValue(QStringLiteral("session/unclean"), true);
    settings_.qSettings().sync();
}

void SessionService::markSessionClean()
{
    settings_.qSettings().setValue(QStringLiteral("session/unclean"), false);
    settings_.qSettings().sync();
}

bool SessionService::isUncleanShutdown() const
{
    return settings_.qSettings().value(QStringLiteral("session/unclean"), false).toBool();
}

void SessionService::clearSavedSession()
{
    QSettings& settings = settings_.qSettings();
    settings.remove(QStringLiteral("session/openNotes"));
    settings.remove(QStringLiteral("session/pendingDrafts"));
    settings.remove(QStringLiteral("session/activeNote"));
    settings.remove(QStringLiteral("session/query"));
    settings.remove(QStringLiteral("session/selectedTags"));
    settings.remove(QStringLiteral("session/tagMatchMode"));
}

bool SessionService::saveSnapshot(const SessionSnapshot& snapshot)
{
    // Protect every draft before replacing the last complete recovery snapshot.
    QMap<qint64, QByteArray> protectedDrafts;
    for (auto it = snapshot.drafts.cbegin(); it != snapshot.drafts.cend(); ++it)
    {
        if (snapshot.draftRevisions.value(it.key()) <= 0)
        {
            const Note note = notes_.getNote(it.key());
            if (note.id <= 0 || note.isEncrypted || note.isDeleted)
                return false;
        }
        QString error;
        const auto data = SessionState::protectDraft(it.value(), &error);
        if (data.isEmpty())
        {
            qWarning() << "无法安全持久化草稿：" << error;
            return false;
        }
        protectedDrafts.insert(it.key(), data);
    }
    QSettings& settings = settings_.qSettings();
    settings.setValue(QStringLiteral("session/query"), snapshot.query);
    settings.setValue(QStringLiteral("session/tagMatchMode"), snapshot.tagMatchModeIndex);
    settings.beginWriteArray(QStringLiteral("session/selectedTags"));
    int tagIndex = 0;
    for (qint64 tagId : snapshot.selectedTags)
    {
        settings.setArrayIndex(tagIndex++);
        settings.setValue(QStringLiteral("id"), tagId);
    }
    settings.endArray();
    settings.beginWriteArray(QStringLiteral("session/openNotes"));
    int savedIndex = 0;
    QSet<qint64> savedIds;
    for (const SessionTabState& tab : snapshot.openNotes)
    {
        savedIds.insert(tab.noteId);
        settings.setArrayIndex(savedIndex++);
        settings.setValue(QStringLiteral("id"), tab.noteId);
        settings.setValue(QStringLiteral("cursor"), tab.cursor);
        settings.setValue(QStringLiteral("scroll"), tab.scroll);
        settings.setValue(QStringLiteral("selectionStart"), tab.selectionStart);
        settings.setValue(QStringLiteral("selectionEnd"), tab.selectionEnd);
        settings.setValue(QStringLiteral("mode"), tab.mode);
    }
    // A tab closed just before a failed save may no longer be in the view.
    for (auto it = snapshot.drafts.cbegin(); it != snapshot.drafts.cend(); ++it)
    {
        if (savedIds.contains(it.key()))
            continue;
        settings.setArrayIndex(savedIndex++);
        settings.remove(QString());
        settings.setValue(QStringLiteral("id"), it.key());
    }
    settings.endArray();
    settings.setValue(QStringLiteral("session/activeNote"), snapshot.activeNoteId);
    settings.beginWriteArray(QStringLiteral("session/pendingDrafts"));
    int draftIndex = 0;
    for (auto it = snapshot.drafts.cbegin(); it != snapshot.drafts.cend(); ++it)
    {
        const qint64 revision = snapshot.draftRevisions.value(it.key());
        settings.setArrayIndex(draftIndex++);
        settings.remove(QStringLiteral("content"));
        settings.remove(QStringLiteral("contentProtected"));
        settings.setValue(QStringLiteral("id"), it.key());
        settings.setValue(QStringLiteral("revision"), revision);
        settings.setValue(QStringLiteral("contentProtected"), protectedDrafts.value(it.key()));
    }
    settings.endArray();
    settings.sync();
    return settings.status() == QSettings::NoError;
}

SessionSnapshot SessionService::loadSnapshot() const
{
    QSettings& settings = settings_.qSettings();
    SessionSnapshot snapshot;
    snapshot.query = settings.value(QStringLiteral("session/query")).toString();
    snapshot.tagMatchModeIndex = settings.value(QStringLiteral("session/tagMatchMode"), 0).toInt();
    const int selectedTagCount = settings.beginReadArray(QStringLiteral("session/selectedTags"));
    for (int i = 0; i < selectedTagCount; ++i)
    {
        settings.setArrayIndex(i);
        snapshot.selectedTags.insert(settings.value(QStringLiteral("id"), -1).toLongLong());
    }
    settings.endArray();
    snapshot.activeNoteId = settings.value(QStringLiteral("session/activeNote"), -1).toLongLong();
    const int openCount = settings.beginReadArray(QStringLiteral("session/openNotes"));
    for (int i = 0; i < openCount; ++i)
    {
        settings.setArrayIndex(i);
        SessionTabState tab;
        tab.noteId = settings.value(QStringLiteral("id"), -1).toLongLong();
        tab.cursor = settings.value(QStringLiteral("cursor")).toInt();
        tab.scroll = settings.value(QStringLiteral("scroll")).toInt();
        tab.selectionStart = settings.value(QStringLiteral("selectionStart"), -1).toInt();
        tab.selectionEnd = settings.value(QStringLiteral("selectionEnd"), -1).toInt();
        tab.mode = settings.value(QStringLiteral("mode"), 0).toInt();
        if (tab.noteId > 0)
            snapshot.openNotes.append(tab);
    }
    settings.endArray();
    const int draftCount = settings.beginReadArray(QStringLiteral("session/pendingDrafts"));
    for (int i = 0; i < draftCount; ++i)
    {
        settings.setArrayIndex(i);
        const qint64 noteId = settings.value(QStringLiteral("id"), -1).toLongLong();
        bool draftOk = false;
        const QString content = SessionState::unprotectDraft(settings.value(QStringLiteral("contentProtected")).toByteArray(), &draftOk);
        if (noteId > 0 && draftOk)
        {
            snapshot.drafts.insert(noteId, content);
            snapshot.draftRevisions.insert(noteId, settings.value(QStringLiteral("revision"), 0).toLongLong());
        }
    }
    settings.endArray();
    return snapshot;
}

void SessionService::startPeriodicSnapshot(std::function<SessionSnapshot()> provider, int intervalMs)
{
    auto* timer = new QTimer(this);
    timer->setInterval(intervalMs);
    connect(timer, &QTimer::timeout, this, [this, provider]() { saveSnapshot(provider()); });
    timer->start();
}
