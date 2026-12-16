#pragma once

#include <QObject>
#include <QSystemTrayIcon>

class QMenu;
class QAction;

class Config;
class CloudService;
class LoginWindow;
class SettingsWindow;

// 系统托盘：菜单（登录/设置/贺卡样式/自启/退出）+ 状态提示。
class TrayIcon : public QObject {
    Q_OBJECT
public:
    explicit TrayIcon(Config* config, CloudService* cloud,
                      LoginWindow* loginWindow, SettingsWindow* settingsWindow,
                      QObject* parent = nullptr);

signals:
    void quitRequested();

private:
    void buildMenu();
    void showLogin();
    void showSettings();

    Config* m_config = nullptr;
    CloudService* m_cloud = nullptr;
    LoginWindow* m_loginWindow = nullptr;
    SettingsWindow* m_settingsWindow = nullptr;
    QSystemTrayIcon* m_tray = nullptr;
    QMenu* m_menu = nullptr;
    QAction* m_autoStartAction = nullptr;
    QAction* m_loginAction = nullptr;
    QAction* m_settingsAction = nullptr;
};
