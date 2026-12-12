#include "notelistmodel.h"

#include <QStandardItem>

NoteListModel::NoteListModel(QObject* parent)
    : QStandardItemModel(parent)
{
    setHorizontalHeaderLabels({QStringLiteral("Title"),
                               QStringLiteral("Modified"),
                               QStringLiteral("Tags")});
}

void NoteListModel::setItems(const QVector<NoteListItem>& items)
{
    removeRows(0, rowCount());
    for (const NoteListItem& item : items)
    {
        auto* titleItem = new QStandardItem(item.title);
        titleItem->setData(item.id, Qt::UserRole);
        titleItem->setData(false, Qt::UserRole + 2);

        auto* modifiedItem = new QStandardItem(
            item.modifiedTime.toString(QStringLiteral("yyyy-MM-dd hh:mm")));

        auto* tagsItem = new QStandardItem(item.tags.join(QStringLiteral(", ")));

        appendRow({titleItem, modifiedItem, tagsItem});
    }
}
