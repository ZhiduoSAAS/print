#pragma once

#include <QObject>
#include <QString>

#include "print/CardConfig.h"

// 客户端配置，基于 QSettings（Windows 下存注册表 HKCU\Software\Saimole\ZhiDuoPrintClient）。
// 口令/token 在落盘前用 DPAPI 加密。
class Config : public QObject {
    Q_OBJECT
public:
    explicit Config(QObject* parent = nullptr);

    void load();
    void save();

    QString account() const { return m_account; }
    void setAccount(const QString& v) { m_account = v; }

    QString password() const { return m_password; }
    void setPassword(const QString& v) { m_password = v; }

    QString token() const { return m_token; }
    void setToken(const QString& v) { m_token = v; }

    QString expireAt() const { return m_expireAt; }
    void setExpireAt(const QString& v) { m_expireAt = v; }

    // 本地 HTTPS 监听端口（固定，不可修改；前端脚本/证书域名均依赖 8483）
    static constexpr quint16 kLocalPort = 8483;

    bool autoStart() const { return m_autoStart; }
    void setAutoStart(bool v) { m_autoStart = v; }

    bool autoUpdate() const { return m_autoUpdate; }
    void setAutoUpdate(bool v) { m_autoUpdate = v; }

    bool rememberPassword() const { return m_rememberPassword; }
    void setRememberPassword(bool v) { m_rememberPassword = v; }

    bool autoLogin() const { return m_autoLogin; }
    void setAutoLogin(bool v) { m_autoLogin = v; }

    // 端点（可用 QSettings 覆盖默认值）
    QString apiBaseUrl() const;
    QString wsUrl() const;

    // 证书查询接口（config.env / 环境变量，见 config.example.env）
    QString certQueryBase() const;
    QString certQueryName() const;
    QString certQueryDomain() const;
    QString certQueryKey() const;
    QString updateCheckUrl() const;
    QString fontListUrl() const;

    QString deviceName() const;

    // 绑定门店：一台客户端只服务一个发货门店，0 表示未绑定
    quint64 branchId() const { return m_branchId; }
    void setBranchId(quint64 v) { m_branchId = v; }
    QString branchName() const { return m_branchName; }
    void setBranchName(const QString& v) { m_branchName = v; }
    // 门店列表本地缓存（JSON），打开设置页时先展示缓存再后台刷新
    QString branchCache() const { return m_branchCache; }
    void setBranchCache(const QString& v) { m_branchCache = v; }

    // 贺卡本机样式（唯一来源：贺卡/测试任务都用它，SaaS 只读拉取）
    QString cardPrinterName() const { return m_cardPrinterName; }
    void setCardPrinterName(const QString& v) { m_cardPrinterName = v; }
    QString cardSizeType() const { return m_cardSizeType; }
    void setCardSizeType(const QString& v) { m_cardSizeType = v; }
    const CardConfig& cardConfig() const { return m_cardConfig; }
    void setCardConfig(const CardConfig& c) { m_cardConfig = c; }

private:
    QString m_account;
    QString m_password;
    QString m_token;
    QString m_expireAt;
    bool m_autoStart = false;
    bool m_autoUpdate = true;
    bool m_rememberPassword = true;
    bool m_autoLogin = false;

    quint64 m_branchId = 0;
    QString m_branchName;
    QString m_branchCache;

    QString m_cardPrinterName;
    QString m_cardSizeType = QStringLiteral("90x90");
    CardConfig m_cardConfig;
};
