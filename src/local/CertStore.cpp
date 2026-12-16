#include "local/CertStore.h"

#include <QDir>
#include <QFile>

#include "util/Crypto.h"

bool CertStore::reload()
{
    m_cert = QSslCertificate();
    m_key = QSslKey();
    m_chain.clear();

    QDir dir(m_dir);
    if (!dir.exists()) {
        return false;
    }

    const QStringList crtFiles = dir.entryList({ QStringLiteral("*.crt"), QStringLiteral("*.cer"),
                                                 QStringLiteral("*.pem") }, QDir::Files);
    const QStringList keyFiles = dir.entryList({ QStringLiteral("*.key") }, QDir::Files);
    const QStringList encKeyFiles = dir.entryList({ QStringLiteral("*.key.enc") }, QDir::Files);
    if (crtFiles.isEmpty() || (keyFiles.isEmpty() && encKeyFiles.isEmpty())) {
        return false;
    }

    const QString certPath = dir.filePath(crtFiles.first());
    const QList<QSslCertificate> certs = QSslCertificate::fromPath(certPath);
    if (certs.isEmpty()) {
        return false;
    }
    m_cert = certs.first();
    for (int i = 1; i < certs.size(); ++i) {
        m_chain.append(certs.at(i));
    }

    QByteArray keyPem;
    if (!keyFiles.isEmpty()) {
        QFile kf(dir.filePath(keyFiles.first()));
        if (!kf.open(QIODevice::ReadOnly)) {
            return false;
        }
        keyPem = kf.readAll();
    } else {
#ifdef Q_OS_WIN
        QFile kf(dir.filePath(encKeyFiles.first()));
        if (!kf.open(QIODevice::ReadOnly)) {
            return false;
        }
        // DPAPI 密文（Base64 文本），解密后得到 PEM
        keyPem = Crypto::unprotect(QString::fromUtf8(kf.readAll())).toUtf8();
#else
        return false;
#endif
        if (keyPem.isEmpty()) {
            return false;
        }
    }

    m_key = QSslKey(keyPem, QSsl::Rsa, QSsl::Pem, QSsl::PrivateKey);
    if (m_key.isNull()) {
        m_key = QSslKey(keyPem, QSsl::Ec, QSsl::Pem, QSsl::PrivateKey);
    }
    return isValid();
}
