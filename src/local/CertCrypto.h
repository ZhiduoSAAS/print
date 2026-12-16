#pragma once

#include <QByteArray>
#include <QString>

// 证书查询接口的签名与载荷解密（与 Go src/saas/system/tech/cert_query.go 对齐）：
// sign = HMAC-SHA256(查询密钥, domain + "\n" + ts + "\n" + nonce) 的十六进制
// payload = Base64(IV(12) + AES-256-GCM(JSON))，密钥 = SHA-256(查询密钥)
// AAD = ts + "." + nonce
namespace CertCrypto {

QString signature(const QString& secret, const QString& domain, const QString& ts,
                  const QString& nonce);

bool decryptPayload(const QString& secret, const QString& ts, const QString& nonce,
                    const QByteArray& payload, QByteArray* plaintext, QString* error);

} // namespace CertCrypto
