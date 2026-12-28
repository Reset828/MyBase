#include "workspacelogin.h"
#include "themestylesheet.h"

#include <QComboBox>
#include <QFontMetrics>
#include <QFormLayout>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QPixmap>
#include <QPushButton>
#include <QSettings>
#include <QSpinBox>
#include <QSqlDatabase>
#include <QToolButton>
#include <QVariant>
#include <QVBoxLayout>

namespace
{
QLabel* messageLabel(const QString& style)
{
    auto* label = new QLabel;
    label->setTextFormat(Qt::PlainText);
    label->setWordWrap(true);
    label->setStyleSheet(style);
    return label;
}

void setFieldVisible(QFormLayout* form, QWidget* field, bool visible)
{
    form->labelForField(field)->setVisible(visible);
    field->setVisible(visible);
}

bool isDsnName(const QString& dsn)
{
    return !dsn.isEmpty() && !dsn.contains(QLatin1Char(';')) && !dsn.contains(QLatin1Char('='))
           && !dsn.contains(QStringLiteral(".dsn"), Qt::CaseInsensitive);
}
} // namespace

WorkspaceLogin::WorkspaceLogin(QWidget* parent)
    : QDialog(parent)
{
    const QIcon mark(QStringLiteral(":/mybase/art/mark.svg"));
    setWindowTitle(tr("%1 · 设备运维协同客户端").arg(QGuiApplication::applicationDisplayName()));
    setWindowIcon(mark);
    setWindowFlag(Qt::WindowContextHelpButtonHint, false);
    setMinimumWidth(456);
    setStyleSheet(getThemeStyleSheet());

    QSettings saved;
    saved.setFallbacksEnabled(false);
    saved.beginGroup(QStringLiteral("workspaceLogin"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(28, 24, 28, 22);
    layout->setSpacing(14);

    auto* heading = new QHBoxLayout;
    heading->setSpacing(12);
    auto* logo = new QLabel;
    logo->setPixmap(mark.pixmap(44, 44));
    auto* brand = new QLabel(QGuiApplication::applicationDisplayName());
    brand->setStyleSheet(QStringLiteral("font-family: 'Segoe UI'; font-size: 23px; font-weight: 600;"));
    auto* subtitle = new QLabel(tr("设备运维协同客户端"));
    subtitle->setStyleSheet(QStringLiteral("color: #586F6B;"));
    auto* identity = new QVBoxLayout;
    identity->setSpacing(0);
    identity->addWidget(brand);
    identity->addWidget(subtitle);
    heading->addWidget(logo);
    heading->addLayout(identity);
    heading->addStretch();
    layout->addLayout(heading);

    auto* card = new QFrame;
    card->setObjectName(QStringLiteral("workspaceCard"));
    card->setStyleSheet(QStringLiteral(
        "QFrame#workspaceCard {background: #F5F8F7; border: 1px solid #DDE7E4; border-radius: 8px;}"
        "QToolButton {color: #126B5B; padding: 5px; border: 1px solid transparent; border-radius: 5px;}"
        "QToolButton:hover {background: #DDF1EA;} QToolButton:focus {border-color: #126B5B;}"));
    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(14, 10, 10, 10);
    auto* summary = new QHBoxLayout;
    auto* caption = new QLabel(tr("工作区"));
    caption->setStyleSheet(QStringLiteral("color: #586F6B;"));
    workspace_ = new QLabel;
    workspace_->setTextFormat(Qt::PlainText);
    workspace_->setStyleSheet(QStringLiteral("font-weight: bold;"));
    workspace_->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    toggleSettings_ = new QToolButton;
    toggleSettings_->setText(tr("连接设置"));
    toggleSettings_->setAccessibleName(tr("展开或收起工作区连接设置"));
    toggleSettings_->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    toggleSettings_->setCheckable(true);
    toggleSettings_->setFocusPolicy(Qt::StrongFocus);
    summary->addWidget(caption);
    summary->addWidget(workspace_, 1);
    summary->addWidget(toggleSettings_);
    cardLayout->addLayout(summary);
    const bool hasSavedConnection = buildConnectionPanel(saved);
    cardLayout->addWidget(connectionPanel_);
    layout->addWidget(card);

    auto* credentials = new QFormLayout;
    credentials->setVerticalSpacing(12);
    credentials->setHorizontalSpacing(16);
    credentials->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    user_ = new QLineEdit(saved.value(QStringLiteral("user")).toString());
    user_->setPlaceholderText(tr("输入团队账号"));
    credentials->addRow(tr("账号"), user_);
    password_ = new QLineEdit;
    password_->setEchoMode(QLineEdit::Password);
    password_->setPlaceholderText(tr("输入登录密码"));
    password_->setAccessibleName(tr("登录密码"));
    revealPassword_ = new QPushButton(tr("显示"));
    revealPassword_->setCheckable(true);
    revealPassword_->setAutoDefault(false);
    revealPassword_->setAccessibleName(tr("显示密码"));
    auto* passwordRow = new QHBoxLayout;
    passwordRow->setSpacing(6);
    passwordRow->addWidget(password_, 1);
    passwordRow->addWidget(revealPassword_);
    credentials->addRow(tr("密码"), passwordRow);
    layout->addLayout(credentials);

    error_ = messageLabel(QStringLiteral("color: #B13B3F; background: #FFF1F0;"
                                         "padding: 8px; border-radius: 6px;"));
    error_->setAccessibleName(tr("登录提示"));
    layout->addWidget(error_);
    auto* actions = new QHBoxLayout;
    auto* cancel = new QPushButton(tr("取消"));
    cancel->setAutoDefault(false);
    auto* submit = new QPushButton(tr("登录工作区"));
    submit->setObjectName(QStringLiteral("primaryButton"));
    submit->setDefault(true);
    actions->addWidget(cancel);
    actions->addWidget(submit, 1);
    layout->addLayout(actions);

    auto* hint = messageLabel(QStringLiteral("color: #586F6B; font-size: 12px;"));
    hint->setText(tr("登录需要 TLS 加密连接，客户端不会保存密码。"));
    hint->setAlignment(Qt::AlignCenter);
    layout->addWidget(hint);

    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(submit, &QPushButton::clicked, this, &WorkspaceLogin::accept);
    connect(revealPassword_, &QPushButton::toggled, this, [this](bool visible) {
        password_->setEchoMode(visible ? QLineEdit::Normal : QLineEdit::Password);
        revealPassword_->setText(visible ? tr("隐藏") : tr("显示"));
        revealPassword_->setAccessibleName(visible ? tr("隐藏密码") : tr("显示密码"));
    });
    connect(toggleSettings_, &QToolButton::toggled, this, [this](bool expanded) {
        toggleSettings_->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
        connectionPanel_->setVisible(expanded);
        adjustSize();
    });
    connect(driver_, qOverload<int>(&QComboBox::currentIndexChanged), this, &WorkspaceLogin::updateFields);
    for (auto* field : {host_, database_, dsn_})
        connect(field, &QLineEdit::textChanged, this, &WorkspaceLogin::updateWorkspaceName);

    toggleSettings_->setArrowType(Qt::RightArrow);
    connectionPanel_->hide();
    updateFields();
    if (!hasSavedConnection || toggleSettings_->isChecked())
    {
        toggleSettings_->setChecked(true);
        driver_->setFocus();
    }
    else if (user_->text().trimmed().isEmpty())
        user_->setFocus();
    else
        password_->setFocus();
}

bool WorkspaceLogin::buildConnectionPanel(const QSettings& saved)
{
    connectionPanel_ = new QWidget;
    form_ = new QFormLayout(connectionPanel_);
    form_->setContentsMargins(0, 4, 4, 4);
    form_->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    form_->setHorizontalSpacing(16);
    form_->setVerticalSpacing(10);

    driver_ = new QComboBox;
    driver_->addItem(tr("MySQL 原生驱动（QMYSQL）"), QStringLiteral("QMYSQL"));
    driver_->addItem(tr("MySQL Unicode 数据源（QODBC）"), QStringLiteral("QODBC"));
    const bool nativeAvailable = QSqlDatabase::isDriverAvailable(QStringLiteral("QMYSQL"));
    const int previous = driver_->findData(saved.value(QStringLiteral("driver")));
    driver_->setCurrentIndex(previous >= 0 ? previous : (nativeAvailable ? 0 : 1));
    form_->addRow(tr("连接方式"), driver_);

    host_ = new QLineEdit(saved.value(QStringLiteral("host")).toString());
    host_->setPlaceholderText(tr("服务器域名或 IP 地址"));
    form_->addRow(tr("服务器"), host_);
    port_ = new QSpinBox;
    port_->setRange(1, 65535);
    const int port = saved.value(QStringLiteral("port"), 3306).toInt();
    const bool validPort = port >= port_->minimum() && port <= port_->maximum();
    port_->setValue(validPort ? port : 3306);
    port_->setStyleSheet(QStringLiteral("QSpinBox { color: #192F2C; background: #FFFFFF;"
                                        "border: 1px solid #DDE7E4; border-radius: 6px; padding: 7px 10px; }"
                                        "QSpinBox:focus { border-color: #126B5B; }"));
    form_->addRow(tr("端口"), port_);
    database_ = new QLineEdit(saved.value(QStringLiteral("database")).toString());
    database_->setPlaceholderText(tr("已初始化的 MySQL 数据库名"));
    form_->addRow(tr("数据库"), database_);
    dsn_ = new QLineEdit(saved.value(QStringLiteral("dsn")).toString());
    dsn_->setPlaceholderText(tr("已配置的 MySQL Unicode DSN 名称"));
    form_->addRow(tr("数据源"), dsn_);

    return previous >= 0 && connectionComplete()
           && (driver_->currentData().toString() != QStringLiteral("QMYSQL") || validPort);
}

bool WorkspaceLogin::connectionComplete() const
{
    if (driver_->currentData().toString() == QStringLiteral("QMYSQL"))
        return !host_->text().trimmed().isEmpty() && !database_->text().trimmed().isEmpty();
    return isDsnName(dsn_->text().trimmed());
}

void WorkspaceLogin::updateWorkspaceName()
{
    const bool native = driver_->currentData().toString() == QStringLiteral("QMYSQL");
    const QString name = connectionComplete() ? (native ? database_->text() : dsn_->text()).trimmed()
                                              : tr("待配置");
    workspace_->setText(workspace_->fontMetrics().elidedText(name, Qt::ElideMiddle, 180));
    workspace_->setAccessibleName(tr("工作区 %1").arg(name));
}

void WorkspaceLogin::updateFields()
{
    const bool native = driver_->currentData().toString() == QStringLiteral("QMYSQL");
    setFieldVisible(form_, host_, native);
    setFieldVisible(form_, port_, native);
    setFieldVisible(form_, database_, native);
    setFieldVisible(form_, dsn_, !native);
    updateWorkspaceName();
    error_->hide();
    if (!QSqlDatabase::isDriverAvailable(driver_->currentData().toString()))
    {
        toggleSettings_->setChecked(true);
        showError(tr("当前连接方式缺少 %1 插件，请切换连接方式或联系管理员。")
                      .arg(driver_->currentData().toString()));
    }
    adjustSize();
}

MySqlSettings WorkspaceLogin::settings() const
{
    MySqlSettings result;
    result.driver = driver_->currentData().toString();
    if (result.driver == QStringLiteral("QMYSQL"))
    {
        result.host = host_->text().trimmed();
        result.port = port_->value();
        result.database = database_->text().trimmed();
    }
    else
    {
        result.dsn = dsn_->text().trimmed();
    }
    result.user = user_->text().trimmed();
    result.password = password_->text();
    result.requireTls = true;
    return result;
}

void WorkspaceLogin::accept()
{
    revealPassword_->setChecked(false);
    const MySqlSettings config = settings();
    const bool native = config.driver == QStringLiteral("QMYSQL");
    if (!QSqlDatabase::isDriverAvailable(config.driver))
    {
        toggleSettings_->setChecked(true);
        driver_->setFocus();
        return showError(tr("未找到 %1 驱动，请安装对应的 Qt SQL 插件或切换连接方式。").arg(config.driver));
    }
    if (!connectionComplete())
    {
        toggleSettings_->setChecked(true);
        if (native)
        {
            (config.host.isEmpty() ? host_ : database_)->setFocus();
            return showError(tr("请填写服务器地址和数据库名。"));
        }
        dsn_->setFocus();
        return showError(tr("请填写系统或用户数据源名称，不支持 .dsn 文件或连接字符串。"));
    }
    if (config.user.isEmpty() || config.password.isEmpty())
    {
        (config.user.isEmpty() ? user_ : password_)->setFocus();
        return showError(tr("请填写账号和密码。"));
    }
    if (!native && (config.user.contains(QLatin1Char(';')) || config.password.contains(QLatin1Char(';'))))
    {
        toggleSettings_->setChecked(true);
        return showError(tr("账号或密码含有分号，请使用 MySQL 原生驱动。"));
    }
    QDialog::accept();
}

void WorkspaceLogin::showError(const QString& error)
{
    error_->setText(error.isEmpty() ? tr("无法打开工作区，请检查配置后重试。") : error);
    error_->setAccessibleDescription(error_->text());
    error_->show();
    if (!isVisible())
    {
        password_->setFocus();
        password_->selectAll();
    }
    adjustSize();
}

void WorkspaceLogin::rememberSelection() const
{
    QSettings saved;
    saved.setFallbacksEnabled(false);
    saved.beginGroup(QStringLiteral("workspaceLogin"));
    const MySqlSettings config = settings();
    saved.setValue(QStringLiteral("driver"), config.driver);
    saved.setValue(QStringLiteral("user"), config.user);
    if (config.driver == QStringLiteral("QMYSQL"))
    {
        saved.setValue(QStringLiteral("host"), config.host);
        saved.setValue(QStringLiteral("port"), config.port);
        saved.setValue(QStringLiteral("database"), config.database);
    }
    else
    {
        saved.setValue(QStringLiteral("dsn"), config.dsn);
    }
}
