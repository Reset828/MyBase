#include "notebrowser.h"

#include <QLabel>
#include <QQuickItem>
#include <QVBoxLayout>

NoteBrowser::NoteBrowser(QQmlEngine* engine, QWidget* parent)
    : QQuickWidget(engine, parent)
{
    setResizeMode(QQuickWidget::SizeRootObjectToView);
    setFocusPolicy(Qt::StrongFocus);
    selectionTimer_.setSingleShot(true);
    connect(&selectionTimer_, &QTimer::timeout, this, &NoteBrowser::updateSelection);

    setSource(QUrl(QStringLiteral("qrc:/mybase/NoteBrowser.qml")));
    auto* root = rootObject();
    if (!root)
    {
        auto* layout = new QVBoxLayout(this);
        auto* label = new QLabel(tr("无法加载笔记列表，请检查 Qt Quick 组件是否完整。"), this);
        label->setWordWrap(true);
        label->setAlignment(Qt::AlignCenter);
        layout->addWidget(label);
        return;
    }
    connect(root, SIGNAL(searchTextChanged()), this, SIGNAL(searchTextChanged()));
    connect(root, SIGNAL(selectionRequested(int)), this, SLOT(selectRow(int)));
    connect(root, SIGNAL(noteRequested(int)), this, SLOT(openRow(int)));
    connect(root, SIGNAL(resetRequested()), this, SIGNAL(resetRequested()));
    connect(root, SIGNAL(retryRequested()), this, SIGNAL(retryRequested()));
    connect(root, SIGNAL(newRequested()), this, SIGNAL(newRequested()));
}

void NoteBrowser::setModel(QAbstractItemModel* model, bool filtered, const QString& error)
{
    if (model_ != model)
    {
        if (model_)
            disconnect(model_, nullptr, this, nullptr);
        model_ = model;
        if (model)
        {
            connect(model, &QAbstractItemModel::rowsInserted, this, &NoteBrowser::scheduleSelectionUpdate);
            connect(model, &QAbstractItemModel::rowsRemoved, this, &NoteBrowser::scheduleSelectionUpdate);
            connect(model, &QAbstractItemModel::modelReset, this, &NoteBrowser::scheduleSelectionUpdate);
        }
        if (auto* root = rootObject())
            root->setProperty("notesModel", QVariant::fromValue(model));
    }
    busy_ = false;
    if (auto* root = rootObject())
    {
        root->setProperty("filtered", filtered);
        root->setProperty("searchError", error);
        root->setProperty("busy", false);
    }
    updateSelection();
}

void NoteBrowser::beginSearch()
{
    busy_ = true;
    if (auto* root = rootObject())
    {
        root->setProperty("busy", true);
        root->setProperty("filtered", true);
    }
    updateSelection();
}

void NoteBrowser::selectNote(qint64 noteId)
{
    selectedNoteId_ = noteId;
    updateSelection();
}

QModelIndex NoteBrowser::currentIndex() const
{
    if (busy_ || !rootObject() || !model_ || selectedNoteId_ <= 0 || model_->rowCount() == 0)
        return {};

    // 搜索切换、刷新列表后行号会变，按选中的 ID 重新定位。
    return model_->match(model_->index(0, 0), Qt::UserRole, selectedNoteId_, 1, Qt::MatchExactly).value(0);
}

void NoteBrowser::scheduleSelectionUpdate()
{
    // 普通列表逐行填充，待本轮批量变更完成后只查找一次。
    if (!selectionTimer_.isActive())
        selectionTimer_.start(0);
}

void NoteBrowser::updateSelection()
{
    selectionTimer_.stop();
    const QModelIndex index = currentIndex();
    if (auto* root = rootObject())
        root->setProperty("selectedRow", index.row());
    if (selectionAvailable_ != index.isValid())
    {
        selectionAvailable_ = index.isValid();
        emit selectionAvailableChanged(selectionAvailable_);
    }
}

void NoteBrowser::selectRow(int row)
{
    if (!busy_ && model_ && row >= 0 && row < model_->rowCount())
        selectNote(model_->index(row, 0).data(Qt::UserRole).toLongLong());
}

void NoteBrowser::openRow(int row)
{
    if (!busy_ && model_ && row >= 0 && row < model_->rowCount())
    {
        selectRow(row);
        emit clicked(model_->index(row, 0));
    }
}

QString NoteBrowser::searchText() const
{
    return rootObject() ? rootObject()->property("searchText").toString() : QString();
}

void NoteBrowser::setSearchText(const QString& text)
{
    if (auto* root = rootObject())
        root->setProperty("searchText", text);
}

void NoteBrowser::focusSearch()
{
    if (auto* root = rootObject())
    {
        setFocus(Qt::ShortcutFocusReason);
        QMetaObject::invokeMethod(root, "focusSearch");
    }
}
