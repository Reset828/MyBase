#ifndef APPLICATIONCONTEXT_H
#define APPLICATIONCONTEXT_H

#include <QString>
#include <memory>

#include "appsettings.h"
#include "databasemanager.h"
#include "notemanager.h"
#include "searchengine.h"
#include "tagmanager.h"
#include "vaultmanager.h"
#include "templateservice.h"
#include "bookmarkservice.h"
#include "revisionservice.h"
#include "workorderservice.h"
#include "aiwritingservice.h"
#include "collaboration/collaboration_client.h"

class IWorkDeskReader;

class ApplicationContext final
{
public:
    explicit ApplicationContext(const QString& localPath);

    bool initializeMySql(const MySqlSettings& settings, QString& error);
    bool initialize(); // Legacy test target only.

    DatabaseManager& database()
    {
        return database_;
    }
    AppSettings& settings()
    {
        return settings_;
    }
    NoteManager& notes()
    {
        return noteManager_;
    }
    TagManager& tags()
    {
        return *tagManager_;
    }
    SearchEngine& search()
    {
        return searchEngine_;
    }
    VaultManager& vault()
    {
        return vaultManager_;
    }
    TemplateService& templates()
    {
        return templateService_;
    }
    BookmarkService& bookmarks()
    {
        return bookmarkService_;
    }
    RevisionService& revisions()
    {
        return revisionService_;
    }
    WorkOrderService& workOrders()
    {
        return workOrderService_;
    }
    std::shared_ptr<const IWorkDeskReader> workDeskReader() const
    {
        return workDeskReader_;
    }
    AiWritingService& ai()
    {
        return ai_;
    }
    CollaborationClient& collaboration()
    {
        return *collaboration_;
    }

private:
    void initializeServices(const QString& queuePath);

    QString localPath_;
    DatabaseManager database_;
    AppSettings settings_;
    NoteManager noteManager_;
    std::unique_ptr<TagManager> tagManager_;
    SearchEngine searchEngine_;
    VaultManager vaultManager_;
    TemplateService templateService_;
    BookmarkService bookmarkService_;
    RevisionService revisionService_;
    WorkOrderService workOrderService_;
    std::shared_ptr<const IWorkDeskReader> workDeskReader_;
    AiWritingService ai_;
    std::unique_ptr<CollaborationClient> collaboration_;
    bool initialized_ = false;
};

#endif // APPLICATIONCONTEXT_H
