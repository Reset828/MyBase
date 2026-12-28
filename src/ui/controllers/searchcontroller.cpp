#include "searchcontroller.h"

#include "searchengine.h"
#include "notebrowser.h"
#include "notelistmodel.h"
#include "searchresultmodel.h"

#include <QComboBox>
#include <QSignalBlocker>
#include <utility>

SearchController::SearchController(SearchEngine& engine, NoteListModel* listModel,
                                   SearchResultModel* resultModel, NoteBrowser* browser, QObject* parent)
    : QObject(parent),
      engine_(engine),
      listModel_(listModel),
      resultModel_(resultModel),
      browser_(browser)
{
    searchDebounce_.setSingleShot(true);
    searchDebounce_.setInterval(180);
    connect(&searchDebounce_, &QTimer::timeout, this, &SearchController::startPendingSearch);
    browser_->setModel(listModel_, false);
}

void SearchController::attachWidgets(QComboBox* tagMatchModeCombo, StatusMessageFn statusMessage)
{
    tagMatchModeCombo_ = tagMatchModeCombo;
    statusMessage_ = std::move(statusMessage);
    connect(browser_, &NoteBrowser::searchTextChanged, this, [this]() { requestSearch(true); });
    connect(browser_, &NoteBrowser::retryRequested, this, &SearchController::runSearch);
    if (tagMatchModeCombo_)
        connect(tagMatchModeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
                this, &SearchController::runSearch);
}

void SearchController::setTagSelection(const QVector<qint64>& tagIds)
{
    selectedTagIds_.clear();
    for (qint64 tagId : tagIds)
    {
        if (tagId > 0)
            selectedTagIds_.insert(tagId);
    }
    runSearch();
}

void SearchController::setSelectedTags(const QSet<qint64>& tagIds)
{
    selectedTagIds_ = tagIds;
}

void SearchController::runSearch()
{
    requestSearch(false);
}

void SearchController::requestSearch(bool debounce)
{
    if (shuttingDown_)
        return;

    // 输入变化时立即递增序号，避免防抖期间旧结果覆盖新筛选条件。
    ++searchRequestId_;
    searchDebounce_.stop();
    const QString query = searchText().trimmed();
    if (query.isEmpty() && selectedTagIds_.isEmpty())
    {
        pendingSearch_.reset();
        browser_->setModel(listModel_, false);
        return;
    }

    const TagMatchMode matchMode = static_cast<TagMatchMode>(
        tagMatchModeCombo_ ? tagMatchModeCombo_->currentData().toInt() : 0);
    pendingSearch_ = PendingSearch{query, selectedTagIds_, matchMode};
    browser_->beginSearch();
    if (debounce && !query.isEmpty())
        searchDebounce_.start();
    else
        startPendingSearch();
}

void SearchController::startPendingSearch()
{
    // 定时器和上一次查询都已结束时，才提交最新的一次查询。
    if (activeSearch_ || searchDebounce_.isActive() || !pendingSearch_)
        return;

    const quint64 requestId = searchRequestId_;
    const PendingSearch request = std::move(*pendingSearch_);
    pendingSearch_.reset();
    auto* watcher = new QFutureWatcher<SearchOutcome>(this);
    activeSearch_ = watcher;
    connect(watcher, &QFutureWatcher<SearchOutcome>::finished, this,
            [this, watcher, requestId]()
            {
                activeSearch_ = nullptr;
                watcher->deleteLater();
                if (requestId != searchRequestId_)
                {
                    startPendingSearch();
                    return;
                }
                auto outcome = watcher->result();
                if (!outcome.error.isEmpty())
                {
                    resultModel_->setResults({});
                    browser_->setModel(resultModel_, true, outcome.error);
                    if (statusMessage_)
                        statusMessage_(outcome.error, 6000);
                    return;
                }
                auto& results = outcome.items;
                // 全文检索可命中加密笔记的标题，仅普通笔记列表中的条目可展示摘要。
                for (auto& result : results)
                {
                    if (!listModel_->containsNote(result.noteId))
                        result.snippet.clear();
                }
                resultModel_->setResults(results);
                browser_->setModel(resultModel_, true);
                if (statusMessage_)
                    statusMessage_(QStringLiteral("找到 %1 条笔记").arg(results.size()), 3000);
            });
    watcher->setFuture(engine_.searchWithStatusAsync(request.query, request.tagIds, request.matchMode));
}

void SearchController::shutdown()
{
    shuttingDown_ = true;
    ++searchRequestId_;
    searchDebounce_.stop();
    pendingSearch_.reset();
    if (activeSearch_)
        activeSearch_->waitForFinished();
}

QString SearchController::searchText() const
{
    return browser_->searchText();
}

void SearchController::setSearchText(const QString& text)
{
    const QSignalBlocker blocker(browser_);
    browser_->setSearchText(text);
}

int SearchController::tagMatchModeIndex() const
{
    return tagMatchModeCombo_ ? tagMatchModeCombo_->currentIndex() : 0;
}

void SearchController::setTagMatchModeIndex(int index)
{
    if (tagMatchModeCombo_)
    {
        const QSignalBlocker blocker(tagMatchModeCombo_);
        tagMatchModeCombo_->setCurrentIndex(index);
    }
}
