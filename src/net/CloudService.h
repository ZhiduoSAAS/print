#pragma once

#include <QDateTime>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QString>

class Config;
class LoginService;
class BinarySocketClient;
class PrintManager;

// 云端编排：登录 → 连 WS → 上报打印机 → 心跳 → 收任务 → 打印 → 回传结果。
class CloudService : public QObject {
    Q_OBJECT
public:
    explicit CloudService(Config* config, QObject* parent = nullptr);

    void start();
    void login(const QString& account, const QString& password);
    void logout();
    bool isConnected() const;
    bool isLoggedIn() const;
    QString lastError() const { return m_lastError; }
    QDateTime loginAt() const { return m_loginAt; }

    PrintManager* printManager() const { return m_printManager; }

    // 贺卡样式/打印机设置保存后立即重报，SaaS 页面无需等下一次心跳
    void reportPrintersNow();

signals:
    void connectedChanged(bool connected);
    void stateChanged(const QString& state, const QString& detail);
    void loggedInChanged(bool loggedIn);
    // token 失效且无法自动重登时，要求用户重新输入账号密码
    void reloginRequired();

private slots:
    void onSocketConnected();
    void onSocketDisconnected();
    void onAuthenticationFailed();
    void onEvent(const QString& event, const QJsonObject& data);
    void onJobFinished(const QString& jobId, bool ok, const QString& message, const QString& printerName);

private:
    void reportPrinters();
    QString cardPrinterName() const;
    void handlePrintJob(const QJsonObject& data);
    void connectSocket();

    Config* m_config = nullptr;
    LoginService* m_login = nullptr;
    BinarySocketClient* m_socket = nullptr;
    PrintManager* m_printManager = nullptr;

    QSet<QString> m_cloudJobs;
    QString m_lastError;
    QDateTime m_loginAt;
    bool m_reloginPending = false;
    int m_authReloginCount = 0;
};
