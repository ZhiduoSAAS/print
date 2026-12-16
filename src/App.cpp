#include "App.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMessageBox>
#include <QSslSocket>
#include <QTimer>

#include "Config.h"
#include "ConfigFile.h"
#include "local/CertFetcher.h"
#include "local/CertStore.h"
#include "local/LocalHttpsServer.h"
#include "net/CloudService.h"
#include "print/PrinterEnumerator.h"
#include "print/PrintManager.h"
#include "ui/LoginWindow.h"
#include "ui/SettingsWindow.h"
#include "ui/TrayIcon.h"
#include "update/UpdateService.h"
#include "util/FontInstaller.h"
#include "util/WinAutoStart.h"

App::App(QObject* parent) : QObject(parent) {}

App::~App() = default;

bool App::init()
{
    ConfigFile::load();
    if (!ConfigFile::sourcePath().isEmpty()) {
        qInfo() << "已加载本地配置:" << ConfigFile::sourcePath();
    }

    m_config = new Config(this);
    m_config->load();
    FontInstaller::loadCachedFonts();

    // 启动时同步开机自启注册表，避免设置已开启但注册项缺失（或 exe 路径变化）
    WinAutoStart::setEnabled(m_config->autoStart(), QStringLiteral("ZhiDuoPrintClient"),
                             QCoreApplication::applicationFilePath());

    qInfo() << "TLS 后端:" << (QSslSocket::supportsSsl() ? QStringLiteral("可用")
                                                          : QStringLiteral("不可用"))
            << "OpenSSL:" << QSslSocket::sslLibraryVersionString();

    // 证书只使用运行时下发的缓存；安装包不再携带任何本地证书
    m_certStore = new CertStore();
    const QString certDirPath = certDir();
    m_certStore->setCertDir(certDirPath);
    if (certDirPath.isEmpty()) {
        qInfo() << "暂无本地证书，等待证书接口下发后再启动本地 HTTPS";
    } else if (!m_certStore->reload()) {
        qWarning() << "证书加载失败，本地 HTTPS 将不可用，目录:" << certDirPath;
    }

    // 云端编排（内含 PrintManager）
    m_cloud = new CloudService(m_config, this);

    // 本地 HTTPS
    m_localServer = new LocalHttpsServer(this);
    m_localServer->setCertStore(m_certStore);
    m_localServer->setCardInfoProvider([this]() {
        QJsonObject info;
        info.insert(QStringLiteral("config"), cardConfigWireJson(m_config->cardConfig()));
        info.insert(QStringLiteral("printer_name"),
                    PrinterEnumerator::preferredName(m_config->cardPrinterName()));
        return info;
    });
    connect(m_localServer, &LocalHttpsServer::printRequested, this, [this](const PrintJob& job) {
        PrintJob next = job;
        // 本地 /print 未带 config 时用本机样式；带 config 时按调用方调整出纸
        if (next.templateId.isEmpty() || next.templateId == QLatin1String("card")
            || next.templateId == QLatin1String("test")) {
            if (!next.hasConfig) {
                next.config = m_config->cardConfig();
            }
            if (next.printerName.isEmpty()) {
                next.printerName = PrinterEnumerator::preferredName(m_config->cardPrinterName());
            }
        }
        m_cloud->printManager()->enqueue(next);
    });
    connect(m_cloud->printManager(), &PrintManager::jobFinished,
            m_localServer, &LocalHttpsServer::onPrintFinished);
    connect(m_localServer, &LocalHttpsServer::listenFailed, this, [](const QString& msg) {
        qWarning() << "本地 HTTPS 监听失败:" << msg;
    });
    // 本地桥接只依赖进程与证书，不依赖云端登录态：SaaS 页面未登录也能探测/调用本机
    if (m_certStore->isValid()) {
        restartLocalServer();
    }

    // 证书下发：证书就绪后立即启动本地 HTTPS
    m_certFetcher = new CertFetcher(m_config, this);
    connect(m_certFetcher, &CertFetcher::finished, this, [this](bool ok, const QString& message) {
        qInfo() << "证书查询:" << message;
        if (!ok) {
            return;
        }
        m_certStore->setCertDir(CertFetcher::cacheDir());
        if (m_certStore->reload()) {
            restartLocalServer();
        }
    });

    // 自动更新：启动时立即用独立更新器进程检查；更新器负责确认框和静默安装
    m_update = new UpdateService(m_config->updateCheckUrl(),
                                 QCoreApplication::applicationVersion(), this);
    if (m_config->autoUpdate()) {
        const QString ipcName = QStringLiteral("ZhiDuoPrintClientUpdate_%1")
                                    .arg(qEnvironmentVariable("USERNAME"));
        QLocalServer::removeServer(ipcName);
        m_updateServer = new QLocalServer(this);
        if (m_updateServer->listen(ipcName)) {
            connect(m_updateServer, &QLocalServer::newConnection, this, [this] {
                while (QLocalSocket* socket = m_updateServer->nextPendingConnection()) {
                    connect(socket, &QLocalSocket::readyRead, socket, [socket] {
                        if (socket->readAll().contains("quit")) {
                            QCoreApplication::quit();
                        }
                    });
                    connect(socket, &QLocalSocket::disconnected, socket,
                            &QLocalSocket::deleteLater);
                }
            });
        }
        if (!m_update->startUpdateCheck(m_config->updateCheckUrl(),
                                        QCoreApplication::applicationVersion(), ipcName)) {
            m_update->checkForUpdate();
        }
    }

    // UI：登录/设置/贺卡样式窗口 + 系统托盘（启动不默认弹主窗口）
    m_settingsWindow = new SettingsWindow(m_config, m_cloud);
    m_loginWindow = new LoginWindow(m_config, m_cloud);
    m_tray = new TrayIcon(m_config, m_cloud, m_loginWindow, m_settingsWindow, this);
    connect(m_tray, &TrayIcon::quitRequested, qApp, &QApplication::quit);
    // 手动登录成功后：关闭登录窗口，主动打开设置面板
    connect(m_loginWindow, &LoginWindow::authenticated, this, [this]() {
        m_settingsWindow->show();
        m_settingsWindow->raise();
        m_settingsWindow->activateWindow();
    });
    // 设置页退出登录后回到登录窗口
    connect(m_settingsWindow, &SettingsWindow::loggedOut, this, [this]() {
        m_loginWindow->show();
        m_loginWindow->raise();
        m_loginWindow->activateWindow();
    });
    // token 失效且无法自动重登：弹回登录窗口
    connect(m_cloud, &CloudService::reloginRequired, this, [this]() {
        m_settingsWindow->hide();
        m_loginWindow->show();
        m_loginWindow->raise();
        m_loginWindow->activateWindow();
    });
    // 登录成功后检查是否已绑定门店（自动登录同样适用）
    connect(m_cloud, &CloudService::loggedInChanged, this, [this](bool loggedIn) {
        if (loggedIn) {
            QTimer::singleShot(0, this, &App::promptBindBranchIfNeeded);
        }
    });
    m_cloud->start();
    m_certFetcher->refresh();

    // 开机自启（--autostart）且配置正常（可登录、已绑定门店）时静默驻留托盘；
    // 其余情况仍展示窗口，未绑定门店由 promptBindBranchIfNeeded 弹出提示。
    const bool autoStarted = QCoreApplication::arguments().contains(QStringLiteral("--autostart"));
    const bool willAutoLogin = m_config->autoLogin() && m_config->rememberPassword()
                               && !m_config->account().isEmpty() && !m_config->password().isEmpty();
    const bool hasLogin = !m_config->token().isEmpty();
    if (autoStarted && (hasLogin || willAutoLogin) && m_config->branchId() > 0) {
        qInfo() << "开机自启，配置正常，驻留系统托盘";
    } else if (!hasLogin && !willAutoLogin) {
        m_loginWindow->show();
        m_loginWindow->raise();
        m_loginWindow->activateWindow();
    } else {
        m_settingsWindow->show();
        m_settingsWindow->raise();
        m_settingsWindow->activateWindow();
    }
    QTimer::singleShot(0, this, &App::promptBindBranchIfNeeded);

    return true;
}

QString App::certDir() const
{
    // 只使用证书查询接口下发的缓存；没有缓存时不加载任何本地证书
    return CertFetcher::cacheLoadable() ? CertFetcher::cacheDir() : QString();
}

void App::restartLocalServer()
{
    if (m_certStore->isValid()) {
        m_localServer->start(Config::kLocalPort);
    }
}

void App::promptBindBranchIfNeeded()
{
    // 未登录时无法选择门店，等登录成功后再提示；每个进程只提示一次
    if (m_branchPrompted || m_config->token().isEmpty() || m_config->branchId() > 0) {
        return;
    }
    m_branchPrompted = true;

    QMessageBox box(QMessageBox::Warning, QStringLiteral("未绑定发货门店"),
                    QStringLiteral("当前客户端尚未绑定发货门店，会接收所有门店的打印任务。\n\n"
                                   "请到“设置 → 常规 → 绑定门店”选择本机负责的门店。"),
                    QMessageBox::Ok, m_settingsWindow);
    box.setButtonText(QMessageBox::Ok, QStringLiteral("知道了"));
    box.exec();
}
