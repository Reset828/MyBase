#ifndef MYBASE_MYSQLSETTINGS_H
#define MYBASE_MYSQLSETTINGS_H

#include <QString>

class QSqlDatabase;

// Both the main connection and per-thread search connections use this configuration.
struct MySqlSettings
{
    QString driver = QStringLiteral("QMYSQL");
    QString host;
    int port = 3306;
    QString database;
    QString dsn;
    QString user;
    QString password;
    bool requireTls = true;
    QString workspaceId;
    int indexedTokenSize = 0;

    bool open(QSqlDatabase& db, const QString& connectionName, QString& error,
              QString* openedId = nullptr, int* tokenSize = nullptr) const;
};

#endif
