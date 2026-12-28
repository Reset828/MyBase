#include "databasemanager.h"
#include "notebrowser.h"
#include "notelistmodel.h"
#include "notemanager.h"
#include "searchengine.h"
#include <QApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFutureWatcher>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlEngine>
#include <QQuickItem>
#include <QSettings>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTextStream>
#include <algorithm>
#include <memory>

namespace
{
// Bulk creation runs outside the timed sections. The application's schema,
// indexes, FTS triggers and database connection settings are left intact.
bool seed(QSqlDatabase& db, int count)
{
    if (!db.transaction())
        return false;
    QSqlQuery query(db);
    const auto execute = [&query](const QString& sql)
    {
        if (query.exec(sql))
            return true;
        qCritical() << query.lastError();
        return false;
    };
    if (!execute(QStringLiteral(R"(
            WITH RECURSIVE seq(i) AS (VALUES(1) UNION ALL SELECT i + 1 FROM seq WHERE i < 64)
            INSERT INTO tags(id, name, created_time)
            SELECT i, printf('Topic %02d', i), 1700000000000 + i FROM seq)")))
        return false;

    if (!query.prepare(QStringLiteral(R"(
            WITH RECURSIVE seq(i) AS (VALUES(1) UNION ALL SELECT i + 1 FROM seq WHERE i < :count)
            INSERT INTO notes(id, title, content, created_time, modified_time)
            SELECT i, 'Project note ' || i,
                   '# Sprint ' || i || char(10) || printf('needle%04d ', i % 1000) || :body,
                   1700000000000 + i, 1700000000000 + i FROM seq)")))
        return false;
    query.bindValue(QStringLiteral(":count"), count);
    query.bindValue(QStringLiteral(":body"), QStringLiteral(
        "Meeting summary and next steps.\n\n"
        "- Review the project plan with the team.\n"
        "- Compare the desktop client changes and record the results.\n"
        "- Schedule a follow-up review.\n\n").repeated(3));
    if (!query.exec())
    {
        qCritical() << query.lastError();
        return false;
    }
    return execute(QStringLiteral(R"(
               INSERT INTO note_tags(note_id, tag_id, created_time)
               SELECT id, 1 + id % 32, created_time FROM notes
               UNION ALL
               SELECT id, 33 + (id / 32) % 32, created_time FROM notes)"))
           && db.commit();
}

bool hasVisibleTitle(QQuickItem* item, const QString& title)
{
    if (!item || !item->isVisible())
        return false;
    if (item->property("text").toString() == title && item->width() > 0 && item->height() > 0)
        return true;
    for (auto* child : item->childItems())
        if (hasVisibleTitle(child, title))
            return true;
    return false;
}

double elapsedMs(const QElapsedTimer& timer)
{
    return timer.nsecsElapsed() / 1e6;
}

QJsonObject samples(QList<double> times)
{
    QJsonArray raw;
    for (double t : times)
        raw.append(t);
    std::sort(times.begin(), times.end());
    const auto n = times.size();
    QJsonObject result{{"ms", raw}, {"median_ms", (times.at(n / 2) + times.at((n - 1) / 2)) / 2}};
    if (n >= 20)
        result.insert("p95_ms", times.at((95 * n + 99) / 100 - 1));
    return result;
}

bool measureList(NoteManager& manager, int count, int rounds, NoteBrowser* browser, QJsonObject& output)
{
    QList<double> queryTimes, modelTimes, frameTimes;
    for (int i = 0; i <= rounds; ++i)
    {
        NoteListModel model;
        if (browser)
        {
            browser->setModel(&model, false);
            QApplication::processEvents();
        }

        QElapsedTimer timer;
        timer.start();
        double queryMs;
        {
            const auto items = manager.noteListItems();
            queryMs = elapsedMs(timer);
            model.setItems(items);
        }
        const double modelMs = elapsedMs(timer);
        if (browser)
        {
            // A captured software frame, not a physical monitor presentation.
            QApplication::processEvents();
            const QImage frame = browser->grabFramebuffer();
            const double frameMs = elapsedMs(timer);
            if (frame.isNull() || !hasVisibleTitle(browser->rootObject(), QStringLiteral("Project note 1")))
            {
                qCritical() << "Missing first rendered QML row";
                return false;
            }
            browser->setModel(nullptr, false);
            if (i > 0)
                frameTimes.append(frameMs);
        }

        if (model.rowCount() != count)
            return false;
        for (const int row : {0, count / 2, count - 1})
        {
            const auto index = model.index(row, 0);
            if (index.data(Qt::UserRole).toInt() != row + 1 ||
                index.data(NoteListModel::TitleRole).toString() != QStringLiteral("Project note %1").arg(row + 1) ||
                index.data(NoteListModel::DetailRole).toString().count(QStringLiteral("Topic ")) != 2)
                return false;
        }
        if (i > 0)
        {
            queryTimes.append(queryMs);
            modelTimes.append(modelMs);
        }
    }
    output.insert("query_and_assemble", samples(queryTimes));
    output.insert("through_model_fill", samples(modelTimes));
    if (browser)
        output.insert("through_qml_frame_capture", samples(frameTimes));
    return true;
}

bool measureSearch(SearchEngine& search, int count, QJsonObject& output)
{
    QList<double> times;
    for (int i = 0; i <= 30; ++i)
    {
        const auto keyword = QStringLiteral("needle%1").arg(i, 4, 10, QLatin1Char('0'));
        QFutureWatcher<QVector<SearchResult>> watcher;
        QEventLoop loop;
        QObject::connect(&watcher, &QFutureWatcherBase::finished, &loop, &QEventLoop::quit);
        QElapsedTimer timer;
        timer.start();
        watcher.setFuture(search.combinedSearchAsync(keyword, {}));
        loop.exec();
        const auto results = watcher.result();
        const double ms = elapsedMs(timer);
        QSet<qint64> ids;
        for (const auto& match : results)
        {
            if (match.noteId % 1000 != i || !match.snippet.contains(keyword))
                return false;
            ids.insert(match.noteId);
        }
        if (results.size() != count / 1000 || ids.size() != results.size())
            return false;
        if (i > 0)
            times.append(ms);
    }
    output.insert("fts5_hits_per_query", count / 1000);
    output.insert("fts5_async_through_result", samples(times));
    return true;
}
} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QUICK_BACKEND", "software");
    qputenv("QML_DISABLE_DISK_CACHE", "1");
    Q_INIT_RESOURCE(mybase_workspace);
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("MyBaseListProbe"));
    app.setOrganizationName(QStringLiteral("MyBaseBenchmarks"));
    auto args = app.arguments();
    const bool modelOnly = args.removeAll(QStringLiteral("--model-only")) > 0;
    const int count = args.value(1, QStringLiteral("100000")).toInt();
    const int rounds = args.value(2, QStringLiteral("5")).toInt();
    if (count < 1000 || count > 1000000 || count % 1000 != 0 || rounds < 1 || rounds > 100 || args.size() > 3)
    {
        qCritical() << "Usage: list_probe [notes (multiple of 1000)] [rounds] [--model-only]";
        return 1;
    }

    QTemporaryDir dir;
    if (!dir.isValid())
        return 2;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    DatabaseManager db(QStringLiteral("list_probe"));
    if (!db.initialize(dir.filePath(QStringLiteral("notes.db"))) || !seed(db.connection(), count))
        return 3;
    NoteManager manager(db.noteRepository(), &db.noteTagRepository());
    SearchEngine search(db.searchRepository());
    QQmlEngine engine;
    std::unique_ptr<NoteBrowser> browser;
    if (!modelOnly)
    {
        browser = std::make_unique<NoteBrowser>(&engine);
        if (browser->status() != QQuickWidget::Ready)
            return 4;
        browser->resize(320, 640);
        browser->show();
        QApplication::processEvents();
    }
    QJsonObject result{{"qt", qVersion()}, {"notes", count}, {"tags", 64}, {"tags_per_note", 2},
                       {"warmups_per_scenario", 1}, {"list_rounds", rounds}, {"search_rounds", 30},
                       {"render", modelOnly ? "none" : "offscreen software 320x640"}};
    {
        QSqlQuery stats(db.connection());
        if (!stats.exec(QStringLiteral("SELECT count(*), min(length(content)), max(length(content)), "
                                       "sqlite_version() FROM notes")) ||
            !stats.next() || stats.value(0).toInt() != count)
            return 3;
        result.insert("min_body_chars", stats.value(1).toInt());
        result.insert("max_body_chars", stats.value(2).toInt());
        result.insert("sqlite", stats.value(3).toString());
    }
    if (!measureList(manager, count, rounds, browser.get(), result))
    {
        qCritical() << "List validation failed";
        return 5;
    }
    if (!measureSearch(search, count, result))
    {
        qCritical() << "FTS5 validation failed";
        return 6;
    }
    result.insert("validated", true);
    QTextStream(stdout) << QJsonDocument(result).toJson(QJsonDocument::Compact) << Qt::endl;
    return 0;
}
