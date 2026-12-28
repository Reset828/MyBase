#include "navigationpane.h"
#include "markdownoutlinemodel.h"
#include "tagtreeview.h"
#include "repositories.h"

#include <QComboBox>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QVBoxLayout>

namespace
{
QLabel* emptyHint(const QString& text)
{
    auto* label = new QLabel(text);
    label->setObjectName(QStringLiteral("navigationHint"));
    label->setWordWrap(true);
    label->setAlignment(Qt::AlignCenter);
    return label;
}
}

NavigationPane::NavigationPane(TagManager* tags, QWidget* parent)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("navigationPane"));
    setAttribute(Qt::WA_StyledBackground);
    setMinimumWidth(176);
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    auto* tabs = new QTabWidget(this);
    tabs->setObjectName(QStringLiteral("navigationTabs"));
    layout->addWidget(tabs);

    auto* tagPage = new QWidget();
    auto* tagLayout = new QVBoxLayout(tagPage);
    tagLayout->setContentsMargins(12, 14, 12, 14);
    tagLayout->setSpacing(10);
    auto* addTag = new QPushButton(tr("＋  新建标签"));
    addTag->setObjectName(QStringLiteral("addTagButton"));
    tagLayout->addWidget(addTag);
    auto* tagHint = emptyHint(tr("还没有标签"));
    tagLayout->addWidget(tagHint);
    tagTree_ = new TagTreeView();
    tagTree_->setFrameShape(QFrame::NoFrame);
    tagTree_->setIndentation(14);
    tagTree_->setTagManager(tags);
    tagLayout->addWidget(tagTree_, 1);
    matchModeCombo_ = new QComboBox();
    matchModeCombo_->setAccessibleName(tr("标签匹配方式"));
    matchModeCombo_->addItem(tr("全部匹配 (AND)"), static_cast<int>(TagMatchMode::And));
    matchModeCombo_->addItem(tr("任一匹配 (OR)"), static_cast<int>(TagMatchMode::Or));
    matchModeCombo_->setToolTip(tr("按住 Ctrl 选择多个标签，再选择匹配方式"));
    tagLayout->addWidget(matchModeCombo_);
    tabs->addTab(tagPage, tr("标签"));

    const auto updateHint = [this, tagHint]() { tagHint->setVisible(tagTree_->model()->rowCount() == 0); };
    connect(tagTree_->model(), &QAbstractItemModel::rowsInserted, this, updateHint);
    connect(tagTree_->model(), &QAbstractItemModel::rowsRemoved, this, updateHint);
    connect(tagTree_->model(), &QAbstractItemModel::modelReset, this, updateHint);
    updateHint();
    connect(addTag, &QPushButton::clicked, tagTree_, &TagTreeView::onNewRootTag);
    connect(tagTree_, &TagTreeView::tagSelectionChanged, this, &NavigationPane::tagSelectionChanged);

    auto* outlinePage = new QWidget();
    auto* outlineLayout = new QVBoxLayout(outlinePage);
    outlineLayout->setContentsMargins(6, 14, 6, 14);
    outlineHint_ = emptyHint(tr("在笔记中添加 Markdown 标题后，这里会显示大纲。"));
    outlineLayout->addWidget(outlineHint_);
    outline_ = new QTreeView();
    outline_->setFrameShape(QFrame::NoFrame);
    outline_->setHeaderHidden(true);
    outline_->setIndentation(14);
    outlineModel_ = new MarkdownOutlineModel(outline_);
    outline_->setModel(outlineModel_);
    outlineLayout->addWidget(outline_, 1);
    tabs->addTab(outlinePage, tr("大纲"));
    connect(outline_, &QTreeView::clicked, this, [this](const QModelIndex& index)
            { emit outlineActivated(index.data(MarkdownOutlineModel::PositionRole).toInt()); });
}

void NavigationPane::setSelectedTags(const QSet<qint64>& ids)
{
    // 会话恢复时只更新视图，避免每选中一个标签就发起一次异步搜索。
    const QSignalBlocker blocker(tagTree_);
    tagTree_->clearSelection();
    auto* model = tagTree_->model();
    for (qint64 id : ids)
    {
        const auto matches = model->match(model->index(0, 0), Qt::UserRole, id, 1,
                                          Qt::MatchExactly | Qt::MatchRecursive);
        if (!matches.isEmpty())
        {
            const QModelIndex index = matches.first();
            tagTree_->selectionModel()->select(index, QItemSelectionModel::Select | QItemSelectionModel::Rows);
            for (auto parent = index.parent(); parent.isValid(); parent = parent.parent())
                tagTree_->expand(parent);
        }
    }
}

void NavigationPane::setMarkdown(const QString& markdown)
{
    outlineModel_->setMarkdown(markdown);
    outlineHint_->setVisible(outlineModel_->rowCount() == 0);
    outline_->expandAll();
}
