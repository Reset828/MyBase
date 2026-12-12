#ifndef MYBASE_NOTE_LIST_ITEM_H
#define MYBASE_NOTE_LIST_ITEM_H

#include <QDateTime>
#include <QStringList>
#include <QtGlobal>

// 笔记列表的展示数据：由服务过滤与汇总后提供给界面模型。
struct NoteListItem
{
    qint64 id = -1;
    QString title;
    QDateTime modifiedTime;
    QStringList tags;
};

#endif // MYBASE_NOTE_LIST_ITEM_H
