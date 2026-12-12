#ifndef NOTELISTMODEL_H
#define NOTELISTMODEL_H

#include <QStandardItemModel>
#include <QVector>
#include "noteentry.h"

// 展示模型：只负责把列表数据映射为三列（标题、修改时间、标签）。
class NoteListModel final : public QStandardItemModel
{
public:
    explicit NoteListModel(QObject* parent = nullptr);

    void setItems(const QVector<NoteListItem>& items);
};

#endif // NOTELISTMODEL_H
