#ifndef PROJECTPATHS_H
#define PROJECTPATHS_H

#include <QCoreApplication>
#include <QDir>
#include <QRegularExpression>
#include <QTemporaryFile>
#include <cstdlib>
#include <string>

namespace ProjectPaths
{
// IDEs, shortcuts and shells can supply unrelated working directories.
// A packaged build without the source tree keeps its data beside the executable.
inline QDir localDirectory()
{
    const QDir executable(QCoreApplication::applicationDirPath());
    QDir candidate(executable);
    do
    {
        if (candidate.exists(QStringLiteral("CMakeLists.txt"))
            && candidate.exists(QStringLiteral("src/app/main.cpp")))
            return QDir(candidate.filePath(QStringLiteral(".local")));
    } while (candidate.cdUp());
    return QDir(executable.filePath(QStringLiteral(".local")));
}

inline QString suggestedExportPath(QString fileName)
{
    // Shared note and template titles may contain separators or drive names.
    fileName.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|\\x00-\\x1f]")), QStringLiteral("_"));
    QDir directory = localDirectory();
    if (directory.mkpath(QStringLiteral("exports")))
        directory.cd(QStringLiteral("exports"));
    return directory.filePath(fileName);
}

// Keep temporary files of this process and its helpers (e.g. WebEngine) local.
// A failed setup must be visible instead of silently using the system temp folder.
inline bool configureTemporaryDirectory(const QDir& local)
{
    const QString path = local.filePath(QStringLiteral("tmp"));
    QTemporaryFile probe(QDir(path).filePath(QStringLiteral("mybase-XXXXXX")));
    if (!local.mkpath(QStringLiteral("tmp")) || !probe.open())
        return false;
#ifdef Q_OS_WIN
    const auto native = QDir::toNativeSeparators(path).toStdWString();
    return _wputenv_s(L"TEMP", native.c_str()) == 0 && _wputenv_s(L"TMP", native.c_str()) == 0;
#else
    return qputenv("TMPDIR", path.toLocal8Bit());
#endif
}
} // namespace ProjectPaths

#endif
