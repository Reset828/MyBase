#ifndef AIMENUCONTROLLER_H
#define AIMENUCONTROLLER_H

#include <QObject>
#include <QPointer>
#include <QString>
#include <functional>

class QComboBox;
class QDialog;
class QMainWindow;
class QMenu;
class QTextEdit;
class AppSettings;
class AiWritingService;
class NoteEditor;

// AI 写作菜单的完整交互：接口配置、模型选择、请求发起、流式预览与结果应用。
class AiMenuController final : public QObject
{
    Q_OBJECT
public:
    using CurrentEditorFn = std::function<NoteEditor*()>;
    using IsEncryptedOpenFn = std::function<bool(qint64)>;

    AiMenuController(AiWritingService& ai, AppSettings& settings, QMainWindow& window,
                     CurrentEditorFn currentEditor, IsEncryptedOpenFn isEncryptedOpen,
                     QObject* parent = nullptr);

    void attachMenu(QMenu* aiMenu);

private:
    void resetRequestState();
    void clearStreamUi();

    AiWritingService& ai_;
    AppSettings& settings_;
    QMainWindow& window_;
    CurrentEditorFn currentEditor_;
    IsEncryptedOpenFn isEncryptedOpen_;

    QComboBox* aiModelSelector_ = nullptr;
    QPointer<QDialog> aiStreamDialog_;
    QPointer<QTextEdit> aiStreamPreview_;
    QPointer<NoteEditor> aiTargetEditor_;
    qint64 aiTargetNoteId_ = -1;
    int aiTargetSelectionStart_ = -1;
    int aiTargetSelectionEnd_ = -1;
    QString aiTargetDocumentSnapshot_;
};

#endif // AIMENUCONTROLLER_H
