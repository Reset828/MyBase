#include "passworddialog.h"
#include <QHBoxLayout>

PasswordDialog::PasswordDialog(Mode mode, QWidget* parent)
    : QDialog(parent), mode_(mode), confirmMode_(mode == Encrypt), passwordEdit_(nullptr), confirmPasswordEdit_(nullptr), confirmLabel_(nullptr), okButton_(nullptr), toggleButton_(nullptr)
{
    setupUi();
}

QString PasswordDialog::getPassword() const
{
    return passwordEdit_->text();
}

void PasswordDialog::setConfirmMode(bool confirm)
{
    confirmMode_ = confirm;
    if (confirmLabel_)
    {
        confirmLabel_->setVisible(confirm);
    }
    if (confirmPasswordEdit_)
    {
        confirmPasswordEdit_->setVisible(confirm);
    }
    adjustSize();
}

void PasswordDialog::setupUi()
{
    setWindowTitle(mode_ == Encrypt ? QStringLiteral("加密笔记") : QStringLiteral("解密笔记"));
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);

    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setSpacing(15);
    mainLayout->setContentsMargins(20, 20, 20, 20);

    QLabel* titleLabel = new QLabel(mode_ == Encrypt ? QStringLiteral("请输入加密密码：") : QStringLiteral("请输入解密密码："), this);
    mainLayout->addWidget(titleLabel);

    QHBoxLayout* passwordLayout = new QHBoxLayout();
    passwordEdit_ = new QLineEdit(this);
    passwordEdit_->setEchoMode(QLineEdit::Password);
    passwordEdit_->setPlaceholderText(QStringLiteral("输入密码"));
    passwordEdit_->setMinimumWidth(250);
    passwordLayout->addWidget(passwordEdit_);

    toggleButton_ = new QPushButton(QStringLiteral("显示"), this);
    toggleButton_->setMinimumWidth(64);
    connect(toggleButton_, &QPushButton::clicked, this, &PasswordDialog::onTogglePasswordVisibility);
    passwordLayout->addWidget(toggleButton_);

    mainLayout->addLayout(passwordLayout);

    confirmLabel_ = new QLabel(QStringLiteral("请再次输入密码确认："), this);
    confirmLabel_->setVisible(confirmMode_);
    mainLayout->addWidget(confirmLabel_);

    confirmPasswordEdit_ = new QLineEdit(this);
    confirmPasswordEdit_->setEchoMode(QLineEdit::Password);
    confirmPasswordEdit_->setPlaceholderText(QStringLiteral("确认密码"));
    confirmPasswordEdit_->setMinimumWidth(250);
    confirmPasswordEdit_->setVisible(confirmMode_);
    mainLayout->addWidget(confirmPasswordEdit_);

    QHBoxLayout* buttonLayout = new QHBoxLayout();
    buttonLayout->addStretch();

    QPushButton* cancelButton = new QPushButton(QStringLiteral("取消"), this);
    cancelButton->setMinimumWidth(80);
    connect(cancelButton, &QPushButton::clicked, this, &QDialog::reject);
    buttonLayout->addWidget(cancelButton);

    okButton_ = new QPushButton(QStringLiteral("确定"), this);
    okButton_->setMinimumWidth(80);
    okButton_->setObjectName(QStringLiteral("primaryButton"));
    connect(okButton_, &QPushButton::clicked, this, &PasswordDialog::onOkClicked);
    buttonLayout->addWidget(okButton_);

    mainLayout->addLayout(buttonLayout);

    adjustSize();
}

void PasswordDialog::onOkClicked()
{
    QString password = passwordEdit_->text();

    if (password.isEmpty())
    {
        passwordEdit_->setFocus();
        return;
    }

    if (confirmMode_ && mode_ == Encrypt)
    {
        QString confirmPassword = confirmPasswordEdit_->text();
        if (password != confirmPassword)
        {
            confirmPasswordEdit_->setFocus();
            confirmPasswordEdit_->selectAll();
            return;
        }
    }

    accept();
}

void PasswordDialog::onTogglePasswordVisibility()
{
    if (passwordEdit_->echoMode() == QLineEdit::Password)
    {
        passwordEdit_->setEchoMode(QLineEdit::Normal);
        toggleButton_->setText(QStringLiteral("隐藏"));
    }
    else
    {
        passwordEdit_->setEchoMode(QLineEdit::Password);
        toggleButton_->setText(QStringLiteral("显示"));
    }
}
