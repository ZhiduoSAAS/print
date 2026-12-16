#include "local/CertCrypto.h"

#include <QCryptographicHash>
#include <QMessageAuthenticationCode>

#include <openssl/evp.h>

namespace CertCrypto {
namespace {

constexpr int kIvSize = 12;
constexpr int kTagSize = 16;

} // namespace

QString signature(const QString& secret, const QString& domain, const QString& ts,
                  const QString& nonce)
{
    const QByteArray message = (domain + QLatin1Char('\n') + ts + QLatin1Char('\n') + nonce)
                                   .toUtf8();
    return QString::fromLatin1(
        QMessageAuthenticationCode::hash(message, secret.toUtf8(),
                                         QCryptographicHash::Sha256)
            .toHex());
}

bool decryptPayload(const QString& secret, const QString& ts, const QString& nonce,
                    const QByteArray& payload, QByteArray* plaintext, QString* error)
{
    if (payload.size() < kIvSize + kTagSize) {
        if (error) {
            *error = QStringLiteral("证书载荷长度不足");
        }
        return false;
    }

    const QByteArray key =
        QCryptographicHash::hash(secret.toUtf8(), QCryptographicHash::Sha256);
    const QByteArray aad = (ts + QLatin1Char('.') + nonce).toUtf8();
    const QByteArray iv = payload.left(kIvSize);
    const QByteArray ciphertext = payload.mid(kIvSize);
    const int cipherBytes = ciphertext.size() - kTagSize;

    EVP_CIPHER_CTX* ctx = EVP_CIPHER_CTX_new();
    if (ctx == nullptr) {
        if (error) {
            *error = QStringLiteral("无法创建解密上下文");
        }
        return false;
    }

    bool ok = false;
    QByteArray out(cipherBytes + 16, '\0');
    int len = 0;
    int total = 0;

    do {
        if (EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) != 1) {
            break;
        }
        if (EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, kIvSize, nullptr) != 1) {
            break;
        }
        if (EVP_DecryptInit_ex(ctx, nullptr, nullptr,
                               reinterpret_cast<const unsigned char*>(key.constData()),
                               reinterpret_cast<const unsigned char*>(iv.constData()))
            != 1) {
            break;
        }
        if (!aad.isEmpty()
            && EVP_DecryptUpdate(ctx, nullptr, &len,
                                 reinterpret_cast<const unsigned char*>(aad.constData()),
                                 aad.size())
                   != 1) {
            break;
        }
        if (EVP_DecryptUpdate(ctx, reinterpret_cast<unsigned char*>(out.data()), &len,
                              reinterpret_cast<const unsigned char*>(ciphertext.constData()),
                              cipherBytes)
            != 1) {
            break;
        }
        total = len;
        if (EVP_CIPHER_CTX_ctrl(
                ctx, EVP_CTRL_GCM_SET_TAG, kTagSize,
                const_cast<char*>(ciphertext.constData()) + cipherBytes)
            != 1) {
            break;
        }
        if (EVP_DecryptFinal_ex(ctx, reinterpret_cast<unsigned char*>(out.data()) + total,
                                &len)
            != 1) {
            if (error) {
                *error = QStringLiteral("证书载荷校验失败（密钥或 AAD 不匹配）");
            }
            break;
        }
        total += len;
        out.truncate(total);
        if (plaintext) {
            *plaintext = out;
        }
        ok = true;
    } while (false);

    EVP_CIPHER_CTX_free(ctx);
    return ok;
}

} // namespace CertCrypto
