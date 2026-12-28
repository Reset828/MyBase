#include "encryptednoteviewdialog.h"
#include "previewprofile.h"
#include <QApplication>
#include <QWebEnginePage>

EncryptedNoteViewDialog::EncryptedNoteViewDialog(QWidget* parent)
    : QDialog(parent), parser_(new MarkdownParser(this))
{
    setWindowTitle(tr("查看加密笔记"));
    resize(800, 600);

    setupUI();
    setupConnections();
}

void EncryptedNoteViewDialog::setupUI()
{
    QVBoxLayout* mainLayout = new QVBoxLayout(this);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(12);

    titleLabel_ = new QLabel();
    titleLabel_->setObjectName(QStringLiteral("dialogTitle"));
    titleLabel_->setAlignment(Qt::AlignCenter);

    webPreview_ = new QWebEngineView();
    webPreview_->setPage(new QWebEnginePage(previewProfile(), webPreview_));
    webPreview_->setHtml("<!DOCTYPE html><html><head><meta charset=\"UTF-8\"></head><body></body></html>");

    closeButton_ = new QPushButton(tr("关闭"));

    QHBoxLayout* buttonLayout = new QHBoxLayout();
    buttonLayout->addStretch();
    buttonLayout->addWidget(closeButton_);

    mainLayout->addWidget(titleLabel_);
    mainLayout->addWidget(webPreview_);
    mainLayout->addLayout(buttonLayout);
}

void EncryptedNoteViewDialog::setupConnections()
{
    connect(closeButton_, &QPushButton::clicked, this, &QDialog::accept);
}

void EncryptedNoteViewDialog::setNoteContent(const QString& title, const QString& markdownContent)
{
    noteTitle_ = title;
    titleLabel_->setText(title);

    QString html = parser_->parseToWebHTML(markdownContent);
    webPreview_->setHtml(html, QUrl("about:blank"));
}
