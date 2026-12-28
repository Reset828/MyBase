#include "collaboration_client.h"
#include "collaboration_server.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSettings>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>

#include <algorithm>
#include <array>
#include <memory>

namespace
{
constexpr int clientCount = 3;
constexpr int rounds = 20;

template<typename Predicate>
bool awaitCondition(Predicate ready, int timeoutMs = 5000)
{
    if (ready())
        return true;
    QEventLoop loop;
    QTimer poll;
    poll.setTimerType(Qt::PreciseTimer);
    QObject::connect(&poll, &QTimer::timeout, &loop, [&] {
        if (ready())
            loop.quit();
    });
    QTimer::singleShot(timeoutMs, &loop, &QEventLoop::quit);
    poll.start(2);
    loop.exec();
    return ready();
}

// Check the actual persisted client queues, including the presence of all three files.
bool checkQueues(const QDir& directory, bool expectEmpty)
{
    const QStringList files = directory.entryList({QStringLiteral("client-*.json")}, QDir::Files);
    if (files.size() != clientCount)
        return false;
    for (const QString& filename : files)
    {
        QFile file(directory.filePath(filename));
        if (!file.open(QIODevice::ReadOnly))
            return false;
        const auto queue = QJsonDocument::fromJson(file.readAll());
        if (!queue.isArray() || queue.array().isEmpty() != expectEmpty)
            return false;
    }
    return true;
}

bool snapshotMatches(const QString& path, const QString& room, const QString& expected)
{
    const QString connection = QStringLiteral("probe-snapshot");
    QByteArray snapshot;
    {
        auto db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connection);
        db.setConnectOptions(QStringLiteral("QSQLITE_OPEN_READONLY"));
        db.setDatabaseName(path);
        if (db.open())
        {
            QSqlQuery query(db);
            query.prepare(QStringLiteral("SELECT snapshot FROM collaboration_rooms WHERE room_id=?"));
            query.addBindValue(room);
            if (query.exec() && query.next())
                snapshot = query.value(0).toByteArray();
        }
    }
    QSqlDatabase::removeDatabase(connection);
    AutomergeDocument doc;
    return doc.load(snapshot) && doc.text() == expected;
}
} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QTemporaryDir temp;
    if (!temp.isValid())
        return 2;
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, temp.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, temp.path());
    const QDir directory(temp.path());
    const QString path = temp.filePath(QStringLiteral("server.db"));
    const QString room = QStringLiteral("probe-room");
    const QString seed = QStringLiteral("# \u7b14\u8bb0 \U0001F4DA\n");
    QJsonArray timings;
    QJsonObject result{{"clients", clientCount}, {"requested_rounds", rounds}};
    QString error;
    const auto finish = [&](const QString& stage) {
        result.insert("completed_rounds", timings.size());
        result.insert("convergence_ms", timings);
        result.insert("status", stage);
        if (!error.isEmpty())
            result.insert("error", error);
        QTextStream(stdout) << QJsonDocument(result).toJson(QJsonDocument::Compact) << Qt::endl;
        return stage == QStringLiteral("passed") ? 0 : 1;
    };

    std::unique_ptr<CollaborationServer> server;
    const auto listen = [&](quint16 port) {
        server = std::make_unique<CollaborationServer>(path);
        QObject::connect(server.get(), &CollaborationServer::errorOccurred, &app,
                         [&](const QString& message) { error = message; });
        return server->listen(QHostAddress::LocalHost, port, &error);
    };
    if (!listen(0))
        return finish("listen_failed");
    const quint16 port = server->serverPort();
    const QUrl url(QStringLiteral("ws://127.0.0.1:%1").arg(port));
    const QString invite = server->createInvite(room, CollaborationServer::Role::Editor,
                                                QDateTime::currentMSecsSinceEpoch() + 120000, &error);
    if (invite.isEmpty())
        return finish("invite_failed");

    std::array<QString, clientCount> texts;
    std::array<std::unique_ptr<CollaborationClient>, clientCount> clients;
    for (int i = 0; i < clientCount; ++i)
    {
        const QString name = QStringLiteral("client-%1").arg(i);
        clients[i] = std::make_unique<CollaborationClient>(temp.filePath(name));
        QObject::connect(clients[i].get(), &CollaborationClient::markdownChanged, &app,
                         [&, i](const QString& value) { texts[i] = value; });
        QObject::connect(clients[i].get(), &CollaborationClient::statusMessage, &app,
                         [](const QString& value) { QTextStream(stderr) << value << Qt::endl; });
        if (!clients[i]->join(url, room, invite, name, seed, false, true, &error))
            return finish("join_failed");
    }
    const auto allConnected = [&](bool state) {
        return std::all_of(clients.begin(), clients.end(),
                           [=](const auto& client) { return client->isConnected() == state; });
    };
    const auto drained = [&] { return checkQueues(directory, true); };
    if (!awaitCondition([&] { return allConnected(true) && drained()
                                     && std::all_of(texts.begin(), texts.end(),
                                                    [&](const QString& text) { return text == seed; }); }))
        return finish("initial_sync_failed");

    QString previous = seed;
    const auto marker = [](int round, int client) { return QChar(0x4e00 + round * clientCount + client); };
    // Submit concurrent edits to the same position before processing any network events.
    const auto submit = [&](int round) {
        for (int i = 0; i < clientCount; ++i)
            if (!clients[i]->setLocalMarkdown(previous + marker(round, i), &error))
                return false;
        return true;
    };
    const auto converged = [&](int round) {
        if (!allConnected(true) || !texts[0].startsWith(previous)
            || texts[0].size() != previous.size() + clientCount)
            return false;
        for (int i = 0; i < clientCount; ++i)
            if (texts[i] != texts[0] || texts[0].count(marker(round, i)) != 1)
                return false;
        return true;
    };
    QElapsedTimer timer;
    for (int round = 0; round < rounds; ++round)
    {
        timer.start();
        if (!submit(round) || !awaitCondition([&] { return converged(round); }))
            return finish("online_merge_failed");
        timings.append(timer.nsecsElapsed() / 1e6);
        if (!awaitCondition(drained) || !converged(round) || !error.isEmpty())
            return finish("online_ack_failed");
        previous = texts[0];
    }

    server.reset();
    if (!awaitCondition([&] { return allConnected(false); }) || !snapshotMatches(path, room, previous))
        return finish("disconnect_or_snapshot_failed");
    result.insert("snapshot_before_restart", true);
    if (!submit(rounds) || !awaitCondition([&] { return checkQueues(directory, false); }, 800))
        return finish("offline_queue_failed");
    result.insert("offline_queued_clients", clientCount);
    timer.start();
    if (!listen(port) || !awaitCondition([&] { return converged(rounds); }, 10000))
        return finish("restart_merge_failed");
    result.insert("restart_to_convergence_ms", timer.nsecsElapsed() / 1e6);
    if (!awaitCondition(drained) || !converged(rounds) || !error.isEmpty())
        return finish("restart_ack_failed");
    server.reset();
    if (!snapshotMatches(path, room, texts[0]))
        return finish("final_snapshot_failed");
    result.insert("snapshot_after_restart", true);
    result.insert("confirmed_edits", clientCount * (rounds + 1));
    return finish("passed");
}
