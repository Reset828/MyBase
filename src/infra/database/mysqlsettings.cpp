#include "mysqlsettings.h"

#include <QSqlDatabase>
#include <QSqlDriver>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

namespace
{
bool checkWorkspace(QSqlDatabase& db, const MySqlSettings& settings,
                    QString& id, int& tokenSize, QString& error)
{
    QSqlQuery query(db);
    if (settings.requireTls &&
        (!query.exec(QStringLiteral("SHOW SESSION STATUS LIKE 'Ssl_cipher'")) ||
         !query.next() || query.value(1).toString().trimmed().isEmpty()))
    {
        error = QStringLiteral("未能确认 TLS 加密，请检查服务器和驱动的安全连接设置。");
        return false;
    }
    query.finish();
    if (!db.driver()->hasFeature(QSqlDriver::Transactions))
    {
        error = QStringLiteral("此数据源不支持事务，无法安全地保存工单。");
        return false;
    }
    if (settings.driver == QStringLiteral("QMYSQL") && !query.exec(QStringLiteral("SET NAMES utf8mb4")))
    {
        error = QStringLiteral("无法设置 MySQL 的 UTF-8 字符集。");
        return false;
    }
    if (!query.exec(QStringLiteral(
            "SELECT version, workspace_id, indexed_token_size, @@GLOBAL.ngram_token_size, CURRENT_USER() "
            "FROM mybase_schema WHERE id = 1")) || !query.next())
    {
        error = QStringLiteral("无法读取团队工作区，请检查数据库名、初始化脚本及账号的查询权限。");
        return false;
    }
    const QUuid uuid(query.value(1).toString());
    if (query.value(0).toInt() != 1 || uuid.isNull())
    {
        error = QStringLiteral("工作区标识或数据库版本与当前客户端不兼容。");
        return false;
    }
    id = uuid.toString(QUuid::WithoutBraces);
    const QString account = query.value(4).toString();
    if (account.left(account.lastIndexOf(QLatin1Char('@'))) != settings.user)
    {
        error = QStringLiteral("实际认证账号与登录名不一致，请检查数据源是否使用了其他账号。");
        return false;
    }
    const int indexed = query.value(2).toInt();
    tokenSize = indexed == query.value(3).toInt() && indexed >= 1 && indexed <= 10 ? indexed : 0;
    if (!settings.workspaceId.isEmpty() &&
        id != settings.workspaceId)
    {
        error = QStringLiteral("工作区已变更，请重新登录。");
        return false;
    }
    return true;
}
} // namespace

bool MySqlSettings::open(QSqlDatabase& db, const QString& connectionName, QString& error,
                         QString* openedId, int* tokenSize) const
{
    error.clear();
    const bool native = driver == QStringLiteral("QMYSQL");
    if ((!native && driver != QStringLiteral("QODBC")) || !QSqlDatabase::isDriverAvailable(driver))
    {
        error = QStringLiteral("没有可用的 Qt MySQL 或 ODBC 驱动，请检查 Qt SQL 插件及其依赖。");
        return false;
    }
    if (connectionName.isEmpty() || QSqlDatabase::contains(connectionName))
    {
        error = QStringLiteral("数据库连接名称无效或正在使用。");
        return false;
    }
    if (user.trimmed().isEmpty() || password.isEmpty() ||
        (native && (host.trimmed().isEmpty() || database.trimmed().isEmpty() || port < 1 || port > 65535)))
    {
        error = QStringLiteral("请检查服务器地址、端口、数据库名和登录凭据。");
        return false;
    }
    // Qt 5's ODBC driver appends credentials to the DSN. Never accept extra attributes.
    if (!native && (dsn.trimmed().isEmpty() || dsn.contains(QLatin1Char('=')) ||
                    dsn.contains(QStringLiteral(".dsn"), Qt::CaseInsensitive) ||
                    dsn.contains(QLatin1Char(';')) || user.contains(QLatin1Char(';')) ||
                    password.contains(QLatin1Char(';'))))
    {
        error = QStringLiteral("请使用纯 DSN 名称。ODBC 凭据包含分号时请改用原生驱动。");
        return false;
    }

    db = QSqlDatabase::addDatabase(driver, connectionName);
    if (native)
    {
        db.setHostName(host);
        db.setPort(port);
        db.setDatabaseName(database);
        db.setConnectOptions(QStringLiteral("MYSQL_OPT_CONNECT_TIMEOUT=5;MYSQL_OPT_READ_TIMEOUT=15;"
                                            "MYSQL_OPT_WRITE_TIMEOUT=15;CLIENT_FOUND_ROWS"));
    }
    else
    {
        db.setDatabaseName(dsn);
        db.setConnectOptions(QStringLiteral("SQL_ATTR_LOGIN_TIMEOUT=5"));
    }
    // Keep driver diagnostics away from the UI and logs. They may include DSN credentials.
    QString id;
    int size = 0;
    if (!db.open(user, password))
        error = QStringLiteral("无法连接 MySQL，请核对服务地址、账号密码、驱动及 TLS 设置。");
    else if (checkWorkspace(db, *this, id, size, error))
    {
        if (openedId)
            *openedId = id;
        if (tokenSize)
            *tokenSize = size;
        return true;
    }
    db.close();
    db = QSqlDatabase();
    QSqlDatabase::removeDatabase(connectionName);
    return false;
}
