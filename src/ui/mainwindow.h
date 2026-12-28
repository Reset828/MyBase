#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QSplitter>
#include <QSet>
#include <QPointer>
#include <QMenuBar>
#include <QStatusBar>
#include <QAction>
#include <QCloseEvent>
#include <QVector>
#include "sessionservice.h"
#include "notemanager.h"
#include "tagmanager.h"
#include "searchengine.h"
#include "noteeditor.h"
#include "searchresultmodel.h"
#include "notelistmodel.h"
#include "notetabmanager.h"
#include "trashdialog.h"

class AiMenuController;
class TemplateController;
class BookmarkController;
class CollaborationController;
class SearchController;
class AutoSaveService;
class ApplicationContext;
class NavigationPane;
class NoteBrowser;
class QQuickWidget;
class QStackedWidget;
class WorkDesk;

class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(ApplicationContext& context, QWidget* parent = nullptr);
    ~MainWindow();

    void initialize();

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void onNewNote();
    void onDeleteNote();
    void onEncryptNote();
    void onOpenEncryptedNotes();
    void onOpenTrash();
    void onNoteSelected(const QModelIndex& index);
    void toggleSidebars();
    void onCurrentTabChanged(int index);
    void onTabContentChanged(qint64 noteId, const QString& content);

private:
    enum class WorkPage { Overview, Orders };

    void setupUI();
    void setupMenuBar();
    void connectWorkspaceActions();
    bool showWorkDesk(WorkPage page);
    void showNotes();
    void updateWorkspaceTitle();
    void setupStatusBar();
    void setupConnections();
    void createControllers();
    void refreshCompletionWords(NoteEditor* editor);
    int openOrdinaryTab(const Note& note);
    void resolvePendingDraft(qint64 noteId);
    NoteEditor* openNoteEditor(qint64 noteId);
    void loadNotes();
    void saveWindowState();
    void restoreWindowState();
    SessionSnapshot collectSessionSnapshot();
    void applySessionSnapshot(const SessionSnapshot& snapshot);
    void saveSessionState();
    void restoreSessionState();

    ApplicationContext& context_;
    NoteManager* noteManager_;
    TagManager* tagManager_;
    SearchEngine* searchEngine_;
    NoteTabManager* noteTabManager_;

    QSplitter* mainSplitter_;
    QStackedWidget* workspaceStack_ = nullptr;
    WorkDesk* workDesk_ = nullptr;
    QQuickWidget* workspaceBar_ = nullptr;
    QQuickWidget* welcome_ = nullptr;
    QStackedWidget* editorStack_ = nullptr;
    NavigationPane* navigation_ = nullptr;
    NoteBrowser* noteBrowser_ = nullptr;
    SearchResultModel* searchResultModel_;
    NoteListModel* noteListModel_;
    bool noteListNeedsRefresh_ = true;

    QMenuBar* menuBar_;
    QStatusBar* statusBar_;

    QAction* actionNewNote_;
    QAction* actionWorkOrders_ = nullptr;
    QAction* actionDeleteNote_;
    QAction* actionEncryptNote_;
    QAction* actionOpenEncryptedNotes_;
    QAction* actionOpenTrash_;
    QAction* actionExit_;
    QAction* actionAbout_;

    QSet<qint64> encryptedNotesOpen_;
    AiMenuController* aiController_ = nullptr;
    TemplateController* templateController_ = nullptr;
    BookmarkController* bookmarkController_ = nullptr;
    CollaborationController* collaborationController_ = nullptr;
    SearchController* searchController_ = nullptr;
    AutoSaveService* autoSaveService_ = nullptr;
    SessionService* sessionService_ = nullptr;
    bool flushPendingSaves();
    bool resolvingDraft_ = false;
};

#endif // MAINWINDOW_H
