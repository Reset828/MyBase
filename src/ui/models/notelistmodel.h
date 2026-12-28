#ifndef NOTELISTMODEL_H
#define NOTELISTMODEL_H

#include <QStandardItemModel>
#include <QSet>
#include <QVector>
#include "noteentry.h"

// 保留原有三列（标题、修改时间、标签），在首列提供浏览区展示角色。
class NoteListModel final : public QStandardItemModel
{
public:
    enum Roles
    {
        TitleRole = Qt::UserRole + 3,
        TimestampRole,
        DetailRole
    };

    explicit NoteListModel(QObject* parent = nullptr);

    void setItems(const QVector<NoteListItem>& items);
    bool containsNote(qint64 id) const { return noteIds_.contains(id); }

private:
    QSet<qint64> noteIds_;
};

#endif // NOTELISTMODEL_H
