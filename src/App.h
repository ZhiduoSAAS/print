#pragma once

#include <QObject>

class QLocalServer;

class Config;
class CertStore;
class CertFetcher;
class LocalHttpsServer;
class CloudService;
class UpdateService;
class LoginWindow;
class SettingsWindow;
class TrayIcon;

// 应用组装：把配置/证书/本地 HTTPS/云端/更新/UI 串起来。
class App : public QObject {
    Q_OBJECT
public:
    explicit App(QObject* parent = nullptr);
    ~App();

    bool init();

private:
    QString certDir() const;
    void restartLocalServer();
    void promptBindBranchIfNeeded();

    Config* m_config = nullptr;
    CertStore* m_certStore = nullptr;
    CertFetcher* m_certFetcher = nullptr;
    LocalHttpsServer* m_localServer = nullptr;
    CloudService* m_cloud = nullptr;
    UpdateService* m_update = nullptr;
    QLocalServer* m_updateServer = nullptr;
    LoginWindow* m_loginWindow = nullptr;
    SettingsWindow* m_settingsWindow = nullptr;
    TrayIcon* m_tray = nullptr;
    bool m_branchPrompted = false;
};
