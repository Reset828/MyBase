#ifndef SEARCHCONTROLLER_H
#define SEARCHCONTROLLER_H

#include <QObject>
#include <QFutureWatcher>
#include <QSet>
#include <QString>
#include <QTimer>
#include <QVector>
#include <functional>
#include <optional>

class QComboBox;
class NoteBrowser;
class SearchEngine;
class NoteListModel;
class SearchResultModel;
struct SearchOutcome;
enum class TagMatchMode;

// 搜索交互：关键词、标签匹配模式、异步请求与结果视图切换，负责请求竞态防护。
class SearchController final : public QObject
{
    Q_OBJECT
public:
    using StatusMessageFn = std::function<void(const QString&, int)>;

    SearchController(SearchEngine& engine, NoteListModel* listModel, SearchResultModel* resultModel,
                     NoteBrowser* browser, QObject* parent = nullptr);

    void attachWidgets(QComboBox* tagMatchModeCombo, StatusMessageFn statusMessage);

    void setTagSelection(const QVector<qint64>& tagIds);
    void setSelectedTags(const QSet<qint64>& tagIds);
    void runSearch();
    void shutdown();

    // 恢复或清空筛选条件时先批量设值，再由调用方统一执行 runSearch()。
    QString searchText() const;
    void setSearchText(const QString& text);
    int tagMatchModeIndex() const;
    void setTagMatchModeIndex(int index);
    QSet<qint64> selectedTagIds() const { return selectedTagIds_; }

private:
    struct PendingSearch
    {
        QString query;
        QSet<qint64> tagIds;
        TagMatchMode matchMode;
    };

    void requestSearch(bool debounce);
    void startPendingSearch();

    SearchEngine& engine_;
    NoteListModel* listModel_ = nullptr;
    SearchResultModel* resultModel_ = nullptr;
    NoteBrowser* browser_ = nullptr;
    QComboBox* tagMatchModeCombo_ = nullptr;
    StatusMessageFn statusMessage_;
    QSet<qint64> selectedTagIds_;
    QTimer searchDebounce_;
    std::optional<PendingSearch> pendingSearch_;
    QFutureWatcher<SearchOutcome>* activeSearch_ = nullptr;
    quint64 searchRequestId_ = 0;
    bool shuttingDown_ = false;
};

#endif // SEARCHCONTROLLER_H
