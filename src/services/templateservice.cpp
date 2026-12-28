#include "templateservice.h"

#include "templaterepository.h"

#include <QDebug>
#include <QRegularExpression>

QString TemplateService::applyVariables(const QString& content, const QMap<QString, QString>& values)
{
    QString result = content;
    for (auto it = values.cbegin(); it != values.cend(); ++it)
    {
        result.replace(QStringLiteral("{{%1}}").arg(it.key()), it.value());
    }
    return result;
}

QVector<TemplateService::TemplateVariable> TemplateService::variableSpecs(const NoteTemplate& item)
{
    QVector<TemplateVariable> specs;
    for (auto variable = item.variables.begin(); variable != item.variables.end(); ++variable)
    {
        const QJsonObject definition = variable.value().toObject();
        specs.append({variable.key(),
                      definition.value(QStringLiteral("default")).toString(),
                      definition.value(QStringLiteral("required")).toBool()});
    }
    return specs;
}

TemplateService::TemplateService(ITemplateRepository& repository) : repository_(repository)
{
}

QVector<NoteTemplate> TemplateService::templates() const
{
    return repository_.templates();
}

NoteTemplate TemplateService::templateById(qint64 templateId) const
{
    for (const NoteTemplate& item : templates())
        if (item.id == templateId)
            return item;
    return {};
}

bool TemplateService::validateTemplate(const NoteTemplate& item, QString* error) const
{
    if (item.name.trimmed().isEmpty() || item.content.isNull())
    {
        if (error)
            *error = QStringLiteral("模板名称和正文不能为空");
        return false;
    }
    const QRegularExpression validName(QStringLiteral("^[A-Za-z0-9_.-]+$"));
    QSet<QString> seen;
    for (auto variable = item.variables.begin(); variable != item.variables.end(); ++variable)
    {
        if (!validName.match(variable.key()).hasMatch() || seen.contains(variable.key()))
        {
            if (error)
                *error = QStringLiteral("模板变量无效：变量名必须唯一且仅包含字母、数字、下划线、点或连字符。");
            return false;
        }
        seen.insert(variable.key());
        const QJsonObject definition = variable.value().toObject();
        if (definition.value(QStringLiteral("required")).toBool() &&
            definition.value(QStringLiteral("default")).toString().trimmed().isEmpty())
        {
            // 必填变量允许空默认值，由收集流程在应用时强制校验。
            continue;
        }
    }
    return true;
}

bool TemplateService::saveTemplate(const QString& name, const QString& content, QString* error)
{
    NoteTemplate item;
    item.name = name;
    item.content = content;
    return saveTemplate(item, error);
}

bool TemplateService::saveTemplate(const NoteTemplate& item, QString* error)
{
    if (!validateTemplate(item, error))
        return false;
    return repository_.saveTemplate(item, error);
}

bool TemplateService::duplicateTemplate(qint64 templateId, const QString& newName, QString* error)
{
    NoteTemplate item = templateById(templateId);
    if (item.id <= 0)
    {
        if (error)
            *error = QStringLiteral("模板不存在");
        return false;
    }
    item.id = -1;
    item.name = newName;
    return saveTemplate(item, error);
}

bool TemplateService::removeTemplate(qint64 templateId)
{
    return repository_.removeTemplate(templateId);
}

bool TemplateService::importTemplate(const QJsonObject& json, QString* error)
{
    if (json.value(QStringLiteral("format")).toString() != QStringLiteral("mybase-template-v1") ||
        !json.value(QStringLiteral("name")).isString() || !json.value(QStringLiteral("content")).isString())
    {
        if (error)
            *error = QStringLiteral("模板文件格式无效");
        return false;
    }
    NoteTemplate item;
    item.name = json.value(QStringLiteral("name")).toString();
    item.content = json.value(QStringLiteral("content")).toString();
    item.description = json.value(QStringLiteral("description")).toString();
    item.category = json.value(QStringLiteral("category")).toString();
    item.variables = json.value(QStringLiteral("variables")).toObject();
    return saveTemplate(item, error);
}

QJsonObject TemplateService::exportTemplate(qint64 templateId) const
{
    const NoteTemplate item = templateById(templateId);
    if (item.id <= 0)
        return {};
    return {{QStringLiteral("format"), QStringLiteral("mybase-template-v1")},
            {QStringLiteral("name"), item.name},
            {QStringLiteral("content"), item.content},
            {QStringLiteral("description"), item.description},
            {QStringLiteral("category"), item.category},
            {QStringLiteral("variables"), item.variables}};
}

QVector<NoteTemplate> TemplateService::builtInTemplates()
{
    const QString inspection = QStringLiteral("设备巡检记录");
    const QString maintenance = QStringLiteral("预防性保养记录");
    const QMap<QString, QString> definitions = {
        {inspection, QStringLiteral("# {{title}}\n\n- 巡检日期：{{date}}\n- 班次及巡检人：\n- 区域及设备编号：\n\n"
                                    "## 巡检结果\n\n| 检查项 | 实测值及单位 | 参考范围 | 判定 |\n"
                                    "| --- | --- | --- | --- |\n|  |  |  |  |\n\n"
                                    "## 异常跟进\n\n- 发现时间及现场现象：\n- 关联工单号：\n- 下一班需复查的项目：\n")},
        {maintenance, QStringLiteral("# {{title}}\n\n- 保养日期：{{date}}\n- 设备编号：\n- 执行人：\n\n"
                                     "## 保养项目\n\n- 计划项目及完成情况：\n- 更换件名称、规格及数量：\n\n"
                                     "## 验收与跟进\n\n- 验收依据及结果：\n- 遗留问题及关联工单号：\n- 下次保养日期：\n")},
        {QStringLiteral("会议纪要"), QStringLiteral("# {{title}}\n\n- 日期：{{date}}\n- 参与人：{{attendees}}\n\n## 议题\n\n## 讨论记录\n\n## 决议与行动项\n")},
        {QStringLiteral("技术设计"), QStringLiteral("# {{title}}\n\n## 背景与目标\n\n## 需求与约束\n\n## 总体设计\n\n## 数据与接口\n\n## 安全与隐私\n\n## 测试方案\n\n## 风险与回滚\n")},
        {QStringLiteral("读书笔记"), QStringLiteral("# {{title}}\n\n- 作者：{{author}}\n- 阅读日期：{{date}}\n\n## 内容概要\n\n## 核心观点\n\n## 摘录\n\n## 思考与行动\n")},
        {QStringLiteral("周报"), QStringLiteral("# 周报 - {{date}}\n\n## 本周完成\n\n## 进行中\n\n## 下周计划\n\n## 风险与协助\n")},
        {QStringLiteral("项目计划"), QStringLiteral("# {{title}}\n\n- 负责人：{{owner}}\n- 日期：{{date}}\n\n## 背景与目标\n\n## 范围\n\n## 里程碑\n\n## 资源与依赖\n\n## 风险\n\n## 验收标准\n")}};

    QVector<NoteTemplate> items;
    for (auto it = definitions.cbegin(); it != definitions.cend(); ++it)
    {
        QJsonObject variables;
        QRegularExpressionMatchIterator matches =
            QRegularExpression(QStringLiteral("\\{\\{([A-Za-z0-9_]+)\\}\\}")).globalMatch(it.value());
        while (matches.hasNext())
        {
            const QString key = matches.next().captured(1);
            variables.insert(key, QJsonObject{{QStringLiteral("default"), QString()},
                                              {QStringLiteral("required"), key == QStringLiteral("title")}});
        }
        NoteTemplate item;
        item.name = it.key();
        item.content = it.value();
        item.builtIn = true;
        item.description = QStringLiteral("内置写作模板");
        item.category = it.key() == inspection || it.key() == maintenance ? QStringLiteral("设备运维")
                        : it.key() == QStringLiteral("周报") ? QStringLiteral("汇报")
                        : it.key() == QStringLiteral("读书笔记") ? QStringLiteral("阅读")
                        : it.key() == QStringLiteral("会议纪要")   ? QStringLiteral("会议")
                                                                  : QStringLiteral("写作");
        item.variables = variables;
        items.append(item);
    }
    return items;
}

void TemplateService::seedBuiltInTemplates()
{
    for (const NoteTemplate& item : builtInTemplates())
    {
        if (!repository_.upsertBuiltIn(item))
        {
            qWarning() << "Could not seed built-in template" << item.name;
        }
    }
}
