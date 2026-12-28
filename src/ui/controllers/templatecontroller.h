#ifndef TEMPLATECONTROLLER_H
#define TEMPLATECONTROLLER_H

#include <QObject>
#include <QString>
#include <QMap>
#include <functional>
#include <optional>

class QMenu;
class NoteEditor;
class TemplateService;
class NoteManager;
struct NoteTemplate;

// 模板菜单交互：应用模板与从模板新建共用一套变量收集流程，其余动作覆盖保存、管理、导入导出。
class TemplateController final : public QObject
{
    Q_OBJECT
public:
    using CurrentEditorFn = std::function<NoteEditor*()>;
    using IsEncryptedOpenFn = std::function<bool(qint64)>;
    using LoadNotesFn = std::function<void()>;
    using OpenNoteFn = std::function<void(qint64)>;

    TemplateController(TemplateService& service, NoteManager& notes, QWidget* dialogParent,
                       CurrentEditorFn currentEditor, IsEncryptedOpenFn isEncryptedOpen,
                       LoadNotesFn loadNotes, OpenNoteFn openNote,
                       QObject* parent = nullptr);

    void attachMenu(QMenu* templatesMenu);

public slots:
    void createNoteFromTemplate();

private slots:
    void applyTemplate();
    void saveCurrentAsTemplate();
    void manageTemplates();
    void importTemplate();
    void exportTemplate();

private:
    std::optional<QMap<QString, QString>> collectVariableValues(const NoteTemplate& item,
                                                                QMap<QString, QString> values);
    QVector<NoteTemplate> templates() const;

    TemplateService& service_;
    NoteManager& notes_;
    QWidget* dialogParent_;
    CurrentEditorFn currentEditor_;
    IsEncryptedOpenFn isEncryptedOpen_;
    LoadNotesFn loadNotes_;
    OpenNoteFn openNote_;
};

#endif // TEMPLATECONTROLLER_H
