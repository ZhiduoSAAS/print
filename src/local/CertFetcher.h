#pragma once

#include <QObject>
#include <QString>

class Config;
class QNetworkAccessManager;
class QNetworkReply;

// 从技术中心证书接口拉取本地 HTTPS 证书：
// GET {CERT_QUERY_BASE}/api/tech/cert/query?cert=&domain=&ts=&nonce=&sign=
// 成功后把证书链写入用户配置目录，私钥用 DPAPI 加密保存，供 CertStore 加载。
class CertFetcher : public QObject {
    Q_OBJECT
public:
    explicit CertFetcher(Config* config, QObject* parent = nullptr);

    // 异步刷新；缓存仍有效时直接返回成功，不发请求。
    void refresh();

    // 用户配置目录下的证书缓存目录。
    static QString cacheDir();

    // 缓存存在且证书尚未过期（可立即加载）。
    static bool cacheLoadable();

    // 缓存存在、距到期超过 15 天且私钥完整（无需刷新）。
    static bool cacheUsable();

signals:
    void finished(bool ok, const QString& message);

private:
    void handleReply(QNetworkReply* reply, const QString& ts, const QString& nonce);
    bool writeMaterial(const QByteArray& plaintext, QString* error);

    Config* m_config = nullptr;
    QNetworkAccessManager* m_nam = nullptr;
    bool m_inFlight = false;
};
