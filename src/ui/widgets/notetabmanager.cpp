#include "notetabmanager.h"

NoteTabManager::NoteTabManager(QWidget* parent)
    : QTabWidget(parent)
{
    setTabsClosable(true);
    setMovable(true);
    setDocumentMode(true);
    setupConnections();
}

int NoteTabManager::openNote(qint64 noteId, const QString& title, const QString& content)
{
    int existingIndex = findTabByNoteId(noteId);
    if (existingIndex >= 0)
    {
        setCurrentIndex(existingIndex);
        return existingIndex;
    }

    NoteEditor* editor = new NoteEditor(this);
    editor->setNoteId(noteId);
    editor->setContent(content);

    int index = addTab(editor, title);
    setCurrentIndex(index);

    connect(editor, &NoteEditor::contentChanged, this, [this, noteId](qint64 id, const QString& content)
            { emit tabContentChanged(noteId, content); });

    connect(editor, &NoteEditor::headingCreated, this, &NoteTabManager::headingCreated);
    connect(editor, &NoteEditor::previewLinkActivated, this, [this, editor](const QUrl& url)
            { emit previewLinkActivated(editor->currentNoteId(), url, static_cast<int>(editor->mode())); });

    emit tabOpened(noteId);
    return index;
}

void NoteTabManager::closeTab(int index)
{
    if (index < 0 || index >= count())
    {
        return;
    }

    const qint64 noteId = noteIdAt(index);
    if (noteId != -1)
        emit tabClosed(noteId);

    QWidget* widget = this->widget(index);
    removeTab(index);
    delete widget;
}

void NoteTabManager::closeAllTabs()
{
    while (count() > 0)
    {
        closeTab(0);
    }
}

void NoteTabManager::closeNote(qint64 noteId)
{
    int index = findTabByNoteId(noteId);
    if (index >= 0)
    {
        closeTab(index);
    }
}

qint64 NoteTabManager::noteIdAt(int index) const
{
    const auto* editor = editorAt(index);
    return editor ? editor->currentNoteId() : -1;
}

int NoteTabManager::findTabByNoteId(qint64 noteId) const
{
    // 标签页可拖动，直接按当前控件顺序定位，避免维护两份会过期的索引。
    for (int index = 0; index < count(); ++index)
    {
        if (noteIdAt(index) == noteId)
            return index;
    }
    return -1;
}

NoteEditor* NoteTabManager::editorAt(int index) const
{
    return qobject_cast<NoteEditor*>(widget(index));
}

NoteEditor* NoteTabManager::currentEditor() const
{
    return editorAt(currentIndex());
}

int NoteTabManager::tabCount() const
{
    return count();
}

bool NoteTabManager::isNoteOpen(qint64 noteId) const
{
    return findTabByNoteId(noteId) >= 0;
}

void NoteTabManager::onTabChanged(int index)
{
    emit currentTabChanged(index);
}

void NoteTabManager::onCurrentEditorContentChanged(qint64 noteId, const QString& content)
{
    emit tabContentChanged(noteId, content);
}

void NoteTabManager::onTabCloseRequested(int index)
{
    closeTab(index);
}

void NoteTabManager::setupConnections()
{
    connect(this, &QTabWidget::currentChanged, this, &NoteTabManager::onTabChanged);
    connect(this, &QTabWidget::tabCloseRequested, this, &NoteTabManager::onTabCloseRequested);
}
