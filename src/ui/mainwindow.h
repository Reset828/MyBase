#ifndef MAINWINDOW_H
#define MAINWINDOW_H

#include <QMainWindow>
#include <QSplitter>
#include <QListView>
#include <QLineEdit>
#include <QComboBox>
#include <QSet>
#include <QPointer>
#include <QMenuBar>
#include <QToolBar>
#include <QStatusBar>
#include <QAction>
#include <QLabel>
#include <QCloseEvent>
#include <QSettings>
#include <QVector>
#include <memory>
#include "sessionservice.h"
#include "notemanager.h"
#include "tagmanager.h"
#include "searchengine.h"
#include "noteeditor.h"
#include "tagtreeview.h"
#include "markdownoutlinemodel.h"
#include "searchresultmodel.h"
#include "notelistmodel.h"
#include "notetabmanager.h"
#include "trashdialog.h"
#include "themestylesheet.h"

class AiMenuController;
class TemplateController;
class BookmarkController;
class CollaborationController;
class SearchController;
class AutoSaveService;
class ApplicationContext;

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
    void onTagSelectionChanged(const QVector<qint64>& tagIds);
    void onCurrentTabChanged(int index);
    void onTabContentChanged(qint64 noteId, const QString& content);

private:
    void setupUI();
    void setupMenuBar();
    void setupToolBar();
    void setupStatusBar();
    void setupConnections();
    void createControllers();
    void refreshCompletionWords(NoteEditor* editor);
    NoteEditor* openNoteEditor(qint64 noteId);
    void loadNotes();
    void saveWindowState();
    void restoreWindowState();
    SessionSnapshot collectSessionSnapshot();
    void applySessionSnapshot(const SessionSnapshot& snapshot);
    void saveSessionState();
    void restoreSessionState();
    void refreshOutline(const QString& markdown);

    ApplicationContext& context_;
    NoteManager* noteManager_;
    TagManager* tagManager_;
    SearchEngine* searchEngine_;
    NoteTabManager* noteTabManager_;

    QSplitter* mainSplitter_;
    QSplitter* leftSplitter_;

    QWidget* leftPanel_;
    QVBoxLayout* leftLayout_;
    QLabel* tagLabel_;
    TagTreeView* tagTreeView_;
    QTabWidget* knowledgeNavigationTabs_;
    QTreeView* outlineView_;
    MarkdownOutlineModel* outlineModel_;

    QWidget* centerPanel_;
    QVBoxLayout* centerLayout_;
    QLineEdit* searchLineEdit_;
    QComboBox* tagMatchModeCombo_;
    QListView* noteListView_;
    SearchResultModel* searchResultModel_;
    NoteListModel* noteListModel_;

    QMenuBar* menuBar_;
    QToolBar* toolBar_;
    QStatusBar* statusBar_;

    QAction* actionNewNote_;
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
};

#endif // MAINWINDOW_H
