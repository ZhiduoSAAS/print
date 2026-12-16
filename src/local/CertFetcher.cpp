#include "local/CertFetcher.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QSslCertificate>
#include <QStandardPaths>
#include <QUrl>
#include <QUrlQuery>

#include "Config.h"
#include "local/CertCrypto.h"
#include "util/AppPaths.h"
#include "util/Crypto.h"

namespace {

constexpr int kRefreshBeforeDays = 15;

QString randomNonce()
{
    QByteArray bytes(8, '\0');
    for (int i = 0; i < bytes.size(); ++i) {
        bytes[i] = char(QRandomGenerator::global()->bounded(256));
    }
    return QString::fromLatin1(bytes.toHex());
}

QString ensureTrailingNewline(QString text)
{
    if (!text.endsWith(QLatin1Char('\n'))) {
        text += QLatin1Char('\n');
    }
    return text;
}

} // namespace

CertFetcher::CertFetcher(Config* config, QObject* parent)
    : QObject(parent), m_config(config)
{
    m_nam = new QNetworkAccessManager(this);
}

QString CertFetcher::cacheDir()
{
    return AppPaths::dataDir() + QStringLiteral("/certs");
}

bool CertFetcher::cacheLoadable()
{
    const QString dir = cacheDir();
    const QString certPath = dir + QStringLiteral("/cert.crt");
    const bool hasKey = QFile::exists(dir + QStringLiteral("/private.key.enc"))
                        || QFile::exists(dir + QStringLiteral("/private.key"));
    if (!QFile::exists(certPath) || !hasKey) {
        return false;
    }
    const QList<QSslCertificate> certs = QSslCertificate::fromPath(certPath);
    if (certs.isEmpty() || certs.first().isNull()) {
        return false;
    }
    const QDateTime expiry = certs.first().expiryDate();
    return expiry.isValid() && expiry > QDateTime::currentDateTimeUtc();
}

bool CertFetcher::cacheUsable()
{
    const QString dir = cacheDir();
    const QString certPath = dir + QStringLiteral("/cert.crt");
    if (!cacheLoadable()) {
        return false;
    }
    const QList<QSslCertificate> certs = QSslCertificate::fromPath(certPath);
    const QDateTime expiry = certs.first().expiryDate();
    return expiry > QDateTime::currentDateTimeUtc().addDays(kRefreshBeforeDays);
}

void CertFetcher::refresh()
{
    if (m_inFlight) {
        return;
    }
    if (cacheUsable()) {
        emit finished(true, QStringLiteral("本地证书仍有效"));
        return;
    }

    const QString base = m_config->certQueryBase().trimmed();
    const QString cert = m_config->certQueryName().trimmed();
    const QString domain = m_config->certQueryDomain().trimmed();
    const QString key = m_config->certQueryKey().trimmed();
    if (base.isEmpty() || cert.isEmpty() || domain.isEmpty() || key.isEmpty()) {
        emit finished(false, QStringLiteral("未配置证书查询参数（config.env: CERT_QUERY_BASE / "
                                            "CERT_NAME / CERT_DOMAIN / CERT_QUERY_KEY）"));
        return;
    }

    const QString ts = QString::number(QDateTime::currentSecsSinceEpoch());
    const QString nonce = randomNonce();
    const QString sign = CertCrypto::signature(key, domain, ts, nonce);

    QUrl url(base.endsWith(QLatin1Char('/'))
                 ? base + QStringLiteral("api/tech/cert/query")
                 : base + QStringLiteral("/api/tech/cert/query"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("cert"), cert);
    query.addQueryItem(QStringLiteral("domain"), domain);
    query.addQueryItem(QStringLiteral("ts"), ts);
    query.addQueryItem(QStringLiteral("nonce"), nonce);
    query.addQueryItem(QStringLiteral("sign"), sign);
    url.setQuery(query);

    QNetworkRequest request(url);
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(20000);

    m_inFlight = true;
    QNetworkReply* reply = m_nam->get(request);
    connect(reply, &QNetworkReply::finished, this, [this, reply, ts, nonce]() {
        reply->deleteLater();
        m_inFlight = false;
        if (reply->error() != QNetworkReply::NoError) {
            emit finished(false, QStringLiteral("证书查询失败: %1").arg(reply->errorString()));
            return;
        }
        handleReply(reply, ts, nonce);
    });
}

void CertFetcher::handleReply(QNetworkReply* reply, const QString& ts, const QString& nonce)
{
    const QJsonDocument jsonDocRoot = QJsonDocument::fromJson(reply->readAll());
    const QJsonObject root = jsonDocRoot.object();
    const int code = root.value(QStringLiteral("code")).toInt(-1);
    if (code != 0) {
        emit finished(false, QStringLiteral("证书查询失败(%1): %2")
                                .arg(code)
                                .arg(root.value(QStringLiteral("msg")).toString()));
        return;
    }

    const QJsonObject data = root.value(QStringLiteral("data")).toObject();
    const QString respTs = data.value(QStringLiteral("ts")).toString();
    const QString respNonce = data.value(QStringLiteral("nonce")).toString();
    if ((!respTs.isEmpty() && respTs != ts) || (!respNonce.isEmpty() && respNonce != nonce)) {
        emit finished(false, QStringLiteral("证书响应与请求不匹配"));
        return;
    }
    const QByteArray payload =
        QByteArray::fromBase64(data.value(QStringLiteral("payload")).toString().toLatin1());
    QByteArray plaintext;
    QString error;
    if (!CertCrypto::decryptPayload(m_config->certQueryKey().trimmed(), ts, nonce, payload,
                                    &plaintext, &error)) {
        emit finished(false, error);
        return;
    }
    if (!writeMaterial(plaintext, &error)) {
        emit finished(false, error);
        return;
    }

    const QJsonDocument jsonDocMaterial = QJsonDocument::fromJson(plaintext);

    const QJsonObject material = jsonDocMaterial.object();
    emit finished(true, QStringLiteral("证书已更新，域名 %1，到期 %2")
                            .arg(material.value(QStringLiteral("domain")).toString(),
                                 material.value(QStringLiteral("expires_at")).toString()));
}

bool CertFetcher::writeMaterial(const QByteArray& plaintext, QString* error)
{
    const QJsonDocument jsonDocMaterial = QJsonDocument::fromJson(plaintext);
    const QJsonObject material = jsonDocMaterial.object();
    QString chain = material.value(QStringLiteral("certificate_chain")).toString();
    if (chain.trimmed().isEmpty()) {
        chain = material.value(QStringLiteral("certificate")).toString();
        const QString ca = material.value(QStringLiteral("ca_certificate")).toString();
        if (!ca.trimmed().isEmpty()) {
            chain += QLatin1Char('\n') + ca;
        }
    }
    const QString privateKey = material.value(QStringLiteral("private_key")).toString();
    if (!chain.contains(QLatin1String("BEGIN CERTIFICATE"))
        || !privateKey.contains(QLatin1String("PRIVATE KEY"))) {
        if (error) {
            *error = QStringLiteral("证书响应缺少证书或私钥");
        }
        return false;
    }

    const QList<QSslCertificate> certs = QSslCertificate::fromData(chain.toUtf8());
    if (certs.isEmpty() || certs.first().isNull()) {
        if (error) {
            *error = QStringLiteral("证书链无法解析");
        }
        return false;
    }
    if (certs.first().expiryDate() <= QDateTime::currentDateTimeUtc()) {
        if (error) {
            *error = QStringLiteral("下发证书已过期");
        }
        return false;
    }
    if (!privateKey.contains(QLatin1String("BEGIN"))) {
        if (error) {
            *error = QStringLiteral("私钥格式不正确");
        }
        return false;
    }

    const QString dir = cacheDir();
    if (!QDir().mkpath(dir)) {
        if (error) {
            *error = QStringLiteral("无法创建证书目录: %1").arg(dir);
        }
        return false;
    }

    // 只保留本次下发的文件，避免 CertStore 选到旧证书
    const QStringList old = QDir(dir).entryList(
        { QStringLiteral("*.crt"), QStringLiteral("*.cer"), QStringLiteral("*.pem"),
          QStringLiteral("*.key"), QStringLiteral("*.enc") },
        QDir::Files);
    for (const QString& name : old) {
        QFile::remove(dir + QLatin1Char('/') + name);
    }

    QFile certFile(dir + QStringLiteral("/cert.crt"));
    if (!certFile.open(QIODevice::WriteOnly | QIODevice::Truncate)
        || certFile.write(ensureTrailingNewline(chain).toUtf8()) < 0) {
        if (error) {
            *error = QStringLiteral("写入证书失败");
        }
        return false;
    }
    certFile.close();

#ifdef Q_OS_WIN
    QFile keyFile(dir + QStringLiteral("/private.key.enc"));
    const QString protectedText = Crypto::protect(privateKey);
    if (protectedText.isEmpty()) {
        if (error) {
            *error = QStringLiteral("私钥 DPAPI 加密失败");
        }
        return false;
    }
    const QByteArray protectedKey = protectedText.toUtf8();
    if (!keyFile.open(QIODevice::WriteOnly | QIODevice::Truncate) || keyFile.write(protectedKey) < 0) {
        if (error) {
            *error = QStringLiteral("写入私钥失败");
        }
        return false;
    }
    keyFile.close();
#else
    // macOS：后续改为 Keychain；当前回退为仅当前用户可读的文件
    QFile keyFile(dir + QStringLiteral("/private.key"));
    keyFile.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (!keyFile.open(QIODevice::WriteOnly | QIODevice::Truncate) || keyFile.write(privateKey.toUtf8()) < 0) {
        if (error) {
            *error = QStringLiteral("写入私钥失败");
        }
        return false;
    }
    keyFile.close();
#endif

    QJsonObject meta;
    meta.insert(QStringLiteral("domain"), material.value(QStringLiteral("domain")));
    meta.insert(QStringLiteral("expires_at"), material.value(QStringLiteral("expires_at")));
    meta.insert(QStringLiteral("fingerprint"), material.value(QStringLiteral("fingerprint")));
    meta.insert(QStringLiteral("fetched_at"),
                QDateTime::currentDateTime().toString(Qt::ISODate));
    QFile metaFile(dir + QStringLiteral("/cert.meta.json"));
    if (metaFile.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        metaFile.write(QJsonDocument(meta).toJson(QJsonDocument::Compact));
        metaFile.close();
    }
    return true;
}
