#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

#include "applicationcontext.h"
#include "mainwindow.h"

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("MyBase");
    app.setOrganizationName("MyBase");
#ifndef MYBASE_VERSION
#define MYBASE_VERSION "2.0.0"
#endif
    app.setApplicationVersion(QStringLiteral(MYBASE_VERSION));

    QString dbPath = QDir(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation)).filePath("mybase.db");
    QDir().mkpath(QFileInfo(dbPath).absolutePath());

    // 组合根：先创建并初始化服务，成功后再创建主窗口；
    // 栈对象声明顺序保证窗口和控制器先于所依赖的服务销毁。
    ApplicationContext context(dbPath);
    if (!context.initialize())
    {
        return 1;
    }

    MainWindow window(context);
    window.initialize();
    window.show();

    return app.exec();
}
