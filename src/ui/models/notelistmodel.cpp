#include "notelistmodel.h"

#include <QStandardItem>

NoteListModel::NoteListModel(QObject* parent)
    : QStandardItemModel(parent)
{
    setHorizontalHeaderLabels({QStringLiteral("Title"),
                               QStringLiteral("Modified"),
                               QStringLiteral("Tags")});
    auto roles = roleNames();
    roles[TitleRole] = "title";
    roles[TimestampRole] = "timestamp";
    roles[DetailRole] = "detail";
    setItemRoleNames(roles);
}

void NoteListModel::setItems(const QVector<NoteListItem>& items)
{
    noteIds_.clear();
    noteIds_.reserve(items.size());
    int row = 0;
    for (const NoteListItem& note : items)
    {
        noteIds_.insert(note.id);
        // 自动保存通常只更新修改时间。保留 ID 顺序未变的行，避免列表跳回顶部。
        if (row < rowCount() && index(row, 0).data(Qt::UserRole).toLongLong() != note.id)
            removeRows(row, rowCount() - row);

        const bool append = row == rowCount();
        auto* titleItem = append ? new QStandardItem() : item(row, 0);
        auto* modifiedItem = append ? new QStandardItem() : item(row, 1);
        auto* tagsItem = append ? new QStandardItem() : item(row, 2);
        const QString timestamp = note.modifiedTime.toString(QStringLiteral("yyyy-MM-dd HH:mm"));
        const QString tags = note.tags.join(QStringLiteral(", "));
        titleItem->setText(note.title);
        titleItem->setData(note.id, Qt::UserRole);
        titleItem->setData(false, Qt::UserRole + 2);
        titleItem->setData(note.title, TitleRole);
        titleItem->setData(timestamp, TimestampRole);
        titleItem->setData(tags, DetailRole);
        modifiedItem->setText(timestamp);
        tagsItem->setText(tags);
        if (append)
            appendRow({titleItem, modifiedItem, tagsItem});
        ++row;
    }
    if (row < rowCount())
        removeRows(row, rowCount() - row);
}
