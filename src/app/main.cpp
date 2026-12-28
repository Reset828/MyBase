#include <QApplication>
#include <QMessageBox>
#include <QResource>

#include "applicationcontext.h"
#include "core/projectpaths.h"
#include "mainwindow.h"
#include "workspacelogin.h"

int main(int argc, char* argv[])
{
    Q_INIT_RESOURCE(mybase_workspace);
    qputenv("QML_DISABLE_DISK_CACHE", "1");
    QCoreApplication::setAttribute(Qt::AA_DisableShaderDiskCache);
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
    QApplication app(argc, argv);
    // Keep the QSettings namespace stable so existing logins, vaults and drafts remain accessible.
    app.setApplicationName("MyBase");
    app.setOrganizationName("MyBase");
    app.setApplicationDisplayName(QStringLiteral("维序 MaintFlow"));
#ifndef MAINTFLOW_VERSION
#define MAINTFLOW_VERSION "2.0.0"
#endif
    app.setApplicationVersion(QStringLiteral(MAINTFLOW_VERSION));

    const QDir local = ProjectPaths::localDirectory();
    if (!ProjectPaths::configureTemporaryDirectory(local))
    {
        QMessageBox::critical(nullptr, QStringLiteral("无法打开 %1").arg(app.applicationDisplayName()),
                              QStringLiteral("无法使用项目临时目录，请检查文件夹权限。\n%1")
                                  .arg(QDir::toNativeSeparators(local.filePath(QStringLiteral("tmp")))));
        return 1;
    }
    const QString clientDirectory = local.filePath(QStringLiteral("client"));
    QString storageError;
    if (!AppSettings::configureStorage(clientDirectory, storageError))
    {
        QMessageBox::critical(nullptr, QStringLiteral("无法打开 %1").arg(app.applicationDisplayName()), storageError);
        return 1;
    }
    ApplicationContext context(clientDirectory);
    {
        WorkspaceLogin login;
        for (;;)
        {
            if (login.exec() != QDialog::Accepted)
                return 0;
            QString error;
            if (context.initializeMySql(login.settings(), error))
            {
                login.rememberSelection();
                break;
            }
            login.showError(error);
        }
    }

    MainWindow window(context);
    window.initialize();
    window.show();

    return app.exec();
}
