#ifndef MYBASE_NOTE_REVISION_H
#define MYBASE_NOTE_REVISION_H

#include <QString>
#include <QtGlobal>

struct NoteRevision
{
    qint64 id = -1;
    QString title;
    QString content;
    qint64 createdTime = 0;
};

#endif // MYBASE_NOTE_REVISION_H
