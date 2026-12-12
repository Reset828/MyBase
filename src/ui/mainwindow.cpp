#include "mainwindow.h"
#include "applicationcontext.h"
#include "aimenucontroller.h"
#include "controllers/templatecontroller.h"
#include "controllers/bookmarkcontroller.h"
#include "controllers/collaborationcontroller.h"
#include "controllers/searchcontroller.h"
#include "passworddialog.h"
#include "encryptednotesdialog.h"
#include "contentdelivery.h"
#include "markdownhtmlrenderer.h"
#include "autosaveservice.h"
#include "sessionservice.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QMessageBox>
#include <QInputDialog>
#include <QFileDialog>
#include <QProgressDialog>
#include <QFileInfo>
#include <QCoreApplication>
#include <QFile>
#include <algorithm>
#include <QTextEdit>
#include <QDateTime>
#include <QUrl>
#include <QPushButton>
#include <QSharedPointer>
#include <atomic>
#include <QColor>
#include <QTextCursor>
#include <QListWidget>
#include <QPointer>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFutureWatcher>
#include <QLineEdit>
#include <QTimer>
#include <QtConcurrent>
#include <functional>

namespace
{
void highlightLineDiff(QTextEdit* oldView, QTextEdit* newView, const QString& oldText, const QString& newText)
{
    const QStringList oldLines = oldText.split(QLatin1Char('\n'));
    const QStringList newLines = newText.split(QLatin1Char('\n'));
    QSet<int> removed;
    QSet<int> added;
    const qint64 cells = static_cast<qint64>(oldLines.size() + 1) * (newLines.size() + 1);
    if (cells <= 1000000)
    {
        const int width = newLines.size() + 1;
        QVector<int> lcs(static_cast<int>(cells), 0);
        for (int i = oldLines.size() - 1; i >= 0; --i)
        {
            for (int j = newLines.size() - 1; j >= 0; --j)
            {
                const int index = i * width + j;
                lcs[index] = oldLines.at(i) == newLines.at(j)
                                 ? 1 + lcs[(i + 1) * width + j + 1]
                                 : qMax(lcs[(i + 1) * width + j], lcs[i * width + j + 1]);
            }
        }
        int i = 0, j = 0;
        while (i < oldLines.size() && j < newLines.size())
        {
            if (oldLines.at(i) == newLines.at(j))
            {
                ++i;
                ++j;
            }
            else if (lcs[(i + 1) * width + j] >= lcs[i * width + j + 1])
                removed.insert(i++);
            else
                added.insert(j++);
        }
        while (i < oldLines.size())
            removed.insert(i++);
        while (j < newLines.size())
            added.insert(j++);
    }
    else
    {
        const int common = qMin(oldLines.size(), newLines.size());
        for (int i = 0; i < common; ++i)
        {
            if (oldLines.at(i) != newLines.at(i))
            {
                removed.insert(i);
                added.insert(i);
            }
        }
        for (int i = common; i < oldLines.size(); ++i)
            removed.insert(i);
        for (int i = common; i < newLines.size(); ++i)
            added.insert(i);
    }
    const auto apply = [](QTextEdit* view, const QSet<int>& lines, const QColor& color)
    {
        for (int line : lines)
        {
            QTextBlock block = view->document()->findBlockByNumber(line);
            if (!block.isValid())
                continue;
            QTextCursor cursor(block);
            cursor.select(QTextCursor::LineUnderCursor);
            QTextCharFormat format;
            format.setBackground(color);
            cursor.mergeCharFormat(format);
        }
    };
    apply(oldView, removed, QColor(255, 220, 220));
    apply(newView, added, QColor(218, 245, 220));
}
} // namespace

MainWindow::MainWindow(ApplicationContext& context, QWidget* parent)
    : QMainWindow(parent), context_(context), noteManager_(nullptr), tagManager_(nullptr),
      searchEngine_(nullptr), noteTabManager_(nullptr), mainSplitter_(nullptr),
      leftSplitter_(nullptr), leftPanel_(nullptr), leftLayout_(nullptr),
      tagLabel_(nullptr), tagTreeView_(nullptr), knowledgeNavigationTabs_(nullptr),
      outlineView_(nullptr), outlineModel_(nullptr), centerPanel_(nullptr),
      centerLayout_(nullptr), searchLineEdit_(nullptr), tagMatchModeCombo_(nullptr), noteListView_(nullptr),
      searchResultModel_(nullptr), noteListModel_(nullptr),
      menuBar_(nullptr), toolBar_(nullptr), statusBar_(nullptr),
      actionNewNote_(nullptr), actionDeleteNote_(nullptr), actionEncryptNote_(nullptr),
      actionOpenEncryptedNotes_(nullptr), actionOpenTrash_(nullptr), actionExit_(nullptr),
      actionAbout_(nullptr)
{
    setWindowTitle("MyBase");
    resize(1200, 800);
    setStyleSheet(getThemeStyleSheet());
}

MainWindow::~MainWindow()
{
    if (searchController_)
    {
        searchController_->shutdown();
    }

    delete noteTabManager_;
    noteTabManager_ = nullptr;
    searchEngine_ = nullptr;
    tagManager_ = nullptr;
    noteManager_ = nullptr;
}

void MainWindow::initialize()
{
    noteManager_ = &context_.notes();
    tagManager_ = &context_.tags();
    searchEngine_ = &context_.search();
    aiController_ = new AiMenuController(context_.ai(), context_.settings(), *this, [this]()
                                         { return noteTabManager_ ? noteTabManager_->currentEditor() : nullptr; }, [this](qint64 noteId)
                                         { return encryptedNotesOpen_.contains(noteId); }, this);

    setupUI();
    createControllers();
    setupMenuBar();
    setupToolBar();
    setupStatusBar();
    setupConnections();
    autoSaveService_ = new AutoSaveService(*noteManager_, this);
    autoSaveService_->setExclusionFilter([this](qint64 noteId)
                                         { return encryptedNotesOpen_.contains(noteId); });
    sessionService_ = new SessionService(context_.settings(), *noteManager_, this);
    sessionService_->markSessionActive();
    sessionService_->startPeriodicSnapshot([this]() { return collectSessionSnapshot(); });
    restoreWindowState();
    loadNotes();
    restoreSessionState();
}

void MainWindow::setupUI()
{
    QWidget* centralWidget = new QWidget(this);
    setCentralWidget(centralWidget);

    QHBoxLayout* mainLayout = new QHBoxLayout(centralWidget);
    mainLayout->setContentsMargins(0, 0, 0, 0);
    mainLayout->setSpacing(0);

    // 创建主分割器
    mainSplitter_ = new QSplitter(Qt::Horizontal);

    // 最左侧：笔记列表面板（宽度250）
    leftPanel_ = new QWidget();
    leftPanel_->setMinimumWidth(200);
    leftPanel_->setStyleSheet(getPanelStyle());
    leftLayout_ = new QVBoxLayout(leftPanel_);
    leftLayout_->setContentsMargins(8, 8, 8, 8);
    leftLayout_->setSpacing(6);

    QLabel* noteLabel_ = new QLabel("笔记");
    noteLabel_->setStyleSheet(getPanelLabelStyle());
    leftLayout_->addWidget(noteLabel_);

    searchLineEdit_ = new QLineEdit();
    searchLineEdit_->setPlaceholderText("搜索笔记...");
    leftLayout_->addWidget(searchLineEdit_);
    tagMatchModeCombo_ = new QComboBox();
    tagMatchModeCombo_->addItem(QStringLiteral("标签全部匹配 (AND)"), static_cast<int>(TagMatchMode::And));
    tagMatchModeCombo_->addItem(QStringLiteral("标签任一匹配 (OR)"), static_cast<int>(TagMatchMode::Or));
    leftLayout_->addWidget(tagMatchModeCombo_);

    noteListView_ = new QListView();
    noteListView_->setFrameShape(QFrame::NoFrame);
    leftLayout_->addWidget(noteListView_);

    // 中间：标签树面板（宽度200）
    centerPanel_ = new QWidget();
    centerPanel_->setMinimumWidth(150);
    centerPanel_->setStyleSheet(getPanelStyle());
    centerLayout_ = new QVBoxLayout(centerPanel_);
    centerLayout_->setContentsMargins(8, 8, 8, 8);
    centerLayout_->setSpacing(6);

    tagLabel_ = new QLabel("标签");
    tagLabel_->setStyleSheet(getPanelLabelStyle());
    centerLayout_->addWidget(tagLabel_);

    knowledgeNavigationTabs_ = new QTabWidget();
    tagTreeView_ = new TagTreeView();
    tagTreeView_->setFrameShape(QFrame::NoFrame);
    outlineView_ = new QTreeView();
    outlineView_->setFrameShape(QFrame::NoFrame);
    outlineView_->setHeaderHidden(true);
    outlineView_->setExpandsOnDoubleClick(true);
    outlineModel_ = new MarkdownOutlineModel(outlineView_);
    outlineView_->setModel(outlineModel_);
    knowledgeNavigationTabs_->addTab(tagTreeView_, QStringLiteral("标签"));
    knowledgeNavigationTabs_->addTab(outlineView_, QStringLiteral("大纲"));
    centerLayout_->addWidget(knowledgeNavigationTabs_);

    // 右侧：多标签页编辑器面板（占据大部分空间）
    noteTabManager_ = new NoteTabManager();
    noteTabManager_->setMinimumWidth(400);

    // 添加到主分割器
    mainSplitter_->addWidget(leftPanel_);
    mainSplitter_->addWidget(centerPanel_);
    mainSplitter_->addWidget(noteTabManager_);

    // 设置初始宽度
    mainSplitter_->setSizes({250, 200, 750});

    mainLayout->addWidget(mainSplitter_);

    // 设置模型
    searchResultModel_ = new SearchResultModel(this);
    noteListModel_ = new NoteListModel(this);
    noteListModel_->setItems(noteManager_->noteListItems());
    noteListView_->setModel(noteListModel_);

    connect(noteManager_, &NoteManager::noteListChanged, this, [this]()
            { noteListModel_->setItems(noteManager_->noteListItems()); });
    connect(tagManager_, &TagManager::tagDataChanged, this, [this]()
            { noteListModel_->setItems(noteManager_->noteListItems()); });

    if (tagManager_)
    {
        tagTreeView_->setTagManager(tagManager_);
    }
}

void MainWindow::createControllers()
{
    const auto currentEditor = [this]() -> NoteEditor*
    { return noteTabManager_ ? noteTabManager_->currentEditor() : nullptr; };
    const auto isEncryptedOpen = [this](qint64 noteId)
    { return encryptedNotesOpen_.contains(noteId); };
    const auto statusMessage = [this](const QString& message, int timeout)
    { if (statusBar_) statusBar_->showMessage(message, timeout); };

    templateController_ = new TemplateController(context_.templates(), *noteManager_, this,
                                                 currentEditor, isEncryptedOpen,
                                                 [this]() { loadNotes(); },
                                                 [this](qint64 noteId)
                                                 {
                                                     if (!noteTabManager_ || noteId <= 0)
                                                         return;
                                                     const Note note = noteManager_->getNote(noteId);
                                                     if (note.id <= 0)
                                                         return;
                                                     const int tab = noteTabManager_->openNote(note.id, note.title, note.content);
                                                     refreshCompletionWords(noteTabManager_->editorAt(tab));
                                                 }, this);

    bookmarkController_ = new BookmarkController(context_.bookmarks(), *noteManager_, this,
                                                 currentEditor, isEncryptedOpen,
                                                 [this](qint64 noteId) { return openNoteEditor(noteId); },
                                                 statusMessage, this);

    collaborationController_ = new CollaborationController(context_.collaboration(), *noteManager_, this,
                                                           currentEditor,
                                                           [this](qint64 noteId) -> NoteEditor*
                                                           { return (noteTabManager_ && noteId > 0) ? noteTabManager_->editorAt(noteTabManager_->findTabByNoteId(noteId)) : nullptr; },
                                                           isEncryptedOpen, statusMessage, this);

    searchController_ = new SearchController(*searchEngine_, noteListModel_, searchResultModel_, noteListView_, this);
    searchController_->setListRefresh([this]() { noteListModel_->setItems(noteManager_->noteListItems()); });
    searchController_->attachWidgets(searchLineEdit_, tagMatchModeCombo_, statusMessage);
}

void MainWindow::setupMenuBar()
{
    menuBar_ = menuBar();

    QMenu* fileMenu = menuBar_->addMenu("文件(&F)");
    actionNewNote_ = fileMenu->addAction("新建笔记(&N)");
    actionNewNote_->setShortcut(QKeySequence::New);
    actionDeleteNote_ = fileMenu->addAction("删除笔记(&D)");
    actionDeleteNote_->setShortcut(QKeySequence::Delete);
    fileMenu->addSeparator();
    actionEncryptNote_ = fileMenu->addAction("加密笔记(&E)");
    actionEncryptNote_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_E));
    actionOpenEncryptedNotes_ = fileMenu->addAction("加密笔记列表(&U)");
    actionOpenEncryptedNotes_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_U));
    QMenu* exportMenu = fileMenu->addMenu(QStringLiteral("导出"));
    const auto addExportAction = [this, exportMenu](const QString& label, const QString& filter,
                                                    const QString& suffix, int format)
    {
        QAction* action = exportMenu->addAction(label);
        connect(action, &QAction::triggered, this, [this, filter, suffix, format]()
                {
            NoteEditor* editor = noteTabManager_ ? noteTabManager_->currentEditor() : nullptr;
            if (!editor || editor->currentNoteId() <= 0) {
                QMessageBox::information(this, QStringLiteral("导出"), QStringLiteral("请先打开一篇笔记"));
                return;
            }
            const qint64 noteId = editor->currentNoteId();
            const Note note = noteManager_->getNote(noteId);
            if (note.isEncrypted || encryptedNotesOpen_.contains(noteId)) {
                QMessageBox::warning(this, QStringLiteral("导出受限"),
                                     QStringLiteral("加密笔记不会通过普通导出流程写入文件。"));
                return;
            }
            const QString path = QFileDialog::getSaveFileName(this, QStringLiteral("导出笔记"),
                                                               note.title + suffix, filter);
            if (path.isEmpty()) return;
            const bool overwrite = QFileInfo::exists(path);
            if (overwrite && QMessageBox::question(this, QStringLiteral("确认覆盖"),
                    QStringLiteral("目标文件已存在，是否覆盖？\n%1").arg(path),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::No) != QMessageBox::Yes) {
                return;
            }
            const QString markdown = editor->content();
            auto cancelled = QSharedPointer<std::atomic_bool>::create(false);
            auto* progress = new QProgressDialog(QStringLiteral("正在导出…"), QStringLiteral("取消"), 0, 0, this);
            progress->setWindowModality(Qt::WindowModal);
            progress->setMinimumDuration(0);
            progress->setAutoClose(false);
            progress->setAutoReset(false);
            auto* watcher = new QFutureWatcher<QString>(this);
            connect(progress, &QProgressDialog::canceled, this, [cancelled]() { cancelled->store(true); });
            connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, progress, path]() {
                const QString error = watcher->result();
                watcher->deleteLater();
                progress->close();
                progress->deleteLater();
                if (!error.isEmpty() && error != QStringLiteral("导出已取消"))
                    QMessageBox::warning(this, QStringLiteral("导出失败"), error);
                else if (error.isEmpty())
                    statusBar_->showMessage(QStringLiteral("导出完成：%1").arg(path), 5000);
                else
                    statusBar_->showMessage(QStringLiteral("导出已取消"), 3000);
            });
            watcher->setFuture(QtConcurrent::run([markdown, path, format, overwrite, cancelled]() -> QString {
                MarkdownHtmlRenderer renderer;
                DocumentExporter exporter(renderer);
                QString error;
                bool succeeded = false;
                if (format == 0) succeeded = exporter.exportMarkdown(markdown, path, &error, overwrite, cancelled.data());
                else if (format == 1) succeeded = exporter.exportHtml(markdown, path, &error, overwrite, cancelled.data());
                else succeeded = exporter.exportPdf(markdown, path, &error, overwrite, cancelled.data());
                return succeeded ? QString() : (error.isEmpty() ? QStringLiteral("导出失败") : error);
            }));
            progress->show(); });
    };
    addExportAction(QStringLiteral("Markdown…"), QStringLiteral("Markdown (*.md)"), QStringLiteral(".md"), 0);
    addExportAction(QStringLiteral("HTML…"), QStringLiteral("HTML (*.html)"), QStringLiteral(".html"), 1);
    addExportAction(QStringLiteral("PDF…"), QStringLiteral("PDF (*.pdf)"), QStringLiteral(".pdf"), 2);
    fileMenu->addSeparator();
    actionOpenTrash_ = fileMenu->addAction("回收站(&T)");
    fileMenu->addSeparator();
    actionExit_ = fileMenu->addAction("退出(&X)");
    actionExit_->setShortcut(QKeySequence::Quit);

    QMenu* toolsMenu = menuBar_->addMenu(QStringLiteral("工具(&T)"));
    QAction* revisionsAction = toolsMenu->addAction(QStringLiteral("修订历史"));
    bookmarkController_->attachMenu(toolsMenu);
    collaborationController_->attachMenu(toolsMenu);
    templateController_->attachMenu(toolsMenu->addMenu(QStringLiteral("模板")));
    connect(revisionsAction, &QAction::triggered, this, [this]()
            {
        NoteEditor* editor = noteTabManager_ ? noteTabManager_->currentEditor() : nullptr;
        if (!editor || encryptedNotesOpen_.contains(editor->currentNoteId())) return;
        const auto items = context_.revisions().revisions(editor->currentNoteId());
        if (items.isEmpty()) { QMessageBox::information(this, QStringLiteral("修订历史"), QStringLiteral("暂无修订记录")); return; }
        const QPointer<NoteEditor> guardedEditor(editor);

        QDialog historyDialog(this);
        historyDialog.setWindowTitle(QStringLiteral("修订历史"));
        historyDialog.resize(640, 420);
        auto* historyLayout = new QVBoxLayout(&historyDialog);
        auto* revisionList = new QListWidget(&historyDialog);
        revisionList->setSelectionMode(QAbstractItemView::ExtendedSelection);
        for (int index = 0; index < items.size(); ++index) {
            const auto& item = items.at(index);
            auto* row = new QListWidgetItem(QDateTime::fromMSecsSinceEpoch(item.createdTime).toString(Qt::ISODate)
                                            + QStringLiteral(" — ") + item.title, revisionList);
            row->setData(Qt::UserRole, index);
        }
        historyLayout->addWidget(revisionList);
        auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, &historyDialog);
        QPushButton* compare = buttons->addButton(QStringLiteral("比较所选"), QDialogButtonBox::ActionRole);
        QPushButton* restore = buttons->addButton(QStringLiteral("恢复所选"), QDialogButtonBox::ActionRole);
        historyLayout->addWidget(buttons);
        QObject::connect(buttons, &QDialogButtonBox::rejected, &historyDialog, &QDialog::reject);
        QObject::connect(compare, &QPushButton::clicked, &historyDialog, [this, guardedEditor, revisionList, &items]() {
            if (!guardedEditor) return;
            const QList<QListWidgetItem*> selectedRows = revisionList->selectedItems();
            if (selectedRows.isEmpty() || selectedRows.size() > 2) {
                QMessageBox::information(this, QStringLiteral("修订比较"), QStringLiteral("请选择一个版本与当前内容比较，或选择两个历史版本互相比较。"));
                return;
            }
            int leftIndex = selectedRows.first()->data(Qt::UserRole).toInt();
            int rightIndex = -1;
            if (selectedRows.size() == 2) {
                rightIndex = selectedRows.last()->data(Qt::UserRole).toInt();
                if (leftIndex < rightIndex) std::swap(leftIndex, rightIndex);
            }
            const QString leftContent = items.at(leftIndex).content;
            const QString rightContent = rightIndex >= 0 ? items.at(rightIndex).content : guardedEditor->content();
            const QString leftTitle = items.at(leftIndex).title;
            const QString rightTitle = rightIndex >= 0 ? items.at(rightIndex).title : QStringLiteral("当前内容");
            QDialog compareDialog(this);
            compareDialog.setWindowTitle(QStringLiteral("修订比较 — %1 / %2").arg(leftTitle, rightTitle));
            compareDialog.resize(900, 600);
            auto* layout = new QVBoxLayout(&compareDialog);
            auto* columns = new QHBoxLayout();
            auto* leftText = new QTextEdit(&compareDialog);
            auto* rightText = new QTextEdit(&compareDialog);
            leftText->setReadOnly(true);
            rightText->setReadOnly(true);
            leftText->setPlainText(leftContent);
            rightText->setPlainText(rightContent);
            highlightLineDiff(leftText, rightText, leftContent, rightContent);
            columns->addWidget(leftText);
            columns->addWidget(rightText);
            layout->addLayout(columns);
            auto* close = new QDialogButtonBox(QDialogButtonBox::Close, &compareDialog);
            layout->addWidget(close);
            QObject::connect(close, &QDialogButtonBox::rejected, &compareDialog, &QDialog::reject);
            compareDialog.exec();
        });
        QObject::connect(restore, &QPushButton::clicked, &historyDialog, [this, guardedEditor, revisionList, &items, &historyDialog]() {
            if (!guardedEditor) return;
            const QList<QListWidgetItem*> selectedRows = revisionList->selectedItems();
            if (selectedRows.size() != 1) {
                QMessageBox::information(this, QStringLiteral("恢复修订"), QStringLiteral("请选择一个历史版本恢复。"));
                return;
            }
            const auto& revision = items.at(selectedRows.first()->data(Qt::UserRole).toInt());
            if (QMessageBox::question(this, QStringLiteral("恢复修订"), QStringLiteral("以选中版本替换当前内容？")) != QMessageBox::Yes) return;
            if (!noteManager_->updateNote(guardedEditor->currentNoteId(), revision.title, revision.content)) {
                QMessageBox::warning(this, QStringLiteral("恢复失败"), QStringLiteral("无法保存恢复后的笔记。"));
                return;
            }
            guardedEditor->setContent(revision.content);
            historyDialog.accept();
        });
        historyDialog.exec(); });
    QMenu* aiMenu = menuBar_->addMenu(QStringLiteral("AI 写作"));
    aiController_->attachMenu(aiMenu);

    QMenu* helpMenu = menuBar_->addMenu("帮助(&H)");
    actionAbout_ = helpMenu->addAction("关于(&A)");
}

void MainWindow::setupToolBar()
{
    toolBar_ = addToolBar("Main Toolbar");
    toolBar_->setMovable(false);
    toolBar_->addAction(actionNewNote_);
    toolBar_->addAction(actionDeleteNote_);
    toolBar_->addSeparator();
    toolBar_->addAction(actionEncryptNote_);
    toolBar_->addAction(actionOpenEncryptedNotes_);
    toolBar_->addSeparator();
    toolBar_->addAction(actionOpenTrash_);
}

void MainWindow::setupStatusBar()
{
    statusBar_ = statusBar();
    statusBar_->showMessage("就绪");
}

void MainWindow::setupConnections()
{
    connect(actionNewNote_, &QAction::triggered, this, &MainWindow::onNewNote);
    connect(actionDeleteNote_, &QAction::triggered, this, &MainWindow::onDeleteNote);
    connect(actionEncryptNote_, &QAction::triggered, this, &MainWindow::onEncryptNote);
    connect(actionOpenEncryptedNotes_, &QAction::triggered, this, &MainWindow::onOpenEncryptedNotes);
    connect(actionOpenTrash_, &QAction::triggered, this, &MainWindow::onOpenTrash);
    connect(actionExit_, &QAction::triggered, this, &QMainWindow::close);
    connect(actionAbout_, &QAction::triggered, this, [this]()
            { QMessageBox::about(this, QStringLiteral("关于 MyBase"),
                                 QStringLiteral("MyBase - Markdown 笔记\n版本 %1\n\n简约而不简单")
                                     .arg(QCoreApplication::applicationVersion())); });

    connect(noteListView_, &QListView::clicked, this, &MainWindow::onNoteSelected);
    connect(tagTreeView_, &TagTreeView::tagSelectionChanged,
            this, &MainWindow::onTagSelectionChanged);
    connect(outlineView_, &QTreeView::clicked, this, [this](const QModelIndex& index)
            {
        if (!noteTabManager_ || !index.isValid()) {
            return;
        }
        NoteEditor* editor = noteTabManager_->currentEditor();
        if (editor) {
            editor->scrollToPosition(index.data(MarkdownOutlineModel::PositionRole).toInt());
        } });

    if (noteTabManager_)
    {
        connect(noteTabManager_, &NoteTabManager::currentTabChanged, this, &MainWindow::onCurrentTabChanged);
        connect(noteTabManager_, &NoteTabManager::tabContentChanged, this, &MainWindow::onTabContentChanged);
        connect(noteTabManager_, &NoteTabManager::previewLinkActivated, this,
                [this](qint64 sourceNoteId, const QUrl& url, int sourceMode)
                {
                    if (!noteManager_ || !noteTabManager_)
                        return;

                    qint64 targetNoteId = sourceNoteId;
                    const QString targetPath = url.path(QUrl::FullyDecoded);
                    if (!targetPath.isEmpty() && targetPath != QStringLiteral("/"))
                    {
                        QString targetTitle = QFileInfo(targetPath).fileName();
                        if (!targetTitle.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive))
                            return;
                        targetTitle.chop(3);

                        QVector<Note> exactMatches;
                        QVector<Note> caseInsensitiveMatches;
                        const QVector<Note> notes = noteManager_->getAllNotes();
                        for (const Note& note : notes)
                        {
                            if (note.isDeleted || note.isEncrypted)
                                continue;
                            QString noteTitle = note.title.trimmed();
                            if (noteTitle.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive))
                                noteTitle.chop(3);
                            if (noteTitle == targetTitle)
                                exactMatches.append(note);
                            else if (noteTitle.compare(targetTitle, Qt::CaseInsensitive) == 0)
                                caseInsensitiveMatches.append(note);
                        }

                        const QVector<Note>& matches = exactMatches.isEmpty() ? caseInsensitiveMatches : exactMatches;
                        if (matches.size() != 1)
                        {
                            if (statusBar_)
                            {
                                const QString message = matches.isEmpty()
                                                            ? QStringLiteral("未找到笔记：%1").arg(targetTitle)
                                                            : QStringLiteral("笔记标题不唯一：%1").arg(targetTitle);
                                statusBar_->showMessage(message, 5000);
                            }
                            return;
                        }
                        targetNoteId = matches.first().id;
                    }

                    const Note targetNote = noteManager_->getNote(targetNoteId);
                    if (targetNote.id <= 0 || targetNote.isDeleted || targetNote.isEncrypted)
                        return;

                    int tabIndex = noteTabManager_->findTabByNoteId(targetNoteId);
                    if (tabIndex < 0)
                        tabIndex = noteTabManager_->openNote(targetNote.id, targetNote.title, targetNote.content);
                    NoteEditor* targetEditor = noteTabManager_->editorAt(tabIndex);
                    if (!targetEditor)
                        return;

                    noteTabManager_->setCurrentIndex(tabIndex);
                    const auto mode = sourceMode == static_cast<int>(NoteEditor::EditorMode::Split)
                                          ? NoteEditor::EditorMode::Split
                                          : NoteEditor::EditorMode::WebPreview;
                    targetEditor->setMode(mode);
                    refreshCompletionWords(targetEditor);
                    targetEditor->navigateWebPreviewToAnchor(url.fragment(QUrl::FullyDecoded));
                });
        connect(noteTabManager_, &NoteTabManager::tabClosed, this, [this](qint64 noteId)
                {
            collaborationController_->handleTabClosed(noteId); });
    }
}

void MainWindow::loadNotes()
{
    if (noteListModel_)
    {
        noteListModel_->setItems(noteManager_->noteListItems());
        statusBar_->showMessage(QString("Loaded %1 notes").arg(noteListModel_->rowCount()));
    }
}

void MainWindow::onNewNote()
{
    if (!noteManager_)
    {
        return;
    }

    bool ok;
    QString title = QInputDialog::getText(this, "New Note", "Note title:", QLineEdit::Normal, "Untitled", &ok);
    if (ok && !title.isEmpty())
    {
        qint64 noteId = noteManager_->createNote(title, "");
        if (noteId > 0)
        {
            statusBar_->showMessage("Note created");
        }
        else
        {
            QMessageBox::warning(this, "Error", "Failed to create note");
        }
    }
}

void MainWindow::onDeleteNote()
{
    if (!noteManager_)
    {
        return;
    }

    QModelIndex index = noteListView_->currentIndex();
    if (!index.isValid())
    {
        QMessageBox::information(this, "提示", "请先选择一篇要删除的笔记");
        return;
    }

    qint64 noteId = index.data(Qt::UserRole).toLongLong();
    if (noteId <= 0)
    {
        QMessageBox::information(this, "提示", "无法获取笔记 ID");
        return;
    }

    Note note = noteManager_->getNote(noteId);
    QString confirmTitle = note.id != -1 ? note.title : "此笔记";

    QMessageBox::StandardButton reply = QMessageBox::question(this, "删除笔记",
                                                              QString("确定要将 \"%1\" 移到回收站吗？").arg(confirmTitle),
                                                              QMessageBox::Yes | QMessageBox::No);

    if (reply == QMessageBox::Yes)
    {
        if (noteManager_->moveToTrash(noteId))
        {
            statusBar_->showMessage("笔记已移到回收站");
        }
        else
        {
            QMessageBox::warning(this, "错误", "删除笔记失败");
        }
    }
}

void MainWindow::onOpenTrash()
{
    if (!noteManager_)
    {
        return;
    }

    TrashDialog* trashDialog = new TrashDialog(noteManager_, this);
    trashDialog->exec();
}

void MainWindow::onEncryptNote()
{
    if (!noteManager_)
    {
        return;
    }

    QModelIndex index = noteListView_->currentIndex();
    if (!index.isValid())
    {
        QMessageBox::information(this, "提示", "请先选择一篇要加密的笔记");
        return;
    }

    qint64 noteId = index.data(Qt::UserRole).toLongLong();
    if (noteId <= 0)
    {
        QMessageBox::information(this, "提示", "无法获取笔记 ID");
        return;
    }

    Note note = noteManager_->getNote(noteId);
    if (note.id == -1)
    {
        QMessageBox::warning(this, "错误", "无法获取笔记信息");
        return;
    }

    if (note.isEncrypted)
    {
        QMessageBox::information(this, "提示", "此笔记已经加密");
        return;
    }

    PasswordDialog dialog(PasswordDialog::Encrypt, this);
    if (dialog.exec() == QDialog::Accepted)
    {
        QString password = dialog.getPassword();
        if (password.isEmpty())
        {
            QMessageBox::warning(this, "错误", "密码不能为空");
            return;
        }

        if (noteManager_->encryptNote(noteId, password))
        {
            if (noteTabManager_)
            {
                noteTabManager_->closeNote(noteId);
            }
            statusBar_->showMessage("笔记已加密，已移至加密笔记列表");
        }
        else
        {
            QMessageBox::warning(this, "错误", "加密笔记失败");
        }
    }
}

void MainWindow::onOpenEncryptedNotes()
{
    if (!noteManager_)
    {
        return;
    }

    EncryptedNotesDialog* dialog = new EncryptedNotesDialog(noteManager_, this);
    dialog->exec();
}

void MainWindow::onTagSelectionChanged(const QVector<qint64>& tagIds)
{
    if (searchController_)
    {
        searchController_->setTagSelection(tagIds);
    }
}

void MainWindow::onNoteSelected(const QModelIndex& index)
{
    if (!noteManager_ || !noteTabManager_)
    {
        return;
    }

    qint64 noteId = 0;
    if (noteListView_->model() == searchResultModel_)
    {
        noteId = index.data(SearchResultModel::NoteIdRole).toLongLong();
    }
    else
    {
        noteId = index.data(Qt::UserRole).toLongLong();
    }

    Note note = noteManager_->getNote(noteId);

    if (note.id != -1)
    {
        QString displayContent = note.content;

        if (note.isEncrypted)
        {
            PasswordDialog dialog(PasswordDialog::Decrypt, this);
            dialog.setConfirmMode(false);
            if (dialog.exec() == QDialog::Accepted)
            {
                QString password = dialog.getPassword();
                QByteArray decryptedContent = noteManager_->decryptNoteContent(noteId, password);
                if (decryptedContent.isEmpty())
                {
                    QMessageBox::warning(this, "错误", "解密失败，请检查密码是否正确");
                    return;
                }
                displayContent = QString::fromUtf8(decryptedContent);
            }
            else
            {
                return;
            }
        }

        const int tabIndex = noteTabManager_->openNote(note.id, note.title, displayContent);
        refreshCompletionWords(noteTabManager_->editorAt(tabIndex));
        if (note.isEncrypted)
        {
            encryptedNotesOpen_.insert(note.id);
        }
        else
        {
            encryptedNotesOpen_.remove(note.id);
        }
        setWindowTitle(QString("MyBase - %1").arg(note.title));

        refreshOutline(displayContent);
    }
}

void MainWindow::refreshCompletionWords(NoteEditor* editor)
{
    if (!editor || !noteManager_ || !tagManager_)
        return;

    QStringList tagNames;
    for (const Tag& tag : tagManager_->allTags())
        tagNames.append(tag.name);
    editor->setCompletionWords(tagNames);

    QStringList noteTitles;
    for (const Note& note : noteManager_->getAllNotes())
    {
        if (!note.isEncrypted && !note.isDeleted && !note.title.trimmed().isEmpty())
        {
            noteTitles.append(note.title);
        }
    }
    editor->setNoteTitleCompletionWords(noteTitles);
}

NoteEditor* MainWindow::openNoteEditor(qint64 noteId)
{
    if (!noteTabManager_ || noteId <= 0)
        return nullptr;
    int tab = noteTabManager_->findTabByNoteId(noteId);
    if (tab < 0)
    {
        const Note note = noteManager_->getNote(noteId);
        if (note.id <= 0)
            return nullptr;
        tab = noteTabManager_->openNote(note.id, note.title, note.content);
        refreshCompletionWords(noteTabManager_->editorAt(tab));
    }
    noteTabManager_->setCurrentIndex(tab);
    return noteTabManager_->editorAt(tab);
}

void MainWindow::onCurrentTabChanged(int index)
{
    if (autoSaveService_ && autoSaveService_->hasPendingSaves())
        flushPendingSaves();
    if (!noteTabManager_ || !tagManager_)
    {
        return;
    }

    NoteEditor* editor = noteTabManager_->editorAt(index);
    if (collaborationController_)
    {
        collaborationController_->handleTabSwitched(editor ? editor->currentNoteId() : -1);
    }
    refreshCompletionWords(editor);
    if (editor && editor->currentNoteId() > 0)
    {
        qint64 noteId = editor->currentNoteId();
        Note note = noteManager_->getNote(noteId);
        if (note.id != -1)
        {
            setWindowTitle(QString("MyBase - %1").arg(note.title));
            refreshOutline(editor->content());
        }
    }
}

void MainWindow::onTabContentChanged(qint64 noteId, const QString& content)
{
    if (collaborationController_)
    {
        collaborationController_->forwardLocalEdit(noteId, content);
    }
    if (!noteManager_ || noteId <= 0)
    {
        return;
    }
    if (encryptedNotesOpen_.contains(noteId))
    {
        statusBar_->showMessage(QStringLiteral("加密笔记仅在内存中编辑；请在加密笔记管理中显式保存"));
        return;
    }
    if (autoSaveService_)
    {
        autoSaveService_->scheduleSave(noteId, content);
    }
    statusBar_->showMessage(QStringLiteral("有未保存的更改…"));
    if (tagManager_ && noteTabManager_)
    {
        NoteEditor* editor = noteTabManager_->currentEditor();
        if (editor && editor->currentNoteId() == noteId)
        {
            refreshOutline(content);
        }
    }
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    if (searchController_)
    {
        searchController_->shutdown();
    }
    const bool saved = flushPendingSaves();
    if (!saved)
    {
        const auto choice = QMessageBox::warning(
            this, QStringLiteral("保存失败"),
            QStringLiteral("部分更改未能保存。取消关闭以保留当前会话，或选择“放弃更改”继续退出。"),
            QMessageBox::Cancel | QMessageBox::Discard, QMessageBox::Cancel);
        if (choice != QMessageBox::Discard)
        {
            event->ignore();
            return;
        }
        autoSaveService_->discardPendingSaves();
    }
    saveSessionState();
    saveWindowState();
    sessionService_->markSessionClean();
    event->accept();
}

void MainWindow::saveWindowState()
{
    AppSettings& settings = context_.settings();
    settings.setWindowGeometry(saveGeometry());
    settings.setWindowLayoutState(saveState());
    settings.setSplitterState(mainSplitter_->saveState());
}

void MainWindow::restoreWindowState()
{
    AppSettings& settings = context_.settings();
    const QByteArray geometry = settings.windowGeometry();
    if (!geometry.isEmpty())
    {
        restoreGeometry(geometry);
    }

    const QByteArray windowState = settings.windowLayoutState();
    if (!windowState.isEmpty())
    {
        restoreState(windowState);
    }

    const QByteArray splitterState = settings.splitterState();
    if (!splitterState.isEmpty() && mainSplitter_)
    {
        mainSplitter_->restoreState(splitterState);
    }
}

void MainWindow::refreshOutline(const QString& markdown)
{
    if (!outlineModel_)
    {
        return;
    }
    outlineModel_->setMarkdown(markdown);
    if (outlineView_)
    {
        outlineView_->expandAll();
    }
}

bool MainWindow::flushPendingSaves()
{
    const bool success = autoSaveService_ ? autoSaveService_->flushPendingSaves() : true;
    if (success && autoSaveService_ && !autoSaveService_->hasPendingSaves() && statusBar_)
    {
        statusBar_->showMessage(QStringLiteral("已保存"));
    }
    else if (!success && statusBar_)
    {
        statusBar_->showMessage(QStringLiteral("保存失败：更改仍保留在当前会话中"));
    }
    return success;
}

SessionSnapshot MainWindow::collectSessionSnapshot()
{
    SessionSnapshot snapshot;
    if (searchController_)
    {
        snapshot.query = searchController_->searchText();
        snapshot.tagMatchModeIndex = searchController_->tagMatchModeIndex();
        snapshot.selectedTags = searchController_->selectedTagIds();
    }
    if (noteTabManager_)
    {
        for (int i = 0; i < noteTabManager_->tabCount(); ++i)
        {
            const qint64 noteId = noteTabManager_->noteIdAt(i);
            if (noteId <= 0 || encryptedNotesOpen_.contains(noteId))
                continue;
            NoteEditor* editor = noteTabManager_->editorAt(i);
            if (!editor)
                continue;
            SessionTabState tab;
            tab.noteId = noteId;
            tab.cursor = editor->cursorPosition();
            tab.scroll = editor->verticalScrollPosition();
            tab.selectionStart = editor->selectionStart();
            tab.selectionEnd = editor->selectionEnd();
            tab.mode = editor->editorModeValue();
            snapshot.openNotes.append(tab);
            if (i == noteTabManager_->currentIndex())
                snapshot.activeNoteId = noteId;
        }
    }
    if (autoSaveService_)
        snapshot.drafts = autoSaveService_->pendingContents();
    return snapshot;
}

void MainWindow::saveSessionState()
{
    if (sessionService_)
        sessionService_->saveSnapshot(collectSessionSnapshot());
}

void MainWindow::applySessionSnapshot(const SessionSnapshot& snapshot)
{
    searchController_->setSearchText(snapshot.query);
    searchController_->setTagMatchModeIndex(snapshot.tagMatchModeIndex);
    searchController_->setSelectedTags(snapshot.selectedTags);
    std::function<void(const QModelIndex&)> restoreTagSelection = [&](const QModelIndex& parent)
    {
        QAbstractItemModel* model = tagTreeView_->model();
        for (int row = 0; model && row < model->rowCount(parent); ++row)
        {
            const QModelIndex index = model->index(row, 0, parent);
            const qint64 tagId = index.data(Qt::UserRole + 1).toLongLong();
            if (snapshot.selectedTags.contains(tagId))
            {
                tagTreeView_->selectionModel()->select(index, QItemSelectionModel::Select | QItemSelectionModel::Rows);
            }
            restoreTagSelection(index);
        }
    };
    restoreTagSelection(QModelIndex());
    for (const SessionTabState& tab : snapshot.openNotes)
    {
        Note note = noteManager_->getNote(tab.noteId);
        if (note.id <= 0 || note.isDeleted || note.isEncrypted)
            continue;
        const int tabIndex = noteTabManager_->openNote(note.id, note.title, note.content);
        if (NoteEditor* editor = noteTabManager_->editorAt(tabIndex))
        {
            if (snapshot.drafts.contains(note.id))
            {
                editor->setContent(snapshot.drafts.value(note.id));
                autoSaveService_->scheduleSave(note.id, snapshot.drafts.value(note.id));
            }
            editor->restoreNavigationState(tab.cursor, tab.scroll, tab.selectionStart, tab.selectionEnd, tab.mode);
        }
        if (note.id == snapshot.activeNoteId)
            noteTabManager_->setCurrentIndex(tabIndex);
    }
    searchController_->runSearch();
}

void MainWindow::restoreSessionState()
{
    if (sessionService_->isUncleanShutdown())
    {
        const auto choice = QMessageBox::question(this, QStringLiteral("恢复上次会话"),
                                                  QStringLiteral("检测到上次 MyBase 未正常退出。是否恢复上次打开的笔记、位置、筛选及未保存草稿？"),
                                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
        if (choice == QMessageBox::No)
            sessionService_->clearSavedSession();
    }
    applySessionSnapshot(sessionService_->loadSnapshot());
}
