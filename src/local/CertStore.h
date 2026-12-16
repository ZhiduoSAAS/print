#pragma once

#include <QList>
#include <QSslCertificate>
#include <QSslKey>
#include <QString>

// 证书存储：加载本地证书链 + PKCS#8 私钥；支持后续服务器下发后热更新。
class CertStore {
public:
    void setCertDir(const QString& dir) { m_dir = dir; }

    // 重新加载目录下的证书与私钥；返回是否加载成功。
    bool reload();

    bool isValid() const { return !m_cert.isNull() && !m_key.isNull(); }
    QSslCertificate localCertificate() const { return m_cert; }
    QSslKey privateKey() const { return m_key; }
    QList<QSslCertificate> chain() const { return m_chain; }

private:
    QString m_dir;
    QSslCertificate m_cert;
    QSslKey m_key;
    QList<QSslCertificate> m_chain;
};
