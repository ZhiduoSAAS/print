#include "net/CloudService.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonObject>

#include "Config.h"
#include "net/BinarySocketClient.h"
#include "net/LoginService.h"
#include "print/PrinterEnumerator.h"
#include "print/PrintManager.h"

namespace {
QString nextRequestId()
{
    static quint64 counter = 0;
    ++counter;
    return QStringLiteral("pr_%1_%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(counter);
}
} // namespace

CloudService::CloudService(Config* config, QObject* parent)
    : QObject(parent), m_config(config)
{
    m_printManager = new PrintManager(this);

    m_login = new LoginService(config->apiBaseUrl(), this);
    connect(m_login, &LoginService::loginSucceeded, this,
            [this](const QString& token, const QString& expireAt, const QString&) {
                m_config->setToken(token);
                m_config->setExpireAt(expireAt);
                m_config->save();
                m_loginAt = QDateTime::currentDateTime();
                m_reloginPending = false;
                emit loggedInChanged(true);
                emit stateChanged(QStringLiteral("登录成功"), QString());
                m_socket->disconnectFromServer();
                connectSocket();
            });
    connect(m_login, &LoginService::loginFailed, this, [this](const QString& msg) {
        m_lastError = msg;
        emit stateChanged(QStringLiteral("登录失败"), msg);
        if (m_reloginPending) {
            m_reloginPending = false;
            emit loggedInChanged(false);
            emit reloginRequired();
        }
    });

    m_socket = new BinarySocketClient(this);
    connect(m_socket, &BinarySocketClient::connected, this, &CloudService::onSocketConnected);
    connect(m_socket, &BinarySocketClient::disconnected, this,
            &CloudService::onSocketDisconnected);
    connect(m_socket, &BinarySocketClient::eventReceived, this, &CloudService::onEvent);
    connect(m_socket, &BinarySocketClient::errorOccurred, this, [this](const QString& msg) {
        m_lastError = msg;
        emit stateChanged(QStringLiteral("连接错误"), msg);
    });
    connect(m_socket, &BinarySocketClient::authenticationFailed, this,
            &CloudService::onAuthenticationFailed);

    connect(m_printManager, &PrintManager::jobFinished, this, &CloudService::onJobFinished);

    m_printManager->start();
}

void CloudService::start()
{
    // 只有勾选“自动登录”才复用持久化 token / 保存的凭据；否则一律回到登录页
    if (m_config->autoLogin()) {
        if (!m_config->token().isEmpty()) {
            if (!m_loginAt.isValid()) {
                m_loginAt = QDateTime::currentDateTime();
            }
            connectSocket();
            // 已有有效 token 即视为已登录：本地 HTTPS 监听需在登录态下才启动
            emit loggedInChanged(true);
            return;
        }
        if (m_config->rememberPassword() && !m_config->account().isEmpty()
            && !m_config->password().isEmpty()) {
            login(m_config->account(), m_config->password());
            return;
        }
    } else if (!m_config->token().isEmpty()) {
        // 关闭自动登录后，清除遗留的持久化登录态，避免下次启动仍自动进入设置面板
        m_config->setToken(QString());
        m_config->setExpireAt(QString());
        m_config->save();
    }

    // 未登录：仅更新登录态（停监听/置灰菜单），不再刷“未登录”日志
    emit loggedInChanged(false);
}

void CloudService::connectSocket()
{
    m_socket->setToken(m_config->token());
    m_socket->connectToServer(QUrl(m_config->wsUrl()));
}

void CloudService::login(const QString& account, const QString& password)
{
    m_config->setAccount(account);
    // 未勾选“记住密码”时不落盘密码（仅本次登录使用）
    if (m_config->rememberPassword()) {
        m_config->setPassword(password);
    } else {
        m_config->setPassword(QString());
    }
    m_config->save();
    m_login->login(account, password);
}

void CloudService::logout()
{
    m_socket->disconnectFromServer();
    m_config->setToken(QString());
    m_config->setExpireAt(QString());
    m_config->save();
    m_loginAt = QDateTime();
    emit connectedChanged(false);
    emit loggedInChanged(false);
    emit stateChanged(QStringLiteral("已登出"), QString());
}

void CloudService::onSocketConnected()
{
    m_authReloginCount = 0;
    emit connectedChanged(true);
    emit stateChanged(QStringLiteral("已连接"), QString());
    reportPrinters();
}

void CloudService::onSocketDisconnected()
{
    emit connectedChanged(false);
    emit stateChanged(QStringLiteral("连接断开"), QStringLiteral("自动重连中…"));
}

void CloudService::onAuthenticationFailed()
{
    // token 已失效：立即停止旧 token 的重连，清掉持久化 token
    m_config->setToken(QString());
    m_config->setExpireAt(QString());
    m_config->save();
    m_loginAt = QDateTime();
    emit connectedChanged(false);
    emit loggedInChanged(false);

    const bool canAutoLogin = m_config->rememberPassword()
                              && !m_config->account().isEmpty()
                              && !m_config->password().isEmpty();
    if (canAutoLogin && m_authReloginCount < 1) {
        ++m_authReloginCount;
        m_reloginPending = true;
        emit stateChanged(QStringLiteral("登录失效"), QStringLiteral("正在重新登录…"));
        login(m_config->account(), m_config->password());
        return;
    }

    emit stateChanged(QStringLiteral("登录失效"), QStringLiteral("请重新登录"));
    emit reloginRequired();
}

void CloudService::onEvent(const QString& event, const QJsonObject& data)
{
    if (event == QLatin1String("print:ready") || event == QLatin1String("system:ready")
        || event == QLatin1String("print:query_printers")) {
        reportPrinters();
    } else if (event == QLatin1String("print:job")) {
        handlePrintJob(data);
    }
}

void CloudService::reportPrinters()
{
    if (!m_socket->isConnected()) {
        return;
    }
    QJsonObject payload;
    payload.insert(QStringLiteral("printers"), printersToJson(PrinterEnumerator::enumerate()));
    payload.insert(QStringLiteral("config"), cardConfigWireJson(m_config->cardConfig()));
    payload.insert(QStringLiteral("printer_name"), cardPrinterName());
    payload.insert(QStringLiteral("branch_id"), static_cast<double>(m_config->branchId()));

    QJsonObject fields;
    fields.insert(QStringLiteral("request_id"), nextRequestId());
    fields.insert(QStringLiteral("printers_json"), payload);
    m_socket->sendEvent(QStringLiteral("print:printers"), fields);
}

/** 本机贺卡打印机：设置里选定的，没选或已不存在时用系统默认 */
QString CloudService::cardPrinterName() const
{
    return PrinterEnumerator::preferredName(m_config->cardPrinterName());
}

void CloudService::reportPrintersNow()
{
    reportPrinters();
}

void CloudService::handlePrintJob(const QJsonObject& data)
{
    // 已绑定门店时只打印该门店的任务；branch_id 为 0 是商户级任务（如测试页）
    const quint64 boundBranch = m_config->branchId();
    const quint64 jobBranch = data.value(QStringLiteral("branch_id")).toVariant().toULongLong();
    if (boundBranch > 0 && jobBranch > 0 && jobBranch != boundBranch) {
        emit stateChanged(QStringLiteral("忽略打印任务"),
                          QStringLiteral("任务门店 #%1 与绑定门店 #%2 不一致")
                              .arg(jobBranch)
                              .arg(boundBranch));
        return;
    }

    // 线上字段名沿用 Go 注册表（content_json），本地打印结构使用 content。
    QJsonObject jobObject = data;
    if (data.contains(QStringLiteral("content_json"))) {
        jobObject.insert(QStringLiteral("content"), data.value(QStringLiteral("content_json")));
    }
    PrintJob job = PrintJob::fromJson(jobObject);
    // 贺卡/测试任务未带 config 时用本机样式；带 config 时按预览里的调整出纸
    if (job.templateId.isEmpty() || job.templateId == QLatin1String("card")
        || job.templateId == QLatin1String("test")) {
        if (!job.hasConfig) {
            job.config = m_config->cardConfig();
        }
        if (job.printerName.isEmpty()) {
            job.printerName = cardPrinterName();
        }
    }
    if (job.jobId.isEmpty()) {
        job.jobId = QStringLiteral("job_%1").arg(QDateTime::currentMSecsSinceEpoch());
    }
    const QString jobId = job.jobId;
    m_cloudJobs.insert(jobId);

    emit stateChanged(QStringLiteral("收到打印任务"), job.jobId);
    m_printManager->enqueue(job);
}

void CloudService::onJobFinished(const QString& jobId, bool ok, const QString& message, const QString& printerName)
{
    if (!m_cloudJobs.contains(jobId)) {
        return; // 本地集成任务，不回传云端
    }
    m_cloudJobs.remove(jobId);

    QJsonObject r;
    r.insert(QStringLiteral("job_id"), jobId);
    r.insert(QStringLiteral("ok"), ok);
    r.insert(QStringLiteral("message"), message);
    r.insert(QStringLiteral("printer_name"), printerName);
    // 协议要求毫秒时间戳（uint64），不是 ISO 字符串
    r.insert(QStringLiteral("printed_at"), double(QDateTime::currentMSecsSinceEpoch()));
    m_socket->sendEvent(QStringLiteral("print:result"), r);

    emit stateChanged(ok ? QStringLiteral("打印完成") : QStringLiteral("打印失败"), jobId);
}

bool CloudService::isConnected() const
{
    return m_socket->isConnected();
}

bool CloudService::isLoggedIn() const
{
    return !m_config->token().isEmpty();
}
