#ifndef MYBASE_MYSQLSEARCHREPOSITORY_H
#define MYBASE_MYSQLSEARCHREPOSITORY_H

#include "repositories.h"

struct MySqlSettings;

class MySqlSearchRepository final : public ISearchRepository
{
public:
    explicit MySqlSearchRepository(const MySqlSettings& settings) : settings_(settings) {}

    SearchOutcome query(const QString& keywords, const QSet<qint64>& tagIds,
                        TagMatchMode mode, int contextLength) override;
    QVector<SearchResult> searchNotes(const QString& keywords, int snippetContextLength) override;
    QVector<SearchResult> searchNotesByTags(const QString& keywords, const QSet<qint64>& tagIds,
                                            TagMatchMode matchMode, int snippetContextLength) override;

private:
    const MySqlSettings& settings_;
};

#endif // MYBASE_MYSQLSEARCHREPOSITORY_H
