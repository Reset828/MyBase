#include "sqltemplaterepository.h"

#include <QDateTime>
#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

QVector<NoteTemplate> SqlTemplateRepository::templates() const
{
    QVector<NoteTemplate> result;
    QSqlQuery query(db_);
    if (!query.exec(QStringLiteral("SELECT id,name,content,is_builtin,description,category,variables_json,created_time,modified_time FROM note_templates ORDER BY is_builtin DESC,name")))
        return result;
    while (query.next())
    {
        const QJsonDocument variables = QJsonDocument::fromJson(query.value(6).toString().toUtf8());
        NoteTemplate item;
        item.id = query.value(0).toLongLong();
        item.name = query.value(1).toString();
        item.content = query.value(2).toString();
        item.builtIn = query.value(3).toBool();
        item.description = query.value(4).toString();
        item.category = query.value(5).toString();
        item.variables = variables.object();
        item.createdTime = query.value(7).toLongLong();
        item.modifiedTime = query.value(8).toLongLong();
        result.append(item);
    }
    return result;
}

bool SqlTemplateRepository::saveTemplate(const NoteTemplate& item, QString* error)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    QSqlQuery query(db_);
    if (item.id > 0)
    {
        query.prepare(QStringLiteral("UPDATE note_templates SET name=:name,content=:content,"
                                     "description=COALESCE(:description,''),category=COALESCE(:category,''),"
                                     "variables_json=:variables,modified_time=:modified WHERE id=:id AND is_builtin=0"));
        query.bindValue(QStringLiteral(":id"), item.id);
    }
    else
    {
        query.prepare(QStringLiteral("INSERT INTO note_templates(name,content,is_builtin,modified_time,description,"
                                     "category,variables_json,created_time) VALUES(:name,:content,0,:modified,"
                                     "COALESCE(:description,''),COALESCE(:category,''),:variables,:created)"));
        query.bindValue(QStringLiteral(":created"), now);
    }
    query.bindValue(QStringLiteral(":name"), item.name.trimmed());
    query.bindValue(QStringLiteral(":content"), item.content);
    query.bindValue(QStringLiteral(":description"), item.description);
    query.bindValue(QStringLiteral(":category"), item.category);
    query.bindValue(QStringLiteral(":variables"), QString::fromUtf8(QJsonDocument(item.variables).toJson(QJsonDocument::Compact)));
    query.bindValue(QStringLiteral(":modified"), now);
    if (!query.exec() || (item.id > 0 && query.numRowsAffected() == 0))
    {
        if (error)
            *error = query.lastError().text().isEmpty() ? QStringLiteral("内置模板不可修改") : query.lastError().text();
        return false;
    }
    return true;
}

bool SqlTemplateRepository::removeTemplate(qint64 templateId)
{
    QSqlQuery query(db_);
    query.prepare(QStringLiteral("DELETE FROM note_templates WHERE id=:id AND is_builtin=0"));
    query.bindValue(QStringLiteral(":id"), templateId);
    return query.exec() && query.numRowsAffected() > 0;
}

bool SqlTemplateRepository::upsertBuiltIn(const NoteTemplate& item)
{
    QSqlQuery query(db_);
    const QString insert = QStringLiteral(
        "INSERT INTO note_templates(name,content,is_builtin,modified_time,description,category,variables_json,created_time) "
        "VALUES(:name,:content,1,:modified,COALESCE(:description,''),COALESCE(:category,''),:variables,:created) ");
    // A custom template can have the same name as a later built-in. Preserve all its fields.
    const QString onDuplicate = db_.driverName() != QStringLiteral("QSQLITE")
        ? QStringLiteral(R"(
            AS incoming ON DUPLICATE KEY UPDATE
                content=IF(note_templates.is_builtin=1,incoming.content,note_templates.content),
                description=IF(note_templates.is_builtin=1,incoming.description,note_templates.description),
                category=IF(note_templates.is_builtin=1,incoming.category,note_templates.category),
                variables_json=IF(note_templates.is_builtin=1,incoming.variables_json,note_templates.variables_json),
                modified_time=IF(note_templates.is_builtin=1,incoming.modified_time,note_templates.modified_time)
        )")
        : QStringLiteral(R"(
            ON CONFLICT(name) DO UPDATE SET content=excluded.content,description=excluded.description,
                category=excluded.category,variables_json=excluded.variables_json,modified_time=excluded.modified_time
            WHERE note_templates.is_builtin=1
        )");
    query.prepare(insert + onDuplicate);
    query.bindValue(QStringLiteral(":name"), item.name);
    query.bindValue(QStringLiteral(":content"), item.content);
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    query.bindValue(QStringLiteral(":created"), now);
    query.bindValue(QStringLiteral(":modified"), now);
    query.bindValue(QStringLiteral(":description"), item.description);
    query.bindValue(QStringLiteral(":category"), item.category);
    query.bindValue(QStringLiteral(":variables"), QString::fromUtf8(QJsonDocument(item.variables).toJson(QJsonDocument::Compact)));
    if (!query.exec())
    {
        qWarning() << "Could not seed built-in template" << query.lastError().text();
        return false;
    }
    return true;
}
