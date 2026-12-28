#pragma once
#include <QRegularExpression>
#include <QStringList>

// SQLite fixtures alone translate the user's literal keywords to FTS5 syntax.
inline QString legacyFtsQuery(const QString& keywords)
{
    auto terms = keywords.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    for (auto& term : terms)
        term = QLatin1Char('"') + term.replace(QStringLiteral("\""), QStringLiteral("\"\"")) + QLatin1Char('"');
    return terms.join(QStringLiteral(" AND "));
}
