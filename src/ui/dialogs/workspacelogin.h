#ifndef MYBASE_WORKSPACELOGIN_H
#define MYBASE_WORKSPACELOGIN_H

#include "mysqlsettings.h"

#include <QDialog>

class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QSettings;
class QSpinBox;
class QToolButton;

class WorkspaceLogin final : public QDialog
{
    Q_OBJECT

public:
    explicit WorkspaceLogin(QWidget* parent = nullptr);

    MySqlSettings settings() const;
    void showError(const QString& error);
    void rememberSelection() const;

private:
    bool buildConnectionPanel(const QSettings& saved);
    void updateFields();
    void updateWorkspaceName();
    bool connectionComplete() const;
    void accept() override;

    QLabel* workspace_;
    QToolButton* toggleSettings_;
    QWidget* connectionPanel_;
    QFormLayout* form_;
    QComboBox* driver_;
    QLineEdit* host_;
    QSpinBox* port_;
    QLineEdit* database_;
    QLineEdit* dsn_;
    QLineEdit* user_;
    QLineEdit* password_;
    QPushButton* revealPassword_;
    QLabel* error_;
};

#endif // MYBASE_WORKSPACELOGIN_H
