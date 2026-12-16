#include "Config.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>

#include "ConfigFile.h"
#include "util/AppPaths.h"
#include "util/Crypto.h"
#include "util/DeviceName.h"

// CMake 的 ZHIDUO_BUILD_CHANNEL 决定缺省通道：dev → dev-saas，release → saas
#ifndef ZHIDUO_DEFAULT_API_BASE
#define ZHIDUO_DEFAULT_API_BASE "https://saas.zhiduo.net.cn/api"
#endif
#ifndef ZHIDUO_DEFAULT_WS_URL
#define ZHIDUO_DEFAULT_WS_URL "wss://saas.zhiduo.net.cn"
#endif
#ifndef ZHIDUO_DEFAULT_CERT_BASE
#define ZHIDUO_DEFAULT_CERT_BASE "https://saas.zhiduo.net.cn"
#endif

namespace {
const char* kApiBase = ZHIDUO_DEFAULT_API_BASE;
const char* kWsUrl = ZHIDUO_DEFAULT_WS_URL; // Go 网关与 API 同源，路径 /socket
const char* kCertBase = ZHIDUO_DEFAULT_CERT_BASE;
}

Config::Config(QObject* parent) : QObject(parent) {}

void Config::load()
{
    AppPaths::ensureDataDir();
    const QString path = AppPaths::settingsPath();
    const bool firstRun = !QFile::exists(path);
    QSettings s(path, QSettings::IniFormat);
    // 旧版配置在 HKCU 注册表；首次升级时一次性迁移到运行目录 data/settings.ini
    if (firstRun) {
        QSettings legacy;
        const QStringList keys = legacy.allKeys();
        for (const QString& key : keys) {
            s.setValue(key, legacy.value(key));
        }
        s.sync();
    }
    m_account = s.value(QStringLiteral("account")).toString();
    m_password = Crypto::unprotect(s.value(QStringLiteral("password_enc")).toString());
    m_token = Crypto::unprotect(s.value(QStringLiteral("token_enc")).toString());
    m_expireAt = s.value(QStringLiteral("expire_at")).toString();
    m_autoStart = s.value(QStringLiteral("auto_start"), true).toBool();
    // 老版本默认关闭；升级后一次性改为默认开启，之后尊重用户在设置页的选择
    if (!s.value(QStringLiteral("auto_start_default_on_v1"), false).toBool()) {
        m_autoStart = true;
        s.setValue(QStringLiteral("auto_start_default_on_v1"), true);
    }
    m_autoUpdate = s.value(QStringLiteral("auto_update"), true).toBool();
    m_rememberPassword = s.value(QStringLiteral("remember_password"), true).toBool();
    m_autoLogin = s.value(QStringLiteral("auto_login"), false).toBool();
    m_branchId = s.value(QStringLiteral("branch_id"), 0).toULongLong();
    m_branchName = s.value(QStringLiteral("branch_name")).toString();
    m_branchCache = s.value(QStringLiteral("branch_cache")).toString();

    // 贺卡本地样式：单条 JSON 存储（printer / size_type / 尺寸样式等）
    const QString cardJson = s.value(QStringLiteral("card_config")).toString();
    if (cardJson.isEmpty()) {
        // 首次使用：与前端 card.vue 一致的默认值
        m_cardConfig.fontFamily = QStringLiteral("方正字迹-严祖喜行楷简体");
        m_cardConfig.fontSizePx = 22;
        m_cardConfig.paddingTop = 10.0;
        m_cardConfig.paddingBottom = 10.0;
        m_cardConfig.paddingLeft = 10.0;
        m_cardConfig.paddingRight = 10.0;
    } else {
        const QJsonDocument jsonDocO = QJsonDocument::fromJson(cardJson.toUtf8());
        const QJsonObject o = jsonDocO.object();
        m_cardPrinterName = o.value(QStringLiteral("printer")).toString();
        m_cardSizeType = o.value(QStringLiteral("size_type")).toString();
        m_cardConfig = CardConfig::fromJson(o);
        if (m_cardSizeType.isEmpty()) {
            m_cardSizeType = QStringLiteral("90x90");
        }
    }
}

void Config::save()
{
    QSettings s(AppPaths::settingsPath(), QSettings::IniFormat);
    s.setValue(QStringLiteral("account"), m_account);
    s.setValue(QStringLiteral("password_enc"), Crypto::protect(m_password));
    s.setValue(QStringLiteral("token_enc"), Crypto::protect(m_token));
    s.setValue(QStringLiteral("expire_at"), m_expireAt);
    s.setValue(QStringLiteral("auto_start"), m_autoStart);
    s.setValue(QStringLiteral("auto_update"), m_autoUpdate);
    s.setValue(QStringLiteral("remember_password"), m_rememberPassword);
    s.setValue(QStringLiteral("auto_login"), m_autoLogin);
    s.setValue(QStringLiteral("branch_id"), m_branchId);
    s.setValue(QStringLiteral("branch_name"), m_branchName);
    s.setValue(QStringLiteral("branch_cache"), m_branchCache);

    QJsonObject cardObj = m_cardConfig.toJson();
    cardObj.insert(QStringLiteral("size_type"), m_cardSizeType);
    cardObj.insert(QStringLiteral("printer"), m_cardPrinterName);
    s.setValue(QStringLiteral("card_config"),
               QString::fromUtf8(QJsonDocument(cardObj).toJson(QJsonDocument::Compact)));

    s.sync();
}

QString Config::apiBaseUrl() const
{
    QSettings s(AppPaths::settingsPath(), QSettings::IniFormat);
    return s.value(QStringLiteral("endpoint/api_base"), QString::fromLatin1(kApiBase)).toString();
}

QString Config::wsUrl() const
{
    const QString fallback = QString::fromLatin1(kWsUrl);
    QSettings s(AppPaths::settingsPath(), QSettings::IniFormat);
    const QString value = s.value(QStringLiteral("endpoint/ws_url"), fallback).toString();
    // 旧版本指向已下线的 push 域名，迁移到 Go 网关同源地址
    if (value.contains(QStringLiteral("push.zhiduo.net.cn"))) {
        return fallback;
    }
    return value;
}

QString Config::certQueryBase() const
{
    // 与 API 同源，由构建通道决定
    return QString::fromLatin1(kCertBase);
}

QString Config::certQueryName() const
{
    // 证书管理页中的固定证书名
    return QStringLiteral("local-saimole-cn");
}

QString Config::certQueryDomain() const
{
    return ConfigFile::value(QStringLiteral("CERT_DOMAIN"));
}

QString Config::certQueryKey() const
{
    return ConfigFile::value(QStringLiteral("CERT_QUERY_KEY"));
}

QString Config::updateCheckUrl() const
{
    return apiBaseUrl() + QStringLiteral("/print/update");
}

QString Config::fontListUrl() const
{
    return apiBaseUrl() + QStringLiteral("/print/fonts");
}

QString Config::deviceName() const
{
    return DeviceName::computerName();
}
