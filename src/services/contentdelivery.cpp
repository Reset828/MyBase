#include "contentdelivery.h"

#include "markdownhtmlrenderer.h"
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTemporaryFile>
#include <QTextDocument>
#include <QPrinter>

DocumentExporter::DocumentExporter(MarkdownHtmlRenderer& renderer) : renderer_(renderer)
{
}

namespace
{
bool writeAtomically(const QByteArray& bytes, const QString& path, QString* error, bool overwrite, const std::atomic_bool* cancelled)
{
    if (QFileInfo::exists(path) && !overwrite)
    {
        if (error)
            *error = QStringLiteral("目标文件已存在；请确认覆盖后重试");
        return false;
    }
    QSaveFile file(path);
    if (overwrite)
        file.setDirectWriteFallback(false);
    if (!file.open(QIODevice::WriteOnly))
    {
        if (error)
            *error = file.errorString();
        return false;
    }
    constexpr qsizetype chunkSize = 64 * 1024;
    for (qsizetype offset = 0; offset < bytes.size(); offset += chunkSize)
    {
        if (cancelled && cancelled->load())
        {
            if (error)
                *error = QStringLiteral("导出已取消");
            file.cancelWriting();
            return false;
        }
        const qsizetype length = qMin(chunkSize, bytes.size() - offset);
        if (file.write(bytes.constData() + offset, length) != length)
        {
            if (error)
                *error = file.errorString();
            file.cancelWriting();
            return false;
        }
    }
    if (!file.commit())
    {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}
} // namespace

bool DocumentExporter::exportMarkdown(const QString& markdown, const QString& path, QString* error,
                                      bool overwrite, const std::atomic_bool* cancelled) const
{
    if (cancelled && cancelled->load())
    {
        if (error)
            *error = QStringLiteral("导出已取消");
        return false;
    }
    return writeAtomically(markdown.toUtf8(), path, error, overwrite, cancelled);
}

bool DocumentExporter::exportHtml(const QString& markdown, const QString& path, QString* error,
                                  bool overwrite, const std::atomic_bool* cancelled) const
{
    if (cancelled && cancelled->load())
    {
        if (error)
            *error = QStringLiteral("导出已取消");
        return false;
    }
    const QByteArray html = renderer_.renderLegacyHtml(markdown).toUtf8();
    return writeAtomically(html, path, error, overwrite, cancelled);
}

bool DocumentExporter::exportPdf(const QString& markdown, const QString& path, QString* error,
                                 bool overwrite, const std::atomic_bool* cancelled) const
{
    if (cancelled && cancelled->load())
    {
        if (error)
            *error = QStringLiteral("导出已取消");
        return false;
    }
    if (QFileInfo::exists(path) && !overwrite)
    {
        if (error)
            *error = QStringLiteral("目标文件已存在；请确认覆盖后重试");
        return false;
    }

    QTemporaryFile temporary(QFileInfo(path).absolutePath() + QStringLiteral("/.mybase-export-XXXXXX"));
    temporary.setAutoRemove(true);
    if (!temporary.open())
    {
        if (error)
            *error = temporary.errorString();
        return false;
    }
    const QString temporaryPath = temporary.fileName();
    temporary.close();

    QPrinter printer(QPrinter::HighResolution);
    printer.setOutputFormat(QPrinter::PdfFormat);
    printer.setOutputFileName(temporaryPath);
    QTextDocument document;
    document.setHtml(renderer_.renderLegacyHtml(markdown));
    document.print(&printer);

    if (cancelled && cancelled->load())
    {
        if (error)
            *error = QStringLiteral("导出已取消");
        return false;
    }
    QFile generated(temporaryPath);
    if (!generated.open(QIODevice::ReadOnly) || generated.size() <= 0)
    {
        if (error)
            *error = QStringLiteral("PDF 导出未生成有效文件");
        return false;
    }
    const QByteArray signature = generated.read(5);
    if (signature != QByteArrayLiteral("%PDF-"))
    {
        if (error)
            *error = QStringLiteral("PDF 输出格式无效");
        return false;
    }
    if (!generated.seek(0))
    {
        if (error)
            *error = generated.errorString();
        return false;
    }

    QSaveFile output(path);
    output.setDirectWriteFallback(false);
    if (!output.open(QIODevice::WriteOnly))
    {
        if (error)
            *error = output.errorString();
        return false;
    }
    while (!generated.atEnd())
    {
        if (cancelled && cancelled->load())
        {
            if (error)
                *error = QStringLiteral("导出已取消");
            output.cancelWriting();
            return false;
        }
        const QByteArray chunk = generated.read(64 * 1024);
        if (chunk.isEmpty() && generated.error() != QFileDevice::NoError)
        {
            if (error)
                *error = generated.errorString();
            output.cancelWriting();
            return false;
        }
        if (output.write(chunk) != chunk.size())
        {
            if (error)
                *error = output.errorString();
            output.cancelWriting();
            return false;
        }
    }
    if (!output.commit())
    {
        if (error)
            *error = output.errorString();
        return false;
    }
    return true;
}
