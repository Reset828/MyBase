#ifndef CONTENTDELIVERY_H
#define CONTENTDELIVERY_H

#include <QString>
#include <atomic>

class MarkdownHtmlRenderer;

class DocumentExporter final
{
public:
    explicit DocumentExporter(MarkdownHtmlRenderer& renderer);
    bool exportMarkdown(const QString& markdown, const QString& path, QString* error = nullptr, bool overwrite = false, const std::atomic_bool* cancelled = nullptr) const;
    bool exportHtml(const QString& markdown, const QString& path, QString* error = nullptr, bool overwrite = false, const std::atomic_bool* cancelled = nullptr) const;
    bool exportPdf(const QString& markdown, const QString& path, QString* error = nullptr, bool overwrite = false, const std::atomic_bool* cancelled = nullptr) const;

private:
    MarkdownHtmlRenderer& renderer_;
};

#endif
