// 证书查询签名/AES-GCM 解密测试。夹具由独立 Python 实现生成。

#include <QByteArray>
#include <QString>
#include <cstdio>

#include "local/CertCrypto.h"

namespace {

int g_failures = 0;

void check(bool ok, const char* name, const QString& detail = QString())
{
    if (ok) {
        std::printf("PASS %s\n", name);
        return;
    }
    ++g_failures;
    std::printf("FAIL %s%s%s\n", name, detail.isEmpty() ? "" : " - ",
                detail.toUtf8().constData());
}

} // namespace

int main()
{
    const QString secret = QStringLiteral("test-secret-123");
    const QString domain = QStringLiteral("local.test");
    const QString ts = QStringLiteral("1793664000");
    const QString nonce = QStringLiteral("abc12345");

    check(CertCrypto::signature(secret, domain, ts, nonce)
              == QStringLiteral(
                     "72b7ae2fb530a14224a9a71018131f22f658c206fc8cd07df4c97967ac36757c"),
          "signature");

    const QByteArray payload = QByteArray::fromBase64(QByteArray(
        "AQIDBAUGBwgJCgsM92ubuzJeiovdOQWF7jTfYkzM1Xsobxh7XymNI+TDxFxjCVkOKd09zpEknVBD2EGYKwG9"
        "Lbcy8+8IbtaoPHjnBq+U8RlS1Sh6aQ4PlxbHJo5NtLfduqcSgg6CTvAsgiQKFG3wvtzfWGAlp2qhGAnBgnv"
        "xH3O5APXTigJz"));
    QByteArray plaintext;
    QString error;
    check(CertCrypto::decryptPayload(secret, ts, nonce, payload, &plaintext, &error),
          "decrypt payload", error);
    check(plaintext.contains("\"private_key\":\"KEY-PEM\""), "payload content",
          QString::fromUtf8(plaintext));

    QByteArray ignored;
    check(!CertCrypto::decryptPayload(secret, ts, QStringLiteral("wrong-nonce"), payload,
                                      &ignored, &error),
          "wrong AAD rejected");

    if (g_failures == 0) {
        std::printf("ALL PASS\n");
    } else {
        std::printf("%d FAILURE(S)\n", g_failures);
    }
    return g_failures == 0 ? 0 : 1;
}
