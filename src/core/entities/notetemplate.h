#ifndef MYBASE_NOTE_TEMPLATE_H
#define MYBASE_NOTE_TEMPLATE_H

#include <QJsonObject>
#include <QString>
#include <QtGlobal>

struct NoteTemplate
{
    qint64 id = -1;
    QString name;
    QString content;
    bool builtIn = false;
    QString description;
    QString category;
    QJsonObject variables;
    qint64 createdTime = 0;
    qint64 modifiedTime = 0;
};

#endif // MYBASE_NOTE_TEMPLATE_H
