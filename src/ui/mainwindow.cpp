#include "mainwindow.h"
#include "navigationpane.h"
#include "notebrowser.h"
#include "workdesk.h"
#include "themestylesheet.h"
#include "applicationcontext.h"
#include "aimenucontroller.h"
#include "controllers/templatecontroller.h"
#include "controllers/bookmarkcontroller.h"
#include "controllers/collaborationcontroller.h"
#include "controllers/searchcontroller.h"
#include "passworddialog.h"
#include "encryptednotesdialog.h"
#include "contentdelivery.h"
#include "core/projectpaths.h"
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
#include <QGuiApplication>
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
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWidget>
#include <QShortcut>
#include <QStackedWidget>
#include <QScopedValueRollback>
#include <QSignalBlocker>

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
      searchResultModel_(nullptr), noteListModel_(nullptr),
      menuBar_(nullptr), statusBar_(nullptr),
      actionNewNote_(nullptr), actionDeleteNote_(nullptr), actionEncryptNote_(nullptr),
      actionOpenEncryptedNotes_(nullptr), actionOpenTrash_(nullptr), actionExit_(nullptr),
      actionAbout_(nullptr)
{
    setWindowTitle(tr("%1 · 设备运维协同客户端").arg(QGuiApplication::applicationDisplayName()));
    setWindowIcon(QIcon(QStringLiteral(":/mybase/art/mark.svg")));
    resize(1200, 800);
    setStyleSheet(getThemeStyleSheet());
}

MainWindow::~MainWindow()
{
    if (searchController_)
    {
        searchController_->shutdown();
    }

    // 先销毁所有嵌入的 Quick 视图，再由窗口释放共享引擎。
    delete takeCentralWidget();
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
    setupStatusBar();
    setupMenuBar();
    connectWorkspaceActions();
    setupConnections();
    autoSaveService_ = new AutoSaveService(*noteManager_, this);
    autoSaveService_->setExclusionFilter([this](qint64 noteId)
                                         { return encryptedNotesOpen_.contains(noteId); });
    connect(autoSaveService_, &AutoSaveService::saveConflict,
            this, &MainWindow::resolvePendingDraft, Qt::QueuedConnection);
    sessionService_ = new SessionService(context_.settings(), *noteManager_, this);
    restoreWindowState();
    restoreSessionState();
    sessionService_->markSessionActive();
    sessionService_->startPeriodicSnapshot([this]() { return collectSessionSnapshot(); });
    if (noteTabManager_->tabCount() == 0 && !autoSaveService_->hasPendingSaves())
        showWorkDesk(WorkPage::Overview);
    else
        updateWorkspaceTitle();
}

void MainWindow::setupUI()
{
    auto* central = new QWidget(this);
    setCentralWidget(central);
    auto* layout = new QVBoxLayout(central);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);

    auto* engine = new QQmlEngine(this);
    workspaceBar_ = new QQuickWidget(engine, central);
    workspaceBar_->setResizeMode(QQuickWidget::SizeRootObjectToView);
    workspaceBar_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    workspaceBar_->setMinimumWidth(580);
    workspaceBar_->setSource(QUrl(QStringLiteral("qrc:/mybase/WorkspaceBar.qml")));
    workspaceBar_->setVisible(workspaceBar_->rootObject() != nullptr);
    layout->addWidget(workspaceBar_);

    // 运维和知识库是两个独立工作区，切换时保留编辑器、筛选条件和分栏布局。
    workspaceStack_ = new QStackedWidget(central);
    layout->addWidget(workspaceStack_, 1);
    mainSplitter_ = new QSplitter(Qt::Horizontal, workspaceStack_);
    workspaceStack_->addWidget(mainSplitter_);
    workDesk_ = new WorkDesk(context_.workOrders(), *noteManager_, context_.workDeskReader(), workspaceStack_);
    workspaceStack_->addWidget(workDesk_);
    noteBrowser_ = new NoteBrowser(engine, central);
    noteBrowser_->setMinimumWidth(216);
    navigation_ = new NavigationPane(tagManager_);

    // 欢迎页不占用笔记标签索引，分割器的三栏顺序与已保存的布局保持一致。
    editorStack_ = new QStackedWidget();
    editorStack_->setMinimumWidth(400);
    welcome_ = new QQuickWidget(engine, editorStack_);
    welcome_->setResizeMode(QQuickWidget::SizeRootObjectToView);
    welcome_->setSource(QUrl(QStringLiteral("qrc:/mybase/Welcome.qml")));
    noteTabManager_ = new NoteTabManager(editorStack_);
    editorStack_->addWidget(welcome_);
    editorStack_->addWidget(noteTabManager_);
    mainSplitter_->addWidget(noteBrowser_);
    mainSplitter_->addWidget(navigation_);
    mainSplitter_->addWidget(editorStack_);
    mainSplitter_->setCollapsible(2, false);
    mainSplitter_->setStretchFactor(2, 1);
    mainSplitter_->setSizes({286, 206, 706});
    setMinimumHeight(420);

    searchResultModel_ = new SearchResultModel(this);
    noteListModel_ = new NoteListModel(this);
    const auto refreshList = [this]()
    {
        if (workspaceStack_->currentWidget() == workDesk_)
        {
            noteListNeedsRefresh_ = true;
            return;
        }
        loadNotes();
        if (searchController_ && (!searchController_->searchText().trimmed().isEmpty()
                                  || !searchController_->selectedTagIds().isEmpty()))
            searchController_->runSearch();
    };
    connect(noteManager_, &NoteManager::noteListChanged, this, refreshList);
    connect(tagManager_, &TagManager::tagDataChanged, this, refreshList);
    // 关闭工单时，案例笔记随工单事务直接写入数据库。
    connect(workDesk_, &WorkDesk::caseCreated, this, refreshList);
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
                                                     if (auto* editor = openNoteEditor(noteId))
                                                         editor->setFocus();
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

    searchController_ = new SearchController(*searchEngine_, noteListModel_, searchResultModel_, noteBrowser_, this);
    searchController_->attachWidgets(navigation_->matchModeCombo(), statusMessage);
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
                                                               ProjectPaths::suggestedExportPath(note.title + suffix), filter);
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

    auto* operationsMenu = menuBar_->addMenu(tr("运维(&O)"));
    auto* overview = operationsMenu->addAction(tr("运维概览"));
    overview->setShortcut(QKeySequence(QStringLiteral("Ctrl+0")));
    actionWorkOrders_ = operationsMenu->addAction(tr("故障工单"));
    actionWorkOrders_->setShortcut(QKeySequence(QStringLiteral("Ctrl+1")));
    auto* notes = operationsMenu->addAction(tr("知识库"));
    notes->setShortcut(QKeySequence(QStringLiteral("Ctrl+2")));
    operationsMenu->addSeparator();
    auto* report = operationsMenu->addAction(tr("登记故障…"));
    report->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+N")));
    connect(overview, &QAction::triggered, this, [this]() { showWorkDesk(WorkPage::Overview); });
    connect(actionWorkOrders_, &QAction::triggered, this, [this]() { showWorkDesk(WorkPage::Orders); });
    connect(report, &QAction::triggered, this, [this]()
            {
                if (showWorkDesk(WorkPage::Orders))
                    workDesk_->reportFault();
            });
    connect(notes, &QAction::triggered, this, &MainWindow::showNotes);
    auto* refresh = operationsMenu->addAction(tr("刷新当前工作区"));
    refresh->setShortcut(QKeySequence(Qt::Key_F5));
    connect(refresh, &QAction::triggered, this, [this]()
            {
                if (workspaceStack_->currentWidget() == workDesk_)
                {
                    workDesk_->refresh();
                    return;
                }
                const auto selected = searchController_->selectedTagIds();
                const QSignalBlocker blocker(navigation_);
                tagManager_->refreshFromRepository();
                loadNotes();
                QSet<qint64> remaining;
                for (const auto& tag : tagManager_->allTags())
                    if (selected.contains(tag.id))
                        remaining.insert(tag.id);
                navigation_->setSelectedTags(remaining);
                searchController_->setSelectedTags(remaining);
                searchController_->runSearch();
            });

    QMenu* toolsMenu = menuBar_->addMenu(QStringLiteral("工具(&T)"));
    auto* drafts = toolsMenu->addAction(tr("处理未保存草稿…"));
    connect(drafts, &QAction::triggered, this, [this]()
            {
                const auto pending = autoSaveService_->pendingContents();
                if (pending.isEmpty())
                    statusBar_->showMessage(tr("没有未保存的草稿"), 3000);
                for (auto it = pending.cbegin(); it != pending.cend(); ++it)
                    resolvePendingDraft(it.key());
            });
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
            if (!guardedEditor || !autoSaveService_->saveRevision(guardedEditor->currentNoteId(), revision.title, revision.content)) {
                QMessageBox::warning(this, tr("恢复失败"), tr("笔记可能已被其他成员修改或连接中断。请核对最新内容后再恢复。"));
                return;
            }
            guardedEditor->setContent(revision.content);
            historyDialog.accept();
        });
        historyDialog.exec(); });
    QMenu* aiMenu = menuBar_->addMenu(QStringLiteral("AI 写作"));
    aiController_->attachMenu(aiMenu);

    // 在台账中按 Delete 等快捷键不能操作后台选中的笔记。
    const QList<QAction*> notesOnly{actionDeleteNote_, actionEncryptNote_, actionOpenEncryptedNotes_,
                                    exportMenu->menuAction(), actionOpenTrash_, toolsMenu->menuAction(),
                                    aiMenu->menuAction()};
    connect(workspaceStack_, &QStackedWidget::currentChanged, this, [this, notesOnly]()
            {
                const bool editing = workspaceStack_->currentWidget() == mainSplitter_;
                for (auto* action : notesOnly)
                    action->setVisible(editing);
                workspaceBar_->setVisible(editing && workspaceBar_->rootObject());
                statusBar_->setVisible(editing);
                updateWorkspaceTitle();
            });

    QMenu* helpMenu = menuBar_->addMenu("帮助(&H)");
    actionAbout_ = helpMenu->addAction("关于(&A)");
}

void MainWindow::connectWorkspaceActions()
{
    connect(workDesk_, &WorkDesk::returnToNotes, this, &MainWindow::showNotes);
    connect(workDesk_, &WorkDesk::openCaseNote, this, [this](qint64 noteId)
            {
                if (auto* editor = openNoteEditor(noteId))
                    editor->setFocus();
                else
                {
                    QMessageBox::information(this, tr("无法打开笔记"),
                                             tr("这篇笔记已删除、已加密或不可用。原工单仍可查阅。"));
                    workDesk_->refresh();
                }
            });

    // QML 只发出操作请求，工具栏、菜单和快捷键共用同一组命令。
    actionDeleteNote_->setEnabled(false);
    actionEncryptNote_->setEnabled(false);
    connect(noteBrowser_, &NoteBrowser::selectionAvailableChanged, actionDeleteNote_, &QAction::setEnabled);
    connect(noteBrowser_, &NoteBrowser::selectionAvailableChanged, actionEncryptNote_, &QAction::setEnabled);
    if (auto* bar = workspaceBar_->rootObject())
    {
        connect(bar, SIGNAL(workOrdersRequested()), actionWorkOrders_, SLOT(trigger()));
        connect(bar, SIGNAL(newRequested()), actionNewNote_, SLOT(trigger()));
        connect(bar, SIGNAL(deleteRequested()), actionDeleteNote_, SLOT(trigger()));
        connect(bar, SIGNAL(encryptRequested()), actionEncryptNote_, SLOT(trigger()));
        connect(bar, SIGNAL(vaultRequested()), actionOpenEncryptedNotes_, SLOT(trigger()));
        connect(bar, SIGNAL(trashRequested()), actionOpenTrash_, SLOT(trigger()));
        connect(bar, SIGNAL(toggleSidebarsRequested()), this, SLOT(toggleSidebars()));
        connect(noteBrowser_, &NoteBrowser::selectionAvailableChanged, bar, [bar](bool available)
                { bar->setProperty("hasSelection", available); });
    }
    if (auto* page = welcome_->rootObject())
    {
        connect(page, SIGNAL(workOrdersRequested()), actionWorkOrders_, SLOT(trigger()));
        connect(page, SIGNAL(newRequested()), actionNewNote_, SLOT(trigger()));
        connect(page, SIGNAL(templateRequested()), templateController_, SLOT(createNoteFromTemplate()));
    }
    connect(noteBrowser_, &NoteBrowser::newRequested, actionNewNote_, &QAction::trigger);
    connect(noteBrowser_, &NoteBrowser::resetRequested, this, [this]()
            {
                navigation_->setSelectedTags({});
                searchController_->setSelectedTags({});
                searchController_->setSearchText({});
                searchController_->runSearch();
            });

    auto* findNote = new QShortcut(QKeySequence(QStringLiteral("Ctrl+K")), this);
    connect(findNote, &QShortcut::activated, this, [this]()
            {
                showNotes();
                if (noteBrowser_->isHidden())
                    toggleSidebars();
                if (mainSplitter_->sizes().first() == 0)
                    mainSplitter_->setSizes({286, navigation_->width(), qMax(400, width() - 492)});
                noteBrowser_->focusSearch();
            });
}

bool MainWindow::showWorkDesk(WorkPage page)
{
    if (autoSaveService_ && autoSaveService_->hasPendingSaves() && !flushPendingSaves())
    {
        QMessageBox::warning(this, tr("笔记未保存"), tr("请先保存当前更改，再进入运维工作区。"));
        return false;
    }
    // 先选中目标页，运维区重新显示时只加载这一页。
    if (page == WorkPage::Overview)
        workDesk_->showOverview();
    else
        workDesk_->showOrders();
    workspaceStack_->setCurrentWidget(workDesk_);
    return true;
}

void MainWindow::showNotes()
{
    workspaceStack_->setCurrentWidget(mainSplitter_);
    if (noteListNeedsRefresh_)
    {
        loadNotes();
        searchController_->runSearch();
        if (auto* editor = noteTabManager_->currentEditor())
            noteBrowser_->selectNote(editor->currentNoteId());
    }
}

void MainWindow::updateWorkspaceTitle()
{
    if (workspaceStack_->currentWidget() == workDesk_)
        setWindowTitle(tr("%1 · 设备运维协同客户端").arg(QGuiApplication::applicationDisplayName()));
    else if (noteTabManager_->currentIndex() >= 0)
        setWindowTitle(tr("%1 · 知识库 · %2").arg(QGuiApplication::applicationDisplayName(),
                                                  noteTabManager_->tabText(noteTabManager_->currentIndex())));
    else
        setWindowTitle(tr("%1 · 知识库").arg(QGuiApplication::applicationDisplayName()));
}

void MainWindow::toggleSidebars()
{
    const bool hide = !noteBrowser_->isHidden();
    noteBrowser_->setVisible(!hide);
    navigation_->setVisible(!hide);
    if (auto* bar = workspaceBar_->rootObject())
        bar->setProperty("sidebarsHidden", hide);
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
            { QMessageBox::about(this, tr("关于 %1").arg(QGuiApplication::applicationDisplayName()),
                                 tr("%1 · 设备运维协同客户端\n版本 %2\n\n查看班组运维概览，跟进故障工单与交接事项，查阅和编写维修案例。")
                                     .arg(QGuiApplication::applicationDisplayName(), QGuiApplication::applicationVersion())); });

    connect(noteBrowser_, &NoteBrowser::clicked, this, &MainWindow::onNoteSelected);
    connect(navigation_, &NavigationPane::tagSelectionChanged, searchController_, &SearchController::setTagSelection);
    connect(navigation_, &NavigationPane::outlineActivated, this, [this](int position)
            {
                if (auto* editor = noteTabManager_->currentEditor())
                    editor->scrollToPosition(position);
            });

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

                        QVector<NoteListItem> exactMatches;
                        QVector<NoteListItem> caseInsensitiveMatches;
                        const auto notes = noteManager_->noteTitles();
                        for (const auto& note : notes)
                        {
                            QString noteTitle = note.title.trimmed();
                            if (noteTitle.endsWith(QStringLiteral(".md"), Qt::CaseInsensitive))
                                noteTitle.chop(3);
                            if (noteTitle == targetTitle)
                                exactMatches.append(note);
                            else if (noteTitle.compare(targetTitle, Qt::CaseInsensitive) == 0)
                                caseInsensitiveMatches.append(note);
                        }

                        const auto& matches = exactMatches.isEmpty() ? caseInsensitiveMatches : exactMatches;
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

                    const int tabIndex = openOrdinaryTab(targetNote);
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
                    encryptedNotesOpen_.remove(noteId);
                    collaborationController_->handleTabClosed(noteId);
                });
    }
}

void MainWindow::loadNotes()
{
    if (noteListModel_)
    {
        noteListModel_->setItems(noteManager_->noteListItems());
        noteListNeedsRefresh_ = false;
        statusBar_->showMessage(tr("共 %1 篇笔记").arg(noteListModel_->rowCount()));
    }
}

void MainWindow::onNewNote()
{
    if (!noteManager_)
    {
        return;
    }

    bool ok;
    const QString title = QInputDialog::getText(this, tr("新建笔记"), tr("笔记标题"),
                                                QLineEdit::Normal, tr("未命名笔记"), &ok).trimmed();
    if (ok && !title.isEmpty())
    {
        qint64 noteId = noteManager_->createNote(title, "");
        if (noteId > 0)
        {
            if (auto* editor = openNoteEditor(noteId))
                editor->setFocus();
            statusBar_->showMessage(tr("已新建笔记"), 3000);
        }
        else
        {
            QMessageBox::warning(this, tr("错误"), tr("新建笔记失败"));
        }
    }
}

void MainWindow::onDeleteNote()
{
    if (!noteManager_)
    {
        return;
    }

    const QModelIndex index = noteBrowser_->currentIndex();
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
        if (autoSaveService_->hasPendingSaves() && !flushPendingSaves())
        {
            QMessageBox::warning(this, tr("暂时无法删除"), tr("更改尚未保存，请保存成功后再删除。"));
            return;
        }
        if (noteManager_->moveToTrash(noteId))
        {
            noteTabManager_->closeNote(noteId);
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

    TrashDialog trashDialog(noteManager_, this);
    trashDialog.exec();
}

void MainWindow::onEncryptNote()
{
    if (!noteManager_)
    {
        return;
    }

    const QModelIndex index = noteBrowser_->currentIndex();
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
    dialog.setWindowTitle(tr("加密笔记 — %1").arg(note.title));
    if (dialog.exec() == QDialog::Accepted)
    {
        QString password = dialog.getPassword();
        if (password.isEmpty())
        {
            QMessageBox::warning(this, "错误", "密码不能为空");
            return;
        }

        // 关闭编辑页会触发待保存内容写入，必须在加密前完成。
        if (autoSaveService_->hasPendingSaves() && !flushPendingSaves())
        {
            QMessageBox::warning(this, tr("暂时无法加密"), tr("更改尚未保存，请保存成功后再加密。"));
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

    EncryptedNotesDialog dialog(noteManager_, this);
    dialog.exec();
}

void MainWindow::onNoteSelected(const QModelIndex& index)
{
    if (!noteManager_ || !noteTabManager_ || !index.isValid())
        return;

    const qint64 noteId = index.data(Qt::UserRole).toLongLong();

    Note note = noteManager_->getNote(noteId);

    if (note.id > 0 && !note.isDeleted)
    {
        if (noteTabManager_->isNoteOpen(note.id))
        {
            showNotes();
            noteTabManager_->setCurrentIndex(noteTabManager_->findTabByNoteId(note.id));
            return;
        }
        if (note.isEncrypted && autoSaveService_->pendingContents().contains(note.id))
        {
            resolvePendingDraft(note.id);
            return;
        }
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

        showNotes();
        if (note.isEncrypted)
        {
            encryptedNotesOpen_.insert(note.id);
            noteTabManager_->openNote(note.id, note.title, displayContent);
        }
        else
        {
            openOrdinaryTab(note);
        }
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
    for (const auto& note : noteManager_->noteTitles())
    {
        if (!note.title.trimmed().isEmpty())
        {
            noteTitles.append(note.title);
        }
    }
    editor->setNoteTitleCompletionWords(noteTitles);
}

int MainWindow::openOrdinaryTab(const Note& note)
{
    const int index = noteTabManager_->findTabByNoteId(note.id);
    if (index >= 0)
        return index;
    autoSaveService_->trackOpenedNote(note);
    const auto drafts = autoSaveService_->pendingContents();
    return noteTabManager_->openNote(note.id, note.title, drafts.value(note.id, note.content));
}

NoteEditor* MainWindow::openNoteEditor(qint64 noteId)
{
    if (!noteTabManager_ || noteId <= 0)
        return nullptr;
    // 即使已有标签页，也要重新核验工单或书签所指向的普通笔记。
    const Note note = noteManager_->getNote(noteId);
    if (note.id != noteId || note.isDeleted || note.isEncrypted || encryptedNotesOpen_.contains(noteId))
        return nullptr;
    showNotes();
    int tab = noteTabManager_->findTabByNoteId(noteId);
    if (tab < 0)
    {
        tab = openOrdinaryTab(note);
    }
    else if (tab == noteTabManager_->currentIndex())
        noteBrowser_->selectNote(note.id); // 返回原标签时不会触发 currentTabChanged。
    else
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
    editorStack_->setCurrentWidget(editor ? static_cast<QWidget*>(noteTabManager_) : welcome_);
    noteBrowser_->selectNote(editor ? editor->currentNoteId() : -1);
    if (collaborationController_)
    {
        collaborationController_->handleTabSwitched(editor ? editor->currentNoteId() : -1);
    }
    updateWorkspaceTitle();
    if (!editor)
    {
        navigation_->setMarkdown({});
        return;
    }
    refreshCompletionWords(editor);
    navigation_->setMarkdown(editor->content());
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
            navigation_->setMarkdown(content);
        }
    }
}

void MainWindow::resolvePendingDraft(qint64 noteId)
{
    if (resolvingDraft_ || !autoSaveService_->pendingContents().contains(noteId))
        return;
    QScopedValueRollback<bool> resolving(resolvingDraft_, true);
    const auto draft = autoSaveService_->pendingContents().value(noteId);
    const int tab = noteTabManager_->findTabByNoteId(noteId);
    const QString name = tab >= 0 ? noteTabManager_->tabText(tab) : tr("笔记 #%1").arg(noteId);
    saveSessionState();

    QMessageBox dialog(QMessageBox::Warning, tr("未保存的笔记"), QString(), QMessageBox::NoButton, this);
    dialog.setTextFormat(Qt::PlainText);
    dialog.setText(tr("“%1”的草稿尚未写入团队知识库。原笔记可能已更新、删除、加密或暂时不可访问。").arg(name));
    dialog.setInformativeText(tr("另存将创建团队成员可读的普通笔记。保留草稿后，可从“工具 → 处理未保存草稿”再次查看。"));
    auto* copy = dialog.addButton(tr("另存为共享笔记"), QMessageBox::AcceptRole);
    auto* discard = dialog.addButton(tr("放弃草稿并重读"), QMessageBox::DestructiveRole);
    auto* keep = dialog.addButton(tr("保留草稿"), QMessageBox::RejectRole);
    dialog.setDefaultButton(keep);
    dialog.setEscapeButton(keep);
    dialog.exec();
    // A nested event loop can receive another collaboration update while the dialog is open.
    const auto pending = autoSaveService_->pendingContents();
    if (!pending.contains(noteId) || pending.value(noteId) != draft)
        return;
    qint64 target = noteId;
    if (dialog.clickedButton() == copy)
    {
        target = noteManager_->createNote(tr("%1 · 草稿副本").arg(name), draft);
        if (target <= 0)
        {
            QMessageBox::warning(this, tr("另存失败"), tr("草稿仍保留，请检查数据库连接。"));
            return;
        }
    }
    else if (dialog.clickedButton() != discard)
        return;

    autoSaveService_->discardPendingSave(noteId);
    noteTabManager_->closeNote(noteId);
    if (!openNoteEditor(target))
        statusBar_->showMessage(tr("暂时无法打开笔记，请按 F5 刷新知识库后重试。"), 6000);
    saveSessionState();
}

void MainWindow::closeEvent(QCloseEvent* event)
{
    QScopedValueRollback<bool> resolving(resolvingDraft_, true);
    const bool saved = flushPendingSaves();
    if (!saved)
    {
        const auto choice = QMessageBox::question(this, tr("团队知识库尚未保存"),
            tr("是否将未提交的更改加密保存在此设备后退出？下次登录同一工作区和账号时将恢复草稿。"),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel);
        if (choice != QMessageBox::Yes)
        {
            event->ignore();
            return;
        }
    }
    if (!sessionService_->saveSnapshot(collectSessionSnapshot()) && autoSaveService_->hasPendingSaves())
    {
        QMessageBox::warning(this, tr("无法安全保存草稿"), tr("请先处理未保存的草稿，再退出程序。"));
        event->ignore();
        return;
    }
    if (searchController_)
        searchController_->shutdown();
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
    {
        snapshot.drafts = autoSaveService_->pendingContents();
        snapshot.draftRevisions = autoSaveService_->pendingRevisions();
    }
    return snapshot;
}

void MainWindow::saveSessionState()
{
    if (sessionService_)
        sessionService_->saveSnapshot(collectSessionSnapshot());
}

void MainWindow::applySessionSnapshot(const SessionSnapshot& snapshot)
{
    // A duty-only session can open the overview without fetching the full knowledge base.
    const bool restoreNotes = !snapshot.openNotes.isEmpty() || !snapshot.drafts.isEmpty();
    if (restoreNotes)
        loadNotes();
    searchController_->setSearchText(snapshot.query);
    searchController_->setTagMatchModeIndex(snapshot.tagMatchModeIndex);
    searchController_->setSelectedTags(snapshot.selectedTags);
    navigation_->setSelectedTags(snapshot.selectedTags);
    for (auto it = snapshot.drafts.cbegin(); it != snapshot.drafts.cend(); ++it)
        autoSaveService_->restoreDraft(it.key(), it.value(), snapshot.draftRevisions.value(it.key()));
    for (const SessionTabState& tab : snapshot.openNotes)
    {
        Note note = noteManager_->getNote(tab.noteId);
        if (note.id <= 0 || note.isDeleted || note.isEncrypted)
            continue;
        const int tabIndex = openOrdinaryTab(note);
        if (NoteEditor* editor = noteTabManager_->editorAt(tabIndex))
        {
            editor->restoreNavigationState(tab.cursor, tab.scroll, tab.selectionStart, tab.selectionEnd, tab.mode);
        }
    }
    const int activeTab = noteTabManager_->findTabByNoteId(snapshot.activeNoteId);
    if (activeTab >= 0)
        noteTabManager_->setCurrentIndex(activeTab);
    if (restoreNotes)
        searchController_->runSearch();
}

void MainWindow::restoreSessionState()
{
    if (sessionService_->isUncleanShutdown())
    {
        const auto choice = QMessageBox::question(this, QStringLiteral("恢复上次会话"),
                                                  QStringLiteral("上次未正常退出。是否恢复上次打开的笔记、位置、筛选及未保存草稿？"),
                                                  QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
        if (choice == QMessageBox::No)
            sessionService_->clearSavedSession();
    }
    applySessionSnapshot(sessionService_->loadSnapshot());
}
