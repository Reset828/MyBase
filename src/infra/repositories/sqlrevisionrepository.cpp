#include "sqlrevisionrepository.h"

#include <QSqlQuery>
#include <QVariant>

QVector<NoteRevision> SqlRevisionRepository::revisions(qint64 noteId) const
{
    QVector<NoteRevision> result;
    QSqlQuery query(db_);
    query.prepare(QStringLiteral("SELECT id,title,content,created_time FROM note_revisions WHERE note_id=:id ORDER BY created_time DESC,id DESC"));
    query.bindValue(QStringLiteral(":id"), noteId);
    if (!query.exec())
        return result;
    while (query.next())
        result.append({query.value(0).toLongLong(), query.value(1).toString(), query.value(2).toString(), query.value(3).toLongLong()});
    return result;
}
