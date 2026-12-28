#ifndef NAVIGATIONPANE_H
#define NAVIGATIONPANE_H

#include <QSet>
#include <QWidget>

class MarkdownOutlineModel;
class QComboBox;
class QLabel;
class QTreeView;
class TagManager;
class TagTreeView;

class NavigationPane final : public QWidget
{
    Q_OBJECT
public:
    explicit NavigationPane(TagManager* tags, QWidget* parent = nullptr);

    QComboBox* matchModeCombo() const { return matchModeCombo_; }
    void setSelectedTags(const QSet<qint64>& ids);
    void setMarkdown(const QString& markdown);

signals:
    void tagSelectionChanged(const QVector<qint64>& ids);
    void outlineActivated(int position);

private:
    TagTreeView* tagTree_;
    QComboBox* matchModeCombo_;
    QTreeView* outline_;
    MarkdownOutlineModel* outlineModel_;
    QLabel* outlineHint_;
};

#endif // NAVIGATIONPANE_H
