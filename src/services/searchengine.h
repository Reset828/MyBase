#ifndef SEARCHENGINE_H
#define SEARCHENGINE_H

#include <QVector>
#include <QString>
#include <QSet>
#include <QFuture>
#include "searchresult.h"
#include "repositories.h"

class SearchEngine
{
public:
    SearchEngine();
    explicit SearchEngine(ISearchRepository& searchRepository);

    // Historical API implemented only in the legacy test target.
    QString buildFTS5Query(const QString& keywords) const;

    QVector<SearchResult> searchNotes(const QString& query);

    QVector<SearchResult> combinedSearch(const QString& query, const QSet<qint64>& tagIds,
                                         TagMatchMode matchMode = TagMatchMode::And);

    QFuture<QVector<SearchResult>> combinedSearchAsync(const QString& query,
                                                       const QSet<qint64>& tagIds,
                                                       TagMatchMode matchMode = TagMatchMode::And);

    QFuture<QVector<SearchResult>> searchNotesAsync(const QString& query);
    QFuture<SearchOutcome> searchWithStatusAsync(const QString& query, const QSet<qint64>& tagIds,
                                                 TagMatchMode matchMode);

    int getSnippetContextLength() const
    {
        return snippetContextLength_;
    }
    void setSnippetContextLength(int length)
    {
        snippetContextLength_ = length;
    }

private:
    ISearchRepository* searchRepository_ = nullptr;
    int snippetContextLength_;
};

#endif // SEARCHENGINE_H
