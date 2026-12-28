#include "applicationcontext.h"
#include "mysqlworkdeskreader.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QDir>

ApplicationContext::ApplicationContext(const QString& localPath)
    : localPath_(localPath),
      database_(),
      noteManager_(database_.noteRepository(), &database_.noteTagRepository()),
      searchEngine_(database_.searchRepository()),
      templateService_(database_.templateRepository()),
      bookmarkService_(database_.bookmarkRepository()),
      revisionService_(database_.revisionRepository()),
      workOrderService_(database_.workOrderRepository())
{
}

bool ApplicationContext::initializeMySql(const MySqlSettings& settings, QString& error)
{
    if (!database_.initializeMySql(settings, error))
        return false;
    workOrderService_.setOperatorName(settings.user);
    auto deskSettings = settings;
    deskSettings.workspaceId = database_.workspaceId();
    workDeskReader_ = std::make_shared<MySqlWorkDeskReader>(deskSettings);

    // Numeric note IDs can coincide across databases. Separate local recovery state by
    // server-assigned workspace UUID and login, without including credentials in paths.
    const QString account = QString::fromLatin1(
        QCryptographicHash::hash(settings.user.toUtf8(), QCryptographicHash::Sha256).toHex());
    const QString scope = QStringLiteral("teams/%1/%2").arg(database_.workspaceId(), account);
    settings_.qSettings().beginGroup(scope);
    const QDir directory(QDir(localPath_).filePath(scope));
    if (!directory.mkpath(QStringLiteral(".")))
        qWarning() << "Cannot create the offline collaboration queue directory";
    initializeServices(directory.filePath(QStringLiteral("collaboration-queue")));
    return true;
}

void ApplicationContext::initializeServices(const QString& queuePath)
{
    tagManager_ = std::make_unique<TagManager>(database_.tagRepository(), database_.noteTagRepository());
    collaboration_ = std::make_unique<CollaborationClient>(queuePath);
    templateService_.seedBuiltInTemplates();

    ai_.setEndpoint(settings_.aiEndpoint());
    ai_.setModel(settings_.aiModel());
    ai_.setStreamingEnabled(settings_.aiStreamingEnabled());
    ai_.setMaxContextChars(settings_.aiMaxContextChars());
    if (!vaultManager_.initialize())
    {
        qWarning() << "Vault settings could not be loaded; vault authentication is unavailable";
    }
    initialized_ = true;
}
