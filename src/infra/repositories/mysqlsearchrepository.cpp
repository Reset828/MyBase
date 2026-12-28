#include "mysqlsearchrepository.h"
#include "mysqlsettings.h"

#include <QDebug>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

namespace
{
QString candidateFilter(const QStringList& terms, int tokenSize)
{
    if (tokenSize < 1 || tokenSize > 10)
        return {};

    // The ngram parser drops tokens containing a stopword. Use Han characters
    // and numbers, and short consonant runs for codes such as PLC and TCP.
    static const QRegularExpression runs(QStringLiteral(
        R"([\x{4E00}-\x{9FFF}]+|[0-9]+|[BCDFGHJKLMNPQRSTVXZbcdfghjklmnpqrstvxz]+)"));
    constexpr int maxTokens = 8;
    QStringList required;
    for (const auto& term : terms)
    {
        auto matches = runs.globalMatch(term);
        while (matches.hasNext())
        {
            const auto match = matches.next();
            if (match.capturedLength() < tokenSize ||
                (tokenSize > 3 && term.at(match.capturedStart()).isLetter()
                 && term.at(match.capturedStart()).unicode() < 128))
                continue;

            // Sample both ends so that codes with a common prefix remain selective.
            // Never copy punctuation or user-supplied operators into the Boolean query.
            for (const auto start : {match.capturedStart(), match.capturedEnd() - tokenSize})
            {
                const QString token = QLatin1Char('+') + term.mid(start, tokenSize);
                if (!required.contains(token))
                    required.append(token);
                if (required.size() == maxTokens)
                    return required.join(QLatin1Char(' '));
            }
        }
    }
    return required.join(QLatin1Char(' '));
}

struct SearchStatement
{
    QString sql;
    QVariantList bindings;
};

SearchStatement makeStatement(const QStringList& terms, const QSet<qint64>& tagIds,
                              TagMatchMode matchMode, int snippetContextLength, int indexedTokenSize)
{
    SearchStatement statement;
    auto& sql = statement.sql;
    auto& bindings = statement.bindings;
    sql = QStringLiteral("SELECT n.id, n.title, n.modified_time");
    if (!terms.isEmpty())
    {
        // Extract a bounded window around the first term found in the body. If all hits
        // are in the title, the offset is NULL and the title serves as the snippet.
        QStringList positions;
        const int context = qBound(1, snippetContextLength, 200);
        qlonglong longest = 0;
        for (const auto& term : terms)
        {
            positions.append(QStringLiteral("NULLIF(LOCATE(?, n.content), 0)"));
            bindings.append(term);
            longest = qMax<qlonglong>(longest, term.size());
        }
        sql += QStringLiteral(R"(
            , CASE WHEN n.is_encrypted = 0 THEN
                COALESCE(SUBSTRING(n.content,
                    GREATEST(1, CAST(COALESCE(%1, NULL) AS SIGNED) - CAST(? AS SIGNED)), ?), n.title)
              ELSE '' END AS excerpt
            , CASE WHEN n.is_encrypted = 0 THEN
                MATCH(n.title, n.content) AGAINST (? IN NATURAL LANGUAGE MODE)
              ELSE 0 END AS score
        )").arg(positions.join(QStringLiteral(", ")));
        bindings.append(context);
        bindings.append(2 * context + longest);
        bindings.append(terms.join(QLatin1Char(' ')));
    }
    sql += QStringLiteral(" FROM notes n WHERE n.is_deleted = 0");

    // FULLTEXT only narrows the candidate set. Always verify complete literals,
    // including short terms and punctuation, and never match encrypted bodies.
    const QString candidates = candidateFilter(terms, indexedTokenSize);
    if (!candidates.isEmpty())
    {
        sql += QStringLiteral(" AND MATCH(n.title, n.content) AGAINST (? IN BOOLEAN MODE)");
        bindings.append(candidates);
    }
    for (const auto& term : terms)
    {
        sql += QStringLiteral(" AND (LOCATE(?, n.title) > 0 OR "
                              "(n.is_encrypted = 0 AND LOCATE(?, n.content) > 0))");
        bindings.append(term);
        bindings.append(term);
    }
    if (!tagIds.isEmpty())
    {
        QStringList placeholders;
        for (const auto id : tagIds)
        {
            placeholders.append(QStringLiteral("?"));
            bindings.append(id);
        }
        sql += QStringLiteral(" AND n.id IN (SELECT nt.note_id FROM note_tags nt WHERE nt.tag_id IN (%1)")
                   .arg(placeholders.join(QStringLiteral(", ")));
        if (matchMode == TagMatchMode::And)
        {
            sql += QStringLiteral(" GROUP BY nt.note_id HAVING COUNT(DISTINCT nt.tag_id) = ?");
            bindings.append(static_cast<qlonglong>(tagIds.size()));
        }
        sql += QLatin1Char(')');
    }
    sql += terms.isEmpty() ? QStringLiteral(" ORDER BY n.modified_time DESC, n.id DESC")
                           : QStringLiteral(" ORDER BY score DESC, n.modified_time DESC, n.id DESC");
    return statement;
}
} // namespace

QVector<SearchResult> MySqlSearchRepository::searchNotes(const QString& keywords, int snippetContextLength)
{
    return searchNotesByTags(keywords, {}, TagMatchMode::And, snippetContextLength);
}

QVector<SearchResult> MySqlSearchRepository::searchNotesByTags(const QString& keywords,
                                                               const QSet<qint64>& tagIds,
                                                               TagMatchMode matchMode,
                                                               int snippetContextLength)
{
    return query(keywords, tagIds, matchMode, snippetContextLength).items;
}

SearchOutcome MySqlSearchRepository::query(const QString& keywords, const QSet<qint64>& tagIds,
                                           TagMatchMode matchMode, int snippetContextLength)
{
    QStringList terms = keywords.simplified().split(QLatin1Char(' '), Qt::SkipEmptyParts);
    terms.removeDuplicates();
    if (terms.isEmpty() && tagIds.isEmpty())
        return {};

    // QtConcurrent jobs must create and release their own connection on the calling thread.
    const QString name = QStringLiteral("mybase-search-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
    QSqlDatabase db;
    const auto cleanup = qScopeGuard([&db, &name] {
        db.close();
        db = QSqlDatabase();
        if (QSqlDatabase::contains(name))
            QSqlDatabase::removeDatabase(name);
    });
    QString error;
    int tokenSize = 0;
    if (!settings_.open(db, name, error, nullptr, &tokenSize))
    {
        return {{}, error};
    }

    // The server may have restarted with different ngram settings since sign-in.
    const auto statement = makeStatement(terms, tagIds, matchMode, snippetContextLength,
                                         tokenSize == settings_.indexedTokenSize ? tokenSize : 0);
    QSqlQuery query(db);
    query.setForwardOnly(true);
    if (!query.prepare(statement.sql))
    {
        qWarning() << "Cannot prepare MySQL search:" << query.lastError().nativeErrorCode();
        return {{}, QStringLiteral("无法准备检索，请检查数据库版本及全文索引。")};
    }
    for (const auto& value : statement.bindings)
        query.addBindValue(value);
    if (!query.exec())
    {
        qWarning() << "MySQL search failed:" << query.lastError().nativeErrorCode();
        return {{}, QStringLiteral("检索失败，请检查网络及数据库权限后重试。")};
    }
    QVector<SearchResult> results;
    while (query.next())
    {
        SearchResult result{};
        result.noteId = query.value(0).toLongLong();
        result.title = query.value(1).toString();
        result.modifiedTime = QDateTime::fromMSecsSinceEpoch(query.value(2).toLongLong());
        if (!terms.isEmpty())
        {
            result.snippet = query.value(3).toString();
            result.relevanceScore = query.value(4).toDouble();
        }
        results.append(result);
    }
    if (query.lastError().isValid())
    {
        qWarning() << "Cannot finish reading MySQL search results:" << query.lastError().nativeErrorCode();
        return {{}, QStringLiteral("检索结果读取中断，请重试。")};
    }
    return {results, {}};
}
