#include "searchengine.h"
#include <QtConcurrent>

SearchEngine::SearchEngine() : snippetContextLength_(30)
{
}

SearchEngine::SearchEngine(ISearchRepository& searchRepository)
    : searchRepository_(&searchRepository), snippetContextLength_(30)
{
}

QVector<SearchResult> SearchEngine::searchNotes(const QString& query)
{
    return searchRepository_ ? searchRepository_->searchNotes(query.trimmed(), snippetContextLength_)
                             : QVector<SearchResult>{};
}

QVector<SearchResult> SearchEngine::combinedSearch(const QString& query,
                                                   const QSet<qint64>& tagIds,
                                                   TagMatchMode matchMode)
{
    const QString keywords = query.trimmed();
    if (!searchRepository_)
        return {};
    if (tagIds.isEmpty())
    {
        return keywords.isEmpty()
                   ? QVector<SearchResult>{}
                   : searchRepository_->searchNotes(keywords, snippetContextLength_);
    }
    return searchRepository_->searchNotesByTags(keywords, tagIds, matchMode, snippetContextLength_);
}

QFuture<SearchOutcome> SearchEngine::searchWithStatusAsync(const QString& query,
                                                          const QSet<qint64>& tagIds,
                                                          TagMatchMode matchMode)
{
    return QtConcurrent::run([repository = searchRepository_, keywords = query.trimmed(),
                              tagIds, matchMode, context = snippetContextLength_]() -> SearchOutcome
    {
        if (!repository || (keywords.isEmpty() && tagIds.isEmpty()))
            return {};
        return repository->query(keywords, tagIds, matchMode, context);
    });
}

QFuture<QVector<SearchResult>> SearchEngine::combinedSearchAsync(const QString& query,
                                                                 const QSet<qint64>& tagIds,
                                                                 TagMatchMode matchMode)
{
    ISearchRepository* const repository = searchRepository_;
    const QString keywords = query.trimmed();
    const int snippetContextLength = snippetContextLength_;
    return QtConcurrent::run([repository, keywords, tagIds, matchMode, snippetContextLength]()
                             {
        if (!repository) return QVector<SearchResult>{};
        if (tagIds.isEmpty()) {
            if (keywords.isEmpty()) {
                return QVector<SearchResult>{};
            }
            return repository->searchNotes(keywords, snippetContextLength);
        }
        return repository->searchNotesByTags(keywords, tagIds, matchMode, snippetContextLength); });
}
QFuture<QVector<SearchResult>> SearchEngine::searchNotesAsync(const QString& query)
{
    ISearchRepository* const repository = searchRepository_;
    const QString keywords = query.trimmed();
    const int snippetContextLength = snippetContextLength_;
    return QtConcurrent::run([repository, keywords, snippetContextLength]()
                             {
        if (!repository || keywords.isEmpty()) {
            return QVector<SearchResult>{};
        }
        return repository->searchNotes(keywords, snippetContextLength); });
}
