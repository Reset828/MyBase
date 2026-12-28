#ifndef SESSIONSERVICE_H
#define SESSIONSERVICE_H

#include <QObject>
#include <QMap>
#include <QSet>
#include <QString>
#include <QVector>
#include <functional>

class AppSettings;
class NoteManager;

struct SessionTabState
{
    qint64 noteId = -1;
    int cursor = 0;
    int scroll = 0;
    int selectionStart = -1;
    int selectionEnd = -1;
    int mode = 0;
};

struct SessionSnapshot
{
    QString query;
    int tagMatchModeIndex = 0;
    QSet<qint64> selectedTags;
    QVector<SessionTabState> openNotes;
    qint64 activeNoteId = -1;
    QMap<qint64, QString> drafts;
    QMap<qint64, qint64> draftRevisions;
};

// 会话快照：异常退出标记、打开笔记、筛选状态与未保存草稿的持久化与恢复，沿用既有设置键名与数据格式。
class SessionService final : public QObject
{
    Q_OBJECT
public:
    explicit SessionService(AppSettings& settings, NoteManager& notes, QObject* parent = nullptr);

    void markSessionActive();
    void markSessionClean();
    bool isUncleanShutdown() const;
    void clearSavedSession();

    bool saveSnapshot(const SessionSnapshot& snapshot);
    SessionSnapshot loadSnapshot() const;

    // 周期性把 provider 提供的快照写入设置。
    void startPeriodicSnapshot(std::function<SessionSnapshot()> provider, int intervalMs = 10000);

private:
    AppSettings& settings_;
    NoteManager& notes_;
};

#endif // SESSIONSERVICE_H
