#include "appsettings.h"

AppSettings::AppSettings()
    : settings_(QStringLiteral("MyBase"), QStringLiteral("MyBase"))
{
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
