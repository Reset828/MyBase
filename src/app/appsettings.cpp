#include "appsettings.h"

#include <QDir>
#include <QRegularExpression>

#ifdef Q_OS_WIN
namespace
{
void importLegacySettings(QSettings& destination)
{
    // Only import known fields. Old builds could store unprotected draft content.
    const QRegularExpression allowed(QStringLiteral(
        "\\A(?:workspaceLogin/(?:driver|user|host|port|database|dsn)"
        "|vault/(?:passwordSalt|passwordHash|passwordVersion)"
        "|teams/[0-9a-f-]{36}/[0-9a-f]{64}/(?:geometry|windowState|splitterState"
        "|ai/(?:endpoint|model|models|streaming|maxContextChars)"
        "|session/(?:query|unclean|tagMatchMode|activeNote"
        "|selectedTags/(?:size|[0-9]+/id)"
        "|openNotes/(?:size|[0-9]+/(?:id|cursor|scroll|selectionStart|selectionEnd|mode))"
        "|pendingDrafts/(?:size|[0-9]+/(?:id|revision|contentProtected)))))\\z"));
    QSettings legacy(QSettings::NativeFormat, QSettings::UserScope,
                     QStringLiteral("MyBase"), QStringLiteral("MyBase"));
    legacy.setFallbacksEnabled(false);
    const QStringList keys = legacy.allKeys();
    for (const QString& key : keys)
    {
        if (!allowed.match(key).hasMatch() || destination.contains(key))
            continue;
        const auto value = legacy.value(key);
        if (key == QStringLiteral("workspaceLogin/dsn")
            && (value.toString().contains(QLatin1Char(';')) || value.toString().contains(QLatin1Char('='))))
            continue;
        if (key.endsWith(QStringLiteral("/ai/endpoint")))
        {
            const QUrl endpoint(value.toString());
            if (!endpoint.isValid() || !endpoint.userInfo().isEmpty() || endpoint.hasQuery() || endpoint.hasFragment())
                continue;
        }
        destination.setValue(key, value);
    }
}
} // namespace
#endif

bool AppSettings::configureStorage(const QString& clientDirectory, QString& error)
{
    const QDir directory(clientDirectory);
    if (!directory.mkpath(QStringLiteral("teams")))
    {
        error = QStringLiteral("无法创建客户端数据目录，请检查文件夹权限。\n%1")
                    .arg(QDir::toNativeSeparators(clientDirectory));
        return false;
    }

    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, clientDirectory);
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, directory.filePath(QStringLiteral("system")));
    QSettings settings;
    settings.setFallbacksEnabled(false);
    settings.sync();
    if (settings.status() == QSettings::NoError && settings.isWritable())
    {
        const QString marker = QStringLiteral("storage/initialized");
        if (!settings.contains(marker))
        {
#ifdef Q_OS_WIN
            importLegacySettings(settings);
#endif
            settings.setValue(marker, true);
            settings.sync();
        }
        if (settings.status() == QSettings::NoError)
            return true;
    }
    error = QStringLiteral("无法读写客户端配置，请检查文件格式和文件夹权限。\n%1")
                .arg(QDir::toNativeSeparators(settings.fileName()));
    return false;
}

AppSettings::AppSettings()
{
    settings_.setFallbacksEnabled(false);
}

QUrl AppSettings::aiEndpoint() const
{
    return QUrl(settings_.value(QStringLiteral("ai/endpoint")).toString());
}

void AppSettings::setAiEndpoint(const QUrl& endpoint)
{
    settings_.setValue(QStringLiteral("ai/endpoint"), endpoint.toString());
    settings_.sync();
}

QString AppSettings::aiModel() const
{
    return settings_.value(QStringLiteral("ai/model")).toString();
}

void AppSettings::setAiModel(const QString& model)
{
    settings_.setValue(QStringLiteral("ai/model"), model);
    settings_.sync();
}

QStringList AppSettings::aiModels() const
{
    return settings_.value(QStringLiteral("ai/models")).toStringList();
}

void AppSettings::setAiModels(const QStringList& models)
{
    settings_.setValue(QStringLiteral("ai/models"), models);
    settings_.sync();
}

bool AppSettings::aiStreamingEnabled() const
{
    return settings_.value(QStringLiteral("ai/streaming"), true).toBool();
}

void AppSettings::setAiStreamingEnabled(bool enabled)
{
    settings_.setValue(QStringLiteral("ai/streaming"), enabled);
    settings_.sync();
}

int AppSettings::aiMaxContextChars() const
{
    return settings_.value(QStringLiteral("ai/maxContextChars"), 32000).toInt();
}

void AppSettings::setAiMaxContextChars(int characters)
{
    settings_.setValue(QStringLiteral("ai/maxContextChars"), characters);
    settings_.sync();
}

void AppSettings::clearAiModelSelection()
{
    settings_.remove(QStringLiteral("ai/models"));
    settings_.remove(QStringLiteral("ai/model"));
    settings_.sync();
}

QByteArray AppSettings::windowGeometry() const
{
    return settings_.value(QStringLiteral("geometry")).toByteArray();
}

void AppSettings::setWindowGeometry(const QByteArray& geometry)
{
    settings_.setValue(QStringLiteral("geometry"), geometry);
}

QByteArray AppSettings::windowLayoutState() const
{
    return settings_.value(QStringLiteral("windowState")).toByteArray();
}

void AppSettings::setWindowLayoutState(const QByteArray& state)
{
    settings_.setValue(QStringLiteral("windowState"), state);
}

QByteArray AppSettings::splitterState() const
{
    return settings_.value(QStringLiteral("splitterState")).toByteArray();
}

void AppSettings::setSplitterState(const QByteArray& state)
{
    settings_.setValue(QStringLiteral("splitterState"), state);
    settings_.sync();
}
