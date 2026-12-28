#ifndef DATABASESQLHELPERS_H
#define DATABASESQLHELPERS_H

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QString>
#include <QVariant>

namespace database_sql
{

inline qint64 lastInsertId(QSqlDatabase& db, QSqlQuery& query)
{
    if (db.driverName() == QStringLiteral("QSQLITE"))
    {
        const qint64 id = query.lastInsertId().toLongLong();
        return id > 0 ? id : -1;
    }

    // LAST_INSERT_ID() belongs to this MySQL connection, including when using ODBC.
    query.finish();
    QSqlQuery result(db);
    if (!result.exec(QStringLiteral("SELECT LAST_INSERT_ID()")) || !result.next())
        return -1;
    const qint64 id = result.value(0).toLongLong();
    return id > 0 ? id : -1;
}

inline void bindTagParent(QSqlQuery& query, const QString& placeholder, qint64 parentId)
{
    query.bindValue(placeholder, parentId < 0 ? QVariant() : QVariant(parentId));
}

inline qint64 tagParentId(const QVariant& value)
{
    return value.isNull() ? -1 : value.toLongLong();
}

} // namespace database_sql

#endif // DATABASESQLHELPERS_H
