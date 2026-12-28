#ifndef NOTEBROWSER_H
#define NOTEBROWSER_H

#include <QAbstractItemModel>
#include <QPointer>
#include <QQuickWidget>
#include <QTimer>

// 笔记浏览区的视图适配器。QML 只传递行号，笔记 ID 始终由当前模型解析。
class NoteBrowser final : public QQuickWidget
{
    Q_OBJECT
public:
    explicit NoteBrowser(QQmlEngine* engine, QWidget* parent = nullptr);

    void setModel(QAbstractItemModel* model, bool filtered, const QString& error = {});
    void beginSearch();
    void selectNote(qint64 noteId);
    QModelIndex currentIndex() const;
    QString searchText() const;
    void setSearchText(const QString& text);
    void focusSearch();

signals:
    void clicked(const QModelIndex& index);
    void selectionAvailableChanged(bool available);
    void searchTextChanged();
    void resetRequested();
    void retryRequested();
    void newRequested();

private slots:
    void selectRow(int row);
    void openRow(int row);

private:
    void updateSelection();
    void scheduleSelectionUpdate();

    QPointer<QAbstractItemModel> model_;
    QTimer selectionTimer_;
    qint64 selectedNoteId_ = -1;
    bool selectionAvailable_ = false;
    bool busy_ = false;
};

#endif // NOTEBROWSER_H
