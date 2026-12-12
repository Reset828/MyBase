#ifndef COLLABORATIONCONTROLLER_H
#define COLLABORATIONCONTROLLER_H

#include <QObject>
#include <QMetaObject>
#include <QSet>
#include <QString>
#include <functional>

class QMenu;
class QAction;
class NoteEditor;
class NoteManager;
class CollaborationClient;

// 实时协作会话管理：加入/断开、成员与远端光标、远端内容回放与回传抑制。
class CollaborationController final : public QObject
{
    Q_OBJECT
public:
    using CurrentEditorFn = std::function<NoteEditor*()>;
    using EditorForNoteFn = std::function<NoteEditor*(qint64)>;
    using IsEncryptedOpenFn = std::function<bool(qint64)>;
    using StatusMessageFn = std::function<void(const QString&, int)>;

    CollaborationController(CollaborationClient& client, NoteManager& notes, QWidget* dialogParent,
                            CurrentEditorFn currentEditor, EditorForNoteFn editorForNote,
                            IsEncryptedOpenFn isEncryptedOpen, StatusMessageFn statusMessage,
                            QObject* parent = nullptr);
    ~CollaborationController() override;

    void attachMenu(QMenu* toolsMenu);

    bool isActive() const { return sessionActive_; }
    void handleTabSwitched(qint64 noteId);
    void handleTabClosed(qint64 noteId);
    bool forwardLocalEdit(qint64 noteId, const QString& content);

private slots:
    void start();
    void disconnectSession();

private:
    void ensureSignalConnections();

    CollaborationClient& client_;
    NoteManager& notes_;
    QWidget* dialogParent_;
    CurrentEditorFn currentEditor_;
    EditorForNoteFn editorForNote_;
    IsEncryptedOpenFn isEncryptedOpen_;
    StatusMessageFn statusMessage_;

    QAction* disconnectAction_ = nullptr;
    bool sessionActive_ = false;
    bool signalsConnected_ = false;
    bool applyingRemoteEdit_ = false;
    qint64 noteId_ = -1;
    QSet<QString> peers_;
    QMetaObject::Connection cursorConnection_;
};

#endif // COLLABORATIONCONTROLLER_H
