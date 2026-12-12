#ifndef MYBASE_TEMPLATE_REPOSITORY_H
#define MYBASE_TEMPLATE_REPOSITORY_H

#include <QString>
#include <QVector>
#include "notetemplate.h"

class ITemplateRepository
{
public:
    virtual ~ITemplateRepository() = default;

    virtual QVector<NoteTemplate> templates() const = 0;
    virtual bool saveTemplate(const NoteTemplate& item, QString* error = nullptr) = 0;
    virtual bool removeTemplate(qint64 templateId) = 0;
    virtual bool upsertBuiltIn(const NoteTemplate& item) = 0;
};

#endif // MYBASE_TEMPLATE_REPOSITORY_H
