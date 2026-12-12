#ifndef SEARCHCONTROLLER_H
#define SEARCHCONTROLLER_H

#include <QObject>
#include <QFuture>
#include <QSet>
#include <QVector>
#include <functional>

class QComboBox;
class QLineEdit;
class QListView;
class SearchEngine;
class NoteListModel;
class SearchResultModel;
struct SearchResult;

// 搜索交互：关键词、标签匹配模式、异步请求与结果视图切换，负责请求竞态防护。
class SearchController final : public QObject
{
    Q_OBJECT
public:
    using StatusMessageFn = std::function<void(const QString&, int)>;

    SearchController(SearchEngine& engine, NoteListModel* listModel, SearchResultModel* resultModel,
                     QListView* listView, QObject* parent = nullptr);

    void attachWidgets(QLineEdit* searchLine, QComboBox* tagMatchModeCombo, StatusMessageFn statusMessage);
    void setListRefresh(std::function<void()> refresh);

    void setTagSelection(const QVector<qint64>& tagIds);
    void setSelectedTags(const QSet<qint64>& tagIds);
    void runSearch();
    void shutdown();

    QString searchText() const;
    void setSearchText(const QString& text);
    int tagMatchModeIndex() const;
    void setTagMatchModeIndex(int index);
    QSet<qint64> selectedTagIds() const { return selectedTagIds_; }

private:
    SearchEngine& engine_;
    NoteListModel* listModel_ = nullptr;
    SearchResultModel* resultModel_ = nullptr;
    QListView* listView_ = nullptr;
    QLineEdit* searchLine_ = nullptr;
    QComboBox* tagMatchModeCombo_ = nullptr;
    StatusMessageFn statusMessage_;
    std::function<void()> listRefresh_;
    QSet<qint64> selectedTagIds_;
    QVector<QFuture<QVector<SearchResult>>> activeSearchFutures_;
    quint64 searchRequestId_ = 0;
};

#endif // SEARCHCONTROLLER_H
