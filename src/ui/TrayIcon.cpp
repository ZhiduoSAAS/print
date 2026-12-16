#include "ui/TrayIcon.h"

#include <QAction>
#include <QApplication>
#include <QMenu>

#include "Config.h"
#include "net/CloudService.h"
#include "ui/LoginWindow.h"
#include "ui/SettingsWindow.h"
#include "util/AppIcon.h"
#include "util/WinAutoStart.h"

TrayIcon::TrayIcon(Config* config, CloudService* cloud, LoginWindow* loginWindow,
                   SettingsWindow* settingsWindow, QObject* parent)
    : QObject(parent), m_config(config), m_cloud(cloud),
      m_loginWindow(loginWindow), m_settingsWindow(settingsWindow)
{
    m_tray = new QSystemTrayIcon(this);
    m_tray->setIcon(appIcon());
    m_tray->setToolTip(QStringLiteral("智朵软联打印客户端"));
    buildMenu();
    m_tray->setContextMenu(m_menu);

    connect(m_tray, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger
                    || reason == QSystemTrayIcon::DoubleClick) {
                    if (m_cloud->isLoggedIn()) {
                        showSettings();
                    } else {
                        showLogin();
                    }
                }
            });

    connect(m_cloud, &CloudService::stateChanged, this,
            [this](const QString& state, const QString&) {
                m_tray->setToolTip(QStringLiteral("智朵软联打印客户端 — %1").arg(state));
            });
    connect(m_cloud, &CloudService::loggedInChanged, this, [this](bool loggedIn) {
        if (m_loginAction) {
            m_loginAction->setEnabled(!loggedIn);
        }
        if (m_settingsAction) {
            m_settingsAction->setEnabled(loggedIn);
        }
    });

    m_tray->show();
}

void TrayIcon::buildMenu()
{
    m_menu = new QMenu();

    m_loginAction = m_menu->addAction(QStringLiteral("登录"));
    connect(m_loginAction, &QAction::triggered, this, &TrayIcon::showLogin);

    m_settingsAction = m_menu->addAction(QStringLiteral("设置"));
    connect(m_settingsAction, &QAction::triggered, this, &TrayIcon::showSettings);

    m_menu->addSeparator();

    m_autoStartAction = m_menu->addAction(QStringLiteral("开机自启"));
    m_autoStartAction->setCheckable(true);
    m_autoStartAction->setChecked(m_config->autoStart());
    connect(m_autoStartAction, &QAction::toggled, this, [this](bool on) {
        m_config->setAutoStart(on);
        m_config->save();
        WinAutoStart::setEnabled(on, QStringLiteral("ZhiDuoPrintClient"),
                                 QCoreApplication::applicationFilePath());
    });

    m_menu->addSeparator();

    QAction* quitAction = m_menu->addAction(QStringLiteral("退出"));
    connect(quitAction, &QAction::triggered, this, &TrayIcon::quitRequested);
}

void TrayIcon::showLogin()
{
    m_settingsWindow->hide();
    m_loginWindow->show();
    m_loginWindow->raise();
    m_loginWindow->activateWindow();
}

void TrayIcon::showSettings()
{
    if (!m_cloud->isLoggedIn()) {
        showLogin();
        return;
    }
    m_loginWindow->hide();
    m_settingsWindow->show();
    m_settingsWindow->raise();
    m_settingsWindow->activateWindow();
}
