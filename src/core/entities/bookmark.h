#ifndef MYBASE_NOTE_BOOKMARK_H
#define MYBASE_NOTE_BOOKMARK_H

#include <QString>
#include <QtGlobal>

struct NoteBookmark
{
    qint64 id = -1;
    qint64 noteId = -1;
    QString label;
    int position = 0;
    QString anchor;
    QString contentFingerprint;
    qint64 createdTime = 0;
};

#endif // MYBASE_NOTE_BOOKMARK_H
