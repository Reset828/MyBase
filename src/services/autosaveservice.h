#ifndef AUTOSAVESERVICE_H
#define AUTOSAVESERVICE_H

#include <QObject>
#include <QMap>
#include <QSet>
#include <QString>
#include <functional>

class NoteManager;
class QTimer;
struct Note;

// 自动保存：按笔记 ID 合并待保存内容并延迟提交；保存失败保留草稿，被排除的笔记（如打开中的加密笔记）跳过。
class AutoSaveService final : public QObject
{
    Q_OBJECT
public:
    using ExclusionFilter = std::function<bool(qint64)>;

    explicit AutoSaveService(NoteManager& notes, QObject* parent = nullptr);

    void setExclusionFilter(ExclusionFilter filter);
    void trackOpenedNote(const Note& note);
    void restoreDraft(qint64 noteId, const QString& content, qint64 originalRevision);
    bool saveRevision(qint64 noteId, const QString& title, const QString& content);

    // 合并写入待保存内容并启动延迟定时器。
    void scheduleSave(qint64 noteId, const QString& content);

    // 立即提交全部待保存内容；成功后仅清除与本次保存内容一致的草稿。返回是否全部成功。
    bool flushPendingSaves();

    void discardPendingSaves();
    void discardPendingSave(qint64 noteId);
    bool hasPendingSaves() const { return !pending_.isEmpty(); }
    QMap<qint64, QString> pendingContents() const { return pending_; }
    QMap<qint64, qint64> pendingRevisions() const;

signals:
    void saveConflict(qint64 noteId);

private:
    bool save(qint64 noteId, const QString& content, const QString* replacementTitle);
    bool conflict(qint64 noteId);

    NoteManager& notes_;
    QTimer* timer_;
    QMap<qint64, QString> pending_;
    QMap<qint64, qint64> revisions_;
    QSet<qint64> conflicts_;
    ExclusionFilter excluded_;
};

#endif // AUTOSAVESERVICE_H
