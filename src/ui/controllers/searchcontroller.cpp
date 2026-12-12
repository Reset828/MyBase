#include "searchcontroller.h"

#include "searchengine.h"
#include "notelistmodel.h"
#include "searchresultmodel.h"

#include <QComboBox>
#include <QFutureWatcher>
#include <QLineEdit>
#include <QListView>

SearchController::SearchController(SearchEngine& engine, NoteListModel* listModel,
                                   SearchResultModel* resultModel, QListView* listView, QObject* parent)
    : QObject(parent),
      engine_(engine),
      listModel_(listModel),
      resultModel_(resultModel),
      listView_(listView)
{
}

void SearchController::attachWidgets(QLineEdit* searchLine, QComboBox* tagMatchModeCombo,
                                     StatusMessageFn statusMessage)
{
    searchLine_ = searchLine;
    tagMatchModeCombo_ = tagMatchModeCombo;
    statusMessage_ = std::move(statusMessage);
    if (searchLine_)
        connect(searchLine_, &QLineEdit::textChanged, this, &SearchController::runSearch);
    if (tagMatchModeCombo_)
        connect(tagMatchModeCombo_, qOverload<int>(&QComboBox::currentIndexChanged),
                this, &SearchController::runSearch);
}

void SearchController::setListRefresh(std::function<void()> refresh)
{
    listRefresh_ = std::move(refresh);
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
    const QString query = searchLine_ ? searchLine_->text().trimmed() : QString();
    if (query.isEmpty() && selectedTagIds_.isEmpty())
    {
        ++searchRequestId_;
        if (listView_ && listModel_)
        {
            listView_->setModel(listModel_);
            if (listRefresh_)
                listRefresh_();
        }
        return;
    }

    const quint64 requestId = ++searchRequestId_;
    for (auto it = activeSearchFutures_.begin(); it != activeSearchFutures_.end();)
    {
        if (it->isFinished())
        {
            it = activeSearchFutures_.erase(it);
        }
        else
        {
            ++it;
        }
    }

    const TagMatchMode matchMode = static_cast<TagMatchMode>(
        tagMatchModeCombo_ ? tagMatchModeCombo_->currentData().toInt() : 0);
    QFuture<QVector<SearchResult>> future = engine_.combinedSearchAsync(query, selectedTagIds_, matchMode);
    activeSearchFutures_.append(future);

    auto* watcher = new QFutureWatcher<QVector<SearchResult>>(this);
    connect(watcher, &QFutureWatcher<QVector<SearchResult>>::finished, this,
            [this, watcher, requestId]()
            {
                const QVector<SearchResult> results = watcher->result();
                watcher->deleteLater();
                if (requestId != searchRequestId_)
                    return;
                resultModel_->setResults(results);
                if (listView_)
                    listView_->setModel(resultModel_);
                if (statusMessage_)
                    statusMessage_(QStringLiteral("找到 %1 条笔记").arg(results.size()), 0);
            });
    watcher->setFuture(future);
}

void SearchController::shutdown()
{
    ++searchRequestId_;
    for (QFuture<QVector<SearchResult>>& future : activeSearchFutures_)
    {
        future.waitForFinished();
    }
    activeSearchFutures_.clear();
}

QString SearchController::searchText() const
{
    return searchLine_ ? searchLine_->text() : QString();
}

void SearchController::setSearchText(const QString& text)
{
    if (searchLine_)
        searchLine_->setText(text);
}

int SearchController::tagMatchModeIndex() const
{
    return tagMatchModeCombo_ ? tagMatchModeCombo_->currentIndex() : 0;
}

void SearchController::setTagMatchModeIndex(int index)
{
    if (tagMatchModeCombo_)
        tagMatchModeCombo_->setCurrentIndex(index);
}
