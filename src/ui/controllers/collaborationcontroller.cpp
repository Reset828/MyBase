#include "collaborationcontroller.h"

#include "collaboration/collaboration_client.h"
#include "notemanager.h"
#include "noteeditor.h"

#include <QAction>
#include <QGuiApplication>
#include <QInputDialog>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>

CollaborationController::CollaborationController(CollaborationClient& client, NoteManager& notes,
                                                 QWidget* dialogParent, CurrentEditorFn currentEditor,
                                                 EditorForNoteFn editorForNote,
                                                 IsEncryptedOpenFn isEncryptedOpen,
                                                 StatusMessageFn statusMessage, QObject* parent)
    : QObject(parent),
      client_(client),
      notes_(notes),
      dialogParent_(dialogParent),
      currentEditor_(std::move(currentEditor)),
      editorForNote_(std::move(editorForNote)),
      isEncryptedOpen_(std::move(isEncryptedOpen)),
      statusMessage_(std::move(statusMessage))
{
}

CollaborationController::~CollaborationController()
{
    if (sessionActive_)
    {
        client_.leave();
        QObject::disconnect(cursorConnection_);
    }
}

void CollaborationController::attachMenu(QMenu* toolsMenu)
{
    QAction* collaborateAction = toolsMenu->addAction(QStringLiteral("实时协作连接…"));
    disconnectAction_ = toolsMenu->addAction(QStringLiteral("断开实时协作"));
    disconnectAction_->setEnabled(false);
    connect(collaborateAction, &QAction::triggered, this, &CollaborationController::start);
    connect(disconnectAction_, &QAction::triggered, this, &CollaborationController::disconnectSession);
}

void CollaborationController::ensureSignalConnections()
{
    if (signalsConnected_)
        return;
    connect(&client_, &CollaborationClient::statusMessage, this, [this](const QString& message)
            { if (statusMessage_) statusMessage_(message, 7000); });
    connect(&client_, &CollaborationClient::connected, this, [this]
            { if (statusMessage_) statusMessage_(QStringLiteral("实时协作已连接"), 0); });
    connect(&client_, &CollaborationClient::disconnected, this, [this]
            {
        if (statusMessage_) statusMessage_(QStringLiteral("协作连接已断开，正在等待重连"), 0);
        if (editorForNote_ && noteId_ > 0) {
            if (NoteEditor* target = editorForNote_(noteId_)) {
                target->setReadOnly(false);
                target->clearRemoteSelections();
            }
        }
        peers_.clear(); });
    connect(&client_, &CollaborationClient::roleChanged, this, [this](bool readOnly)
            {
        if (editorForNote_ && noteId_ > 0)
            if (NoteEditor* target = editorForNote_(noteId_)) target->setReadOnly(readOnly); });
    connect(&client_, &CollaborationClient::membersChanged, this, [this](const QStringList& members)
            {
        QSet<QString> current;
        for (const QString& member : members) current.insert(member);
        if (editorForNote_ && noteId_ > 0) {
            if (NoteEditor* target = editorForNote_(noteId_)) {
                for (const QString& peer : peers_) if (!current.contains(peer)) target->removeRemoteSelection(peer);
            }
        }
        peers_ = current;
        if (statusMessage_) statusMessage_(QStringLiteral("协作在线成员：%1").arg(members.size()), 5000); });
    connect(&client_, &CollaborationClient::remoteCursor, this, [this](const QString& peer, const QString& name, int anchor, int position)
            {
        if (editorForNote_ && noteId_ > 0)
            if (NoteEditor* target = editorForNote_(noteId_)) target->setRemoteSelection(peer, name, anchor, position); });
    connect(&client_, &CollaborationClient::markdownChanged, this, [this](const QString& markdown)
            {
        if (!editorForNote_) return;
        NoteEditor* target = editorForNote_(noteId_);
        if (!target || target->content() == markdown) return;
        applyingRemoteEdit_ = true;
        target->setContent(markdown);
        applyingRemoteEdit_ = false; });
    signalsConnected_ = true;
}

void CollaborationController::start()
{
    NoteEditor* editor = currentEditor_ ? currentEditor_() : nullptr;
    if (!editor || editor->currentNoteId() <= 0)
    {
        QMessageBox::information(dialogParent_, QStringLiteral("实时协作"), QStringLiteral("请先打开一篇笔记。"));
        return;
    }
    const qint64 noteId = editor->currentNoteId();
    const Note note = notes_.getNote(noteId);
    if (note.isEncrypted || (isEncryptedOpen_ && isEncryptedOpen_(noteId)))
    {
        QMessageBox::warning(dialogParent_, QStringLiteral("实时协作受限"), QStringLiteral("加密笔记禁止参与实时协作。"));
        return;
    }
    if (sessionActive_)
    {
        QMessageBox::information(dialogParent_, QStringLiteral("实时协作"), QStringLiteral("请先断开当前协作会话。"));
        return;
    }
    const QString address = QInputDialog::getText(dialogParent_, QStringLiteral("实时协作"), QStringLiteral("WebSocket 服务地址（ws:// 或 wss://）"), QLineEdit::Normal, QStringLiteral("ws://127.0.0.1:8765"));
    if (address.isEmpty())
        return;
    const QString room = QInputDialog::getText(dialogParent_, QStringLiteral("实时协作"), QStringLiteral("房间 ID"));
    if (room.isEmpty())
        return;
    const QString token = QInputDialog::getText(dialogParent_, QStringLiteral("实时协作"), QStringLiteral("一次性/可撤销邀请令牌"), QLineEdit::Password);
    if (token.isEmpty())
        return;
    const QString name = QInputDialog::getText(dialogParent_, QStringLiteral("实时协作"), QStringLiteral("显示名称"), QLineEdit::Normal, QGuiApplication::applicationDisplayName());
    if (name.isEmpty())
        return;
    const auto confirm = QMessageBox::warning(dialogParent_, QStringLiteral("确认同步笔记内容"),
                                              QStringLiteral("笔记内容及后续编辑将同步至配置的协作服务器，并由服务端持久化。请确认该服务器可信。加密笔记不允许协作。"),
                                              QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (confirm != QMessageBox::Yes)
        return;
    ensureSignalConnections();
    noteId_ = noteId;
    QString error;
    if (!client_.join(QUrl(address), room, token, name, editor->content(), note.isEncrypted, true, &error))
    {
        noteId_ = -1;
        QMessageBox::warning(dialogParent_, QStringLiteral("无法加入协作"), error);
        return;
    }
    sessionActive_ = true;
    if (disconnectAction_)
        disconnectAction_->setEnabled(true);
    QObject::disconnect(cursorConnection_);
    cursorConnection_ = connect(editor, &NoteEditor::cursorSelectionChanged, &client_,
                                [this](int anchor, int position) { client_.sendCursor(anchor, position); });
}

void CollaborationController::disconnectSession()
{
    if (!sessionActive_)
        return;
    const qint64 noteId = noteId_;
    client_.leave();
    QObject::disconnect(cursorConnection_);
    peers_.clear();
    noteId_ = -1;
    sessionActive_ = false;
    if (disconnectAction_)
        disconnectAction_->setEnabled(false);
    if (editorForNote_ && noteId > 0)
    {
        if (NoteEditor* editor = editorForNote_(noteId))
        {
            editor->setReadOnly(false);
            editor->clearRemoteSelections();
        }
    }
    if (statusMessage_)
        statusMessage_(QStringLiteral("已断开实时协作"), 0);
}

void CollaborationController::handleTabSwitched(qint64 noteId)
{
    if (sessionActive_ && noteId != noteId_)
        disconnectSession();
}

void CollaborationController::handleTabClosed(qint64 noteId)
{
    if (sessionActive_ && noteId == noteId_)
    {
        disconnectSession();
        if (statusMessage_)
            statusMessage_(QStringLiteral("协作笔记标签页已关闭，协作已断开"), 5000);
    }
}

bool CollaborationController::forwardLocalEdit(qint64 noteId, const QString& content)
{
    if (!sessionActive_ || noteId != noteId_ || applyingRemoteEdit_)
        return false;
    QString collaborationError;
    if (!client_.setLocalMarkdown(content, &collaborationError) && statusMessage_)
        statusMessage_(collaborationError, 5000);
    return true;
}
