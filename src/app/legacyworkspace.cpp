// The historical core suite uses a temporary SQLite file for each workspace.
#include "applicationcontext.h"
#include "searchengine.h"
#include "legacyftsquery.h"

bool ApplicationContext::initialize()
{
    if (initialized_)
        return true;
    if (!database_.initialize(localPath_))
        return false;
    initializeServices(localPath_ + QStringLiteral(".collaboration-queue"));
    return true;
}

QString SearchEngine::buildFTS5Query(const QString& keywords) const
{
    return legacyFtsQuery(keywords);
}
