#include "applicationcontext.h"

#include <QDebug>

ApplicationContext::ApplicationContext(const QString& databasePath)
    : databasePath_(databasePath),
      database_(),
      noteManager_(database_.noteRepository(), &database_.noteTagRepository()),
      tagManager_(database_.tagRepository(), database_.noteTagRepository()),
      searchEngine_(database_.searchRepository()),
      templateService_(database_.templateRepository()),
      bookmarkService_(database_.bookmarkRepository()),
      revisionService_(database_.revisionRepository()),
      collaboration_(databasePath + QStringLiteral(".collaboration-queue"))
{
}

bool ApplicationContext::initialize()
{
    if (initialized_)
    {
        return true;
    }

    if (!database_.initialize(databasePath_))
    {
        return false;
    }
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
    return true;
}
