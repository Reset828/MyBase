#include "templatecontroller.h"

#include "core/projectpaths.h"
#include "templateservice.h"
#include "notetemplate.h"
#include "notemanager.h"
#include "noteeditor.h"

#include <QCheckBox>
#include <QDate>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonObject>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSaveFile>
#include <QTableWidget>
#include <QTextBrowser>
#include <QTextEdit>
#include <algorithm>

TemplateController::TemplateController(TemplateService& service, NoteManager& notes, QWidget* dialogParent,
                                       CurrentEditorFn currentEditor, IsEncryptedOpenFn isEncryptedOpen,
                                       LoadNotesFn loadNotes, OpenNoteFn openNote,
                                       QObject* parent)
    : QObject(parent),
      service_(service),
      notes_(notes),
      dialogParent_(dialogParent),
      currentEditor_(std::move(currentEditor)),
      isEncryptedOpen_(std::move(isEncryptedOpen)),
      loadNotes_(std::move(loadNotes)),
      openNote_(std::move(openNote))
{
}

void TemplateController::attachMenu(QMenu* templatesMenu)
{
    QAction* applyTemplateAction = templatesMenu->addAction(QStringLiteral("插入模板…"));
    QAction* createTemplateAction = templatesMenu->addAction(QStringLiteral("保存当前内容为模板…"));
    QAction* manageTemplateAction = templatesMenu->addAction(QStringLiteral("管理自定义模板…"));
    QAction* importTemplateAction = templatesMenu->addAction(QStringLiteral("导入模板…"));
    QAction* exportTemplateAction = templatesMenu->addAction(QStringLiteral("导出模板…"));
    QAction* newFromTemplateAction = templatesMenu->addAction(QStringLiteral("从模板新建笔记…"));
    connect(applyTemplateAction, &QAction::triggered, this, &TemplateController::applyTemplate);
    connect(createTemplateAction, &QAction::triggered, this, &TemplateController::saveCurrentAsTemplate);
    connect(manageTemplateAction, &QAction::triggered, this, &TemplateController::manageTemplates);
    connect(importTemplateAction, &QAction::triggered, this, &TemplateController::importTemplate);
    connect(exportTemplateAction, &QAction::triggered, this, &TemplateController::exportTemplate);
    connect(newFromTemplateAction, &QAction::triggered, this, &TemplateController::createNoteFromTemplate);
}

QVector<NoteTemplate> TemplateController::templates() const
{
    return service_.templates();
}

std::optional<QMap<QString, QString>> TemplateController::collectVariableValues(
    const NoteTemplate& item, QMap<QString, QString> values)
{
    for (const auto& spec : TemplateService::variableSpecs(item))
    {
        if (values.contains(spec.key))
            continue;
        bool accepted = false;
        const QString value = QInputDialog::getText(dialogParent_, QStringLiteral("模板变量"),
            QStringLiteral("%1%2").arg(spec.key, spec.required ? QStringLiteral("（必填）") : QString()),
            QLineEdit::Normal, spec.defaultValue, &accepted);
        if (!accepted || (spec.required && value.trimmed().isEmpty()))
            return std::nullopt;
        values.insert(spec.key, value);
    }
    return values;
}

void TemplateController::applyTemplate()
{
    NoteEditor* editor = currentEditor_ ? currentEditor_() : nullptr;
    if (!editor || (isEncryptedOpen_ && isEncryptedOpen_(editor->currentNoteId())))
        return;
    const auto items = templates();
    QStringList labels;
    for (const auto& item : items)
        labels << item.name;
    bool ok = false;
    const QString name = QInputDialog::getItem(dialogParent_, QStringLiteral("模板"), QStringLiteral("选择模板"), labels, 0, false, &ok);
    if (!ok)
        return;
    const auto it = std::find_if(items.cbegin(), items.cend(),
                                 [&name](const NoteTemplate& item) { return item.name == name; });
    if (it == items.cend())
        return;
    QMap<QString, QString> values;
    values.insert(QStringLiteral("title"), notes_.getNote(editor->currentNoteId()).title);
    values.insert(QStringLiteral("date"), QDate::currentDate().toString(Qt::ISODate));
    const auto collected = collectVariableValues(*it, values);
    if (!collected)
        return;
    editor->setContent(TemplateService::applyVariables(it->content, *collected));
}

void TemplateController::createNoteFromTemplate()
{
    const auto items = templates();
    QStringList labels;
    for (const auto& item : items)
        labels << item.name;
    bool ok = false;
    const QString name = QInputDialog::getItem(dialogParent_, QStringLiteral("从模板新建"), QStringLiteral("选择模板"), labels, 0, false, &ok);
    if (!ok)
        return;
    const auto it = std::find_if(items.cbegin(), items.cend(),
                                 [&name](const NoteTemplate& item) { return item.name == name; });
    if (it == items.cend())
        return;
    const QString title = QInputDialog::getText(dialogParent_, QStringLiteral("新建笔记"), QStringLiteral("笔记标题"), QLineEdit::Normal, name, &ok);
    if (!ok || title.trimmed().isEmpty())
        return;
    QMap<QString, QString> values{{QStringLiteral("title"), title},
                                  {QStringLiteral("date"), QDate::currentDate().toString(Qt::ISODate)}};
    const auto collected = collectVariableValues(*it, values);
    if (!collected)
        return;
    const QString content = TemplateService::applyVariables(it->content, *collected);
    const qint64 id = notes_.createNote(title.trimmed(), content);
    if (id > 0 && loadNotes_)
        loadNotes_();
    if (id > 0 && openNote_)
        openNote_(id);
}

void TemplateController::saveCurrentAsTemplate()
{
    NoteEditor* editor = currentEditor_ ? currentEditor_() : nullptr;
    if (!editor || (isEncryptedOpen_ && isEncryptedOpen_(editor->currentNoteId())))
        return;
    bool ok = false;
    const QString name = QInputDialog::getText(dialogParent_, QStringLiteral("新建模板"), QStringLiteral("模板名称"), QLineEdit::Normal, QString(), &ok);
    if (!ok || name.trimmed().isEmpty())
        return;
    QString error;
    if (!service_.saveTemplate(name, editor->content(), &error))
        QMessageBox::warning(dialogParent_, QStringLiteral("模板保存失败"), error);
}

void TemplateController::manageTemplates()
{
    const auto items = templates();
    QStringList labels;
    for (const auto& item : items)
        if (!item.builtIn)
            labels << item.name;
    if (labels.isEmpty())
    {
        QMessageBox::information(dialogParent_, QStringLiteral("模板"), QStringLiteral("没有自定义模板"));
        return;
    }
    bool ok = false;
    const QString name = QInputDialog::getItem(dialogParent_, QStringLiteral("管理模板"), QStringLiteral("选择模板"), labels, 0, false, &ok);
    if (!ok)
        return;
    const auto it = std::find_if(items.cbegin(), items.cend(),
                                 [&name](const NoteTemplate& item) { return !item.builtIn && item.name == name; });
    if (it == items.cend())
        return;
    const QStringList operations{QStringLiteral("编辑"), QStringLiteral("复制"), QStringLiteral("删除")};
    const QString operation = QInputDialog::getItem(dialogParent_, QStringLiteral("管理模板"), QStringLiteral("操作"), operations, 0, false, &ok);
    if (!ok)
        return;
    if (operation == QStringLiteral("删除"))
    {
        if (QMessageBox::question(dialogParent_, QStringLiteral("删除模板"), QStringLiteral("确认删除“%1”？").arg(name)) == QMessageBox::Yes)
            service_.removeTemplate(it->id);
        return;
    }
    if (operation == QStringLiteral("复制"))
    {
        const QString copiedName = QInputDialog::getText(dialogParent_, QStringLiteral("复制模板"), QStringLiteral("新模板名称"), QLineEdit::Normal, name + QStringLiteral(" - 副本"), &ok);
        if (ok)
        {
            QString error;
            if (!service_.duplicateTemplate(it->id, copiedName, &error))
                QMessageBox::warning(dialogParent_, QStringLiteral("复制失败"), error);
        }
        return;
    }

    QDialog dialog(dialogParent_);
    dialog.setWindowTitle(QStringLiteral("编辑模板"));
    dialog.resize(700, 560);
    auto* layout = new QFormLayout(&dialog);
    auto* nameEdit = new QLineEdit(it->name, &dialog);
    auto* categoryEdit = new QLineEdit(it->category, &dialog);
    auto* descriptionEdit = new QLineEdit(it->description, &dialog);
    auto* contentEdit = new QTextEdit(&dialog);
    contentEdit->setPlainText(it->content);
    auto* variablesTable = new QTableWidget(&dialog);
    variablesTable->setColumnCount(3);
    variablesTable->setHorizontalHeaderLabels({QStringLiteral("变量名"), QStringLiteral("默认值"), QStringLiteral("必填")});
    variablesTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    const auto appendVariableRow = [variablesTable](const QString& key, const QString& defaultValue, bool required) {
        const int row = variablesTable->rowCount();
        variablesTable->insertRow(row);
        variablesTable->setItem(row, 0, new QTableWidgetItem(key));
        variablesTable->setItem(row, 1, new QTableWidgetItem(defaultValue));
        auto* requiredCheck = new QCheckBox(variablesTable);
        requiredCheck->setChecked(required);
        variablesTable->setCellWidget(row, 2, requiredCheck);
    };
    for (auto variable = it->variables.begin(); variable != it->variables.end(); ++variable) {
        const QJsonObject definition = variable.value().toObject();
        appendVariableRow(variable.key(), definition.value(QStringLiteral("default")).toString(),
                          definition.value(QStringLiteral("required")).toBool());
    }
    auto* addVariableButton = new QPushButton(QStringLiteral("添加变量"), &dialog);
    auto* removeVariableButton = new QPushButton(QStringLiteral("删除所选变量"), &dialog);
    auto* variableActions = new QWidget(&dialog);
    auto* variableActionsLayout = new QHBoxLayout(variableActions);
    variableActionsLayout->setContentsMargins(0, 0, 0, 0);
    variableActionsLayout->addWidget(addVariableButton);
    variableActionsLayout->addWidget(removeVariableButton);
    QObject::connect(addVariableButton, &QPushButton::clicked, &dialog, [appendVariableRow]() {
        appendVariableRow(QString(), QString(), false);
    });
    QObject::connect(removeVariableButton, &QPushButton::clicked, &dialog, [variablesTable]() {
        const int row = variablesTable->currentRow();
        if (row >= 0) variablesTable->removeRow(row);
    });
    layout->addRow(QStringLiteral("名称"), nameEdit);
    layout->addRow(QStringLiteral("分类"), categoryEdit);
    layout->addRow(QStringLiteral("描述"), descriptionEdit);
    layout->addRow(QStringLiteral("正文"), contentEdit);
    layout->addRow(QStringLiteral("模板变量（{{变量名}}）"), variablesTable);
    layout->addRow(QString(), variableActions);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, &dialog);
    layout->addRow(buttons);
    QObject::connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    QObject::connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    if (dialog.exec() != QDialog::Accepted)
        return;
    QJsonObject parsedVariables;
    QSet<QString> variableNames;
    for (int row = 0; row < variablesTable->rowCount(); ++row) {
        const QString key = variablesTable->item(row, 0) ? variablesTable->item(row, 0)->text().trimmed() : QString();
        const QString defaultValue = variablesTable->item(row, 1) ? variablesTable->item(row, 1)->text() : QString();
        const auto* requiredCheck = qobject_cast<QCheckBox*>(variablesTable->cellWidget(row, 2));
        if (key.isEmpty() || variableNames.contains(key) || key.contains(QRegularExpression(QStringLiteral("[^A-Za-z0-9_.-]")))) {
            QMessageBox::warning(dialogParent_, QStringLiteral("模板变量无效"), QStringLiteral("变量名必须唯一且仅包含字母、数字、下划线、点或连字符。"));
            return;
        }
        variableNames.insert(key);
        QJsonObject definition;
        definition.insert(QStringLiteral("default"), defaultValue);
        definition.insert(QStringLiteral("required"), requiredCheck && requiredCheck->isChecked());
        parsedVariables.insert(key, definition);
    }
    NoteTemplate updated = *it;
    updated.name = nameEdit->text().trimmed();
    updated.category = categoryEdit->text();
    updated.description = descriptionEdit->text();
    updated.content = contentEdit->toPlainText();
    updated.variables = parsedVariables;
    QString error;
    if (!service_.saveTemplate(updated, &error))
        QMessageBox::warning(dialogParent_, QStringLiteral("保存失败"), error);
}

void TemplateController::importTemplate()
{
    const QString path = QFileDialog::getOpenFileName(dialogParent_, QStringLiteral("导入模板"), QString(), QStringLiteral("笔记模板 (*.json)"));
    if (path.isEmpty())
        return;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        QMessageBox::warning(dialogParent_, QStringLiteral("导入失败"), file.errorString());
        return;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    QString error;
    if (parseError.error != QJsonParseError::NoError || !document.isObject() ||
        !service_.importTemplate(document.object(), &error))
        QMessageBox::warning(dialogParent_, QStringLiteral("导入失败"), error.isEmpty() ? parseError.errorString() : error);
}

void TemplateController::exportTemplate()
{
    const auto items = templates();
    QStringList labels;
    for (const auto& item : items)
        labels << item.name;
    bool ok = false;
    const QString name = QInputDialog::getItem(dialogParent_, QStringLiteral("导出模板"), QStringLiteral("选择模板"), labels, 0, false, &ok);
    if (!ok)
        return;
    const auto it = std::find_if(items.cbegin(), items.cend(),
                                 [&name](const NoteTemplate& item) { return item.name == name; });
    if (it == items.cend())
        return;
    const QString path = QFileDialog::getSaveFileName(dialogParent_, QStringLiteral("导出模板"),
                                                      ProjectPaths::suggestedExportPath(name + QStringLiteral(".json")),
                                                      QStringLiteral("JSON (*.json)"));
    if (path.isEmpty())
        return;
    if (QFileInfo::exists(path) &&
        QMessageBox::question(dialogParent_, QStringLiteral("覆盖"), QStringLiteral("文件已存在，覆盖？")) != QMessageBox::Yes)
        return;
    QSaveFile file(path);
    const QByteArray bytes = QJsonDocument(service_.exportTemplate(it->id)).toJson(QJsonDocument::Indented);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
    {
        const QString error = file.errorString();
        file.cancelWriting();
        QMessageBox::warning(dialogParent_, QStringLiteral("导出失败"), error);
    }
}
