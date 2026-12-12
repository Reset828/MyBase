#ifndef TEMPLATESERVICE_H
#define TEMPLATESERVICE_H

#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QVector>

class ITemplateRepository;
struct NoteTemplate;

// 模板业务规则：变量默认值与必填校验、内容替换、模板导入导出与内置模板播种。
class TemplateService final
{
public:
    struct TemplateVariable
    {
        QString key;
        QString defaultValue;
        bool required = false;
    };

    explicit TemplateService(ITemplateRepository& repository);

    static QString applyVariables(const QString& content, const QMap<QString, QString>& values);
    static QVector<TemplateVariable> variableSpecs(const NoteTemplate& item);

    QVector<NoteTemplate> templates() const;
    NoteTemplate templateById(qint64 templateId) const;
    bool saveTemplate(const QString& name, const QString& content, QString* error = nullptr);
    bool saveTemplate(const NoteTemplate& item, QString* error = nullptr);
    bool duplicateTemplate(qint64 templateId, const QString& newName, QString* error = nullptr);
    bool removeTemplate(qint64 templateId);
    bool importTemplate(const QJsonObject& json, QString* error = nullptr);
    QJsonObject exportTemplate(qint64 templateId) const;

    void seedBuiltInTemplates();

private:
    static QVector<NoteTemplate> builtInTemplates();
    bool validateTemplate(const NoteTemplate& item, QString* error) const;

    ITemplateRepository& repository_;
};

#endif // TEMPLATESERVICE_H
