#include <QApplication>
#include <QDir>
#include <QLockFile>
#include <QMessageBox>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QTimer>

#include "App.h"
#include "Logger.h"
#include "print/CardConfig.h"
#include "util/AppIcon.h"
#include "util/AppPaths.h"
#include "util/Style.h"

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("Saimole"));
    QCoreApplication::setOrganizationDomain(QStringLiteral("saimole.cn"));
    QCoreApplication::setApplicationName(QStringLiteral("ZhiDuoPrintClient"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.0"));

    // 常驻托盘：关闭所有窗口不退出，仅托盘“退出”退出
    app.setQuitOnLastWindowClosed(false);
    app.setWindowIcon(appIcon());
    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    app.setStyleSheet(appStyleSheet());

    // 注册跨线程传递的元类型
    qRegisterMetaType<PrintJob>("PrintJob");

    // 日志目录：<exe目录>/data/logs
    const QString logDir = AppPaths::dataDir() + QStringLiteral("/logs");
    Logger::init(logDir);

    qInfo() << "智朵软联打印客户端启动, 版本" << QCoreApplication::applicationVersion();

    // 单实例
    QLockFile lock(QDir::temp().filePath(QStringLiteral("zhiduo_print_client.lock")));
    // 30s 陈旧判定：进程被强杀/崩溃后，锁文件会在 30s 后视为可接管，避免永久无法启动
    lock.setStaleLockTime(30000);
    if (!lock.tryLock(100)) {
        QMessageBox::information(nullptr, QStringLiteral("智朵软联打印客户端"),
                                 QStringLiteral("程序已在运行。"));
        return 0;
    }

    App application;
    if (!application.init()) {
        qCritical() << "应用初始化失败";
        return 1;
    }

    return app.exec();
}
