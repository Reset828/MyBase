#include "aimenucontroller.h"

#include "applicationcontext.h"
#include "aicredentials.h"
#include "aiwritingservice.h"
#include "noteeditor.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QTextCursor>
#include <QTextEdit>
#include <QVBoxLayout>
#include <QWidgetAction>

AiMenuController::AiMenuController(ApplicationContext& context, QMainWindow& window,
                                   CurrentEditorFn currentEditor, IsEncryptedOpenFn isEncryptedOpen,
                                   QObject* parent)
    : QObject(parent),
      context_(context),
      window_(window),
      currentEditor_(std::move(currentEditor)),
      isEncryptedOpen_(std::move(isEncryptedOpen))
{
}

void AiMenuController::attachMenu(QMenu* aiMenu)
{
    QAction* configureAi = aiMenu->addAction(QStringLiteral("配置兼容接口…"));
    QWidgetAction* modelAction = new QWidgetAction(aiMenu);
    QWidget* modelWidget = new QWidget(aiMenu);
    auto* modelLayout = new QHBoxLayout(modelWidget);
    modelLayout->setContentsMargins(8, 2, 8, 2);
    modelLayout->addWidget(new QLabel(QStringLiteral("模型"), modelWidget));
    aiModelSelector_ = new QComboBox(modelWidget);
    aiModelSelector_->setMinimumWidth(220);
    modelLayout->addWidget(aiModelSelector_);
    modelAction->setDefaultWidget(modelWidget);
    aiMenu->addAction(modelAction);
    QAction* fetchModels = aiMenu->addAction(QStringLiteral("获取模型列表…"));
    aiMenu->addSeparator();

    const QString currentModel = context_.settings().aiModel();
    const QStringList savedModels = context_.settings().aiModels();
    aiModelSelector_->addItems(savedModels);
    if (!currentModel.trimmed().isEmpty() && aiModelSelector_->findText(currentModel) < 0)
        aiModelSelector_->addItem(currentModel);
    if (aiModelSelector_->count() > 0)
    {
        const int currentIndex = qMax(0, aiModelSelector_->findText(currentModel));
        aiModelSelector_->setCurrentIndex(currentIndex);
        context_.ai().setModel(aiModelSelector_->currentText());
    }
    else
    {
        aiModelSelector_->addItem(QStringLiteral("请先获取模型列表"));
    }
    connect(aiModelSelector_, &QComboBox::currentTextChanged, this, [this](const QString& model)
            {
        if (model.trimmed().isEmpty() || model == QStringLiteral("请先获取模型列表")) return;
        context_.ai().setModel(model);
        context_.settings().setAiModel(model); });
    connect(fetchModels, &QAction::triggered, this, [this]()
            {
        window_.statusBar()->showMessage(QStringLiteral("正在获取 AI 模型列表…"), 5000);
        context_.ai().fetchModels(); });
    connect(&context_.ai(), &AiWritingService::modelsFetched, this, [this](const QStringList& models)
            {
        if (!aiModelSelector_) return;
        const QString selected = context_.ai().model();
        aiModelSelector_->blockSignals(true);
        aiModelSelector_->clear();
        aiModelSelector_->addItems(models);
        const int selectedIndex = aiModelSelector_->findText(selected);
        aiModelSelector_->setCurrentIndex(selectedIndex >= 0 ? selectedIndex : 0);
        aiModelSelector_->blockSignals(false);
        const QString model = aiModelSelector_->currentText();
        context_.ai().setModel(model);
        context_.settings().setAiModels(models);
        context_.settings().setAiModel(model);
        window_.statusBar()->showMessage(QStringLiteral("已获取 %1 个 AI 模型").arg(models.size()), 5000); });
    connect(&context_.ai(), &AiWritingService::modelsFetchFailed, this, [this](const QString& message)
            {
        window_.statusBar()->showMessage(message, 7000);
        QMessageBox::warning(&window_, QStringLiteral("获取模型列表失败"), message); });
    QAction* streamingAi = aiMenu->addAction(QStringLiteral("流式显示生成内容"));
    streamingAi->setCheckable(true);
    streamingAi->setChecked(context_.ai().streamingEnabled());
    connect(streamingAi, &QAction::toggled, this, [this](bool enabled)
            {
        context_.ai().setStreamingEnabled(enabled);
        context_.settings().setAiStreamingEnabled(enabled); });
    QAction* contextLimit = aiMenu->addAction(QStringLiteral("上下文字符上限…"));
    connect(contextLimit, &QAction::triggered, this, [this]()
            {
        bool ok = false;
        const int characters = QInputDialog::getInt(&window_, QStringLiteral("AI 上下文限制"),
            QStringLiteral("最大上下文字符数（不是 token 数）"),
            context_.settings().aiMaxContextChars(), 1000, 1000000, 1000, &ok);
        if (!ok) return;
        context_.ai().setMaxContextChars(characters);
        context_.settings().setAiMaxContextChars(characters); });
    QAction* cancelAi = aiMenu->addAction(QStringLiteral("取消当前请求"));
    aiMenu->addSeparator();
    connect(&context_.ai(), &AiWritingService::streamChunk, this, [this](const QString& chunk)
            {
        if (aiStreamPreview_) {
            aiStreamPreview_->moveCursor(QTextCursor::End);
            aiStreamPreview_->insertPlainText(chunk);
        } });
    connect(&context_.ai(), &AiWritingService::streamReset, this, [this]()
            {
        if (aiStreamPreview_) aiStreamPreview_->clear(); });
    connect(&context_.ai(), &AiWritingService::requestStateChanged, this, [this](bool running)
            {
        if (running || !aiStreamDialog_) return;
        if (aiStreamPreview_) {
            aiStreamPreview_->clear();
            aiStreamPreview_->setPlainText(QStringLiteral("AI 请求已取消或失败。"));
        }
        clearStreamUi(); });
    const QStringList aiOperations{QStringLiteral("续写"), QStringLiteral("改写"), QStringLiteral("摘要"), QStringLiteral("生成大纲")};
    for (const QString& operation : aiOperations)
    {
        QAction* action = aiMenu->addAction(operation);
        connect(action, &QAction::triggered, this, [this, operation]()
                {
            NoteEditor* editor = currentEditor_ ? currentEditor_() : nullptr;
            if (!editor) return;
            const qint64 noteId = editor->currentNoteId();
            const bool encrypted = isEncryptedOpen_ && isEncryptedOpen_(noteId);
            const QStringList scopes{QStringLiteral("选中文本"), QStringLiteral("当前段落"), QStringLiteral("整篇笔记")};
            bool scopeAccepted = false;
            const QString scope = QInputDialog::getItem(&window_, QStringLiteral("AI 内容范围"), QStringLiteral("选择发送到 AI 的内容"), scopes, editor->textCursor().hasSelection() ? 0 : 2, false, &scopeAccepted);
            if (!scopeAccepted) return;
            QTextCursor sourceCursor = editor->textCursor();
            if (scope == scopes.at(0) && !sourceCursor.hasSelection()) {
                QMessageBox::information(&window_, QStringLiteral("AI 内容范围"), QStringLiteral("请先选中要处理的文本。"));
                return;
            }
            QString source;
            int selectionStart = -1;
            int selectionEnd = -1;
            if (scope == scopes.at(0)) {
                source = sourceCursor.selectedText();
                selectionStart = sourceCursor.selectionStart();
                selectionEnd = sourceCursor.selectionEnd();
            } else if (scope == scopes.at(1)) {
                sourceCursor.select(QTextCursor::BlockUnderCursor);
                source = sourceCursor.selectedText();
                selectionStart = sourceCursor.selectionStart();
                selectionEnd = sourceCursor.selectionEnd();
            } else {
                source = editor->content();
            }
            if (encrypted && QMessageBox::warning(&window_, QStringLiteral("发送加密笔记"),
                    QStringLiteral("加密笔记正文将发送到所配置的第三方 AI 服务。仅在你明确同意后继续。"),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) return;
            if (!context_.ai().configured()) {
                QMessageBox::information(&window_, QStringLiteral("AI 配置"), QStringLiteral("请先配置接口地址和 API 密钥。"));
                return;
            }
            aiTargetEditor_ = editor;
            aiTargetNoteId_ = noteId;
            aiTargetSelectionStart_ = selectionStart;
            aiTargetSelectionEnd_ = selectionEnd;
            aiTargetDocumentSnapshot_ = editor->content();
            if (context_.ai().streamingEnabled()) {
                auto* streamDialog = new QDialog(&window_);
                streamDialog->setAttribute(Qt::WA_DeleteOnClose);
                streamDialog->setWindowTitle(QStringLiteral("AI 正在生成"));
                streamDialog->resize(680, 420);
                auto* streamLayout = new QVBoxLayout(streamDialog);
                aiStreamPreview_ = new QTextEdit(streamDialog);
                aiStreamPreview_->setReadOnly(true);
                streamLayout->addWidget(aiStreamPreview_);
                auto* streamButtons = new QDialogButtonBox(streamDialog);
                QPushButton* cancelStream = streamButtons->addButton(QStringLiteral("取消生成"), QDialogButtonBox::RejectRole);
                streamLayout->addWidget(streamButtons);
                connect(cancelStream, &QPushButton::clicked, this, [this, streamDialog]() {
                    context_.ai().cancel();
                    streamDialog->close();
                });
                aiStreamDialog_ = streamDialog;
                streamDialog->show();
            }
            if (!context_.ai().request(operation, source)) {
                resetRequestState();
                window_.statusBar()->showMessage(QStringLiteral("AI 请求未启动"));
            } });
    }
    connect(configureAi, &QAction::triggered, this, [this]()
            {
        bool ok = false;
        const QString endpoint = QInputDialog::getText(&window_, QStringLiteral("AI 接口"), QStringLiteral("第一步：兼容 Chat Completions 的 HTTPS 请求 URL（例如 /v1/chat/completions）"), QLineEdit::Normal, context_.settings().aiEndpoint().toString(), &ok);
        const QUrl endpointUrl(endpoint.trimmed());
        if (!ok || endpointUrl.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) != 0 || !endpointUrl.isValid() || endpointUrl.host().isEmpty()) {
            if (ok) QMessageBox::warning(&window_, QStringLiteral("AI 配置"), QStringLiteral("请输入包含主机名的有效 HTTPS 接口地址。"));
            return;
        }
        const QString key = QInputDialog::getText(&window_, QStringLiteral("AI 密钥"), QStringLiteral("第二步：API Key（使用 Windows 凭据管理器安全保存）"), QLineEdit::Password, QString(), &ok);
        if (!ok || key.isEmpty()) return;
        if (!AiCredentialStore::saveApiKey(key)) {
            QMessageBox::warning(&window_, QStringLiteral("AI 配置"), QStringLiteral("无法使用系统凭据库保存密钥；密钥未写入普通设置。"));
            return;
        }
        const QString previousEndpoint = context_.settings().aiEndpoint().toString();
        if (previousEndpoint != endpoint.trimmed()) {
            context_.settings().clearAiModelSelection();
            if (aiModelSelector_) {
                aiModelSelector_->blockSignals(true);
                aiModelSelector_->clear();
                aiModelSelector_->addItem(QStringLiteral("请先获取模型列表"));
                aiModelSelector_->setCurrentIndex(0);
                aiModelSelector_->blockSignals(false);
            }
            context_.ai().setModel(QString());
        }
        context_.settings().setAiEndpoint(endpointUrl);
        context_.ai().setEndpoint(endpointUrl);
        if (QMessageBox::question(&window_, QStringLiteral("获取模型列表"), QStringLiteral("第三步：是否立即从该接口获取可用模型列表？"), QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes) == QMessageBox::Yes) {
            window_.statusBar()->showMessage(QStringLiteral("正在获取 AI 模型列表…"), 5000);
            context_.ai().fetchModels();
        } else {
            QMessageBox::information(&window_, QStringLiteral("AI 配置"), QStringLiteral("接口和密钥已保存；请从 AI 写作菜单的模型下拉框选择模型，或稍后获取模型列表。"));
        } });
    connect(cancelAi, &QAction::triggered, this, [this]()
            {
        context_.ai().cancel();
        resetRequestState(); });
    connect(&context_.ai(), &AiWritingService::completed, this, [this](const QString& result)
            {
        QPointer<NoteEditor> editor = aiTargetEditor_;
        if (!editor || editor->currentNoteId() != aiTargetNoteId_) {
            resetRequestState();
            return;
        }
        const bool encryptedTarget = isEncryptedOpen_ && isEncryptedOpen_(aiTargetNoteId_);
        clearStreamUi();
        aiTargetEditor_.clear();
        aiTargetNoteId_ = -1;
        QDialog dialog(&window_);
        dialog.setWindowTitle(QStringLiteral("AI 结果预览"));
        dialog.resize(800, 600);
        auto* preview = new QTextEdit(&dialog);
        preview->setReadOnly(true);
        preview->setPlainText(result);
        auto* layout = new QVBoxLayout(&dialog);
        layout->addWidget(new QLabel(encryptedTarget
            ? QStringLiteral("加密笔记的 AI 结果仅供查看；当前版本不会将解密内容重新写回加密存储。")
            : QStringLiteral("检查结果后选择应用方式；编辑器中的文本变更可撤销。"), &dialog));
        layout->addWidget(preview);
        auto* buttons = new QDialogButtonBox(&dialog);
        QPushButton* replaceButton = nullptr;
        QPushButton* appendButton = nullptr;
        QPushButton* copyButton = nullptr;
        if (!encryptedTarget) {
            replaceButton = buttons->addButton(QStringLiteral("替换目标文本"), QDialogButtonBox::AcceptRole);
            appendButton = buttons->addButton(QStringLiteral("追加到文末"), QDialogButtonBox::ActionRole);
            copyButton = buttons->addButton(QStringLiteral("复制结果"), QDialogButtonBox::ActionRole);
        }
        buttons->addButton(QDialogButtonBox::Close);
        layout->addWidget(buttons);
        int applyMode = 0;
        if (replaceButton) QObject::connect(replaceButton, &QPushButton::clicked, &dialog, [&]() { applyMode = 1; dialog.accept(); });
        if (appendButton) QObject::connect(appendButton, &QPushButton::clicked, &dialog, [&]() { applyMode = 2; dialog.accept(); });
        if (copyButton) QObject::connect(copyButton, &QPushButton::clicked, &dialog, [&]() { QApplication::clipboard()->setText(result); window_.statusBar()->showMessage(QStringLiteral("AI 结果已复制"), 3000); });
        QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
        dialog.exec();
        if (editor && applyMode == 1) {
            if (editor->content() != aiTargetDocumentSnapshot_) {
                QMessageBox::warning(&window_, QStringLiteral("AI 结果未应用"), QStringLiteral("请求期间笔记内容已更改。为避免覆盖新编辑，请重新发起 AI 请求。"));
            } else {
                editor->applyAiResult(result, aiTargetSelectionStart_, aiTargetSelectionEnd_);
            }
        } else if (editor && applyMode == 2) {
            if (editor->content() != aiTargetDocumentSnapshot_) {
                QMessageBox::warning(&window_, QStringLiteral("AI 结果未应用"), QStringLiteral("请求期间笔记内容已更改，未追加旧上下文生成的结果。"));
            } else {
                editor->applyAiResult(result, -1, -1, true);
            }
        }
        aiTargetSelectionStart_ = aiTargetSelectionEnd_ = -1;
        aiTargetDocumentSnapshot_.clear(); });
    connect(&context_.ai(), &AiWritingService::failed, this, [this](const QString& message)
            {
        clearStreamUi();
        resetRequestState();
        QMessageBox::warning(&window_, QStringLiteral("AI 请求失败"), message); });
}

void AiMenuController::resetRequestState()
{
    aiTargetEditor_.clear();
    aiTargetNoteId_ = -1;
    aiTargetSelectionStart_ = aiTargetSelectionEnd_ = -1;
    aiTargetDocumentSnapshot_.clear();
}

void AiMenuController::clearStreamUi()
{
    if (aiStreamDialog_)
        aiStreamDialog_->close();
    aiStreamDialog_.clear();
    aiStreamPreview_.clear();
}
