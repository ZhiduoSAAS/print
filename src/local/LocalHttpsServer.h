#pragma once

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QTcpServer>

#include <functional>
#include <utility>

#include "print/CardConfig.h"

class QSslSocket;
class CertStore;

// 本地 HTTPS 服务器（类 LODOP），监听 127.0.0.1，端口可配置。
// 提供 /status /printers /print.js /print 等接口，供浏览器注入集成。
// 直接继承 QTcpServer 并 override incomingConnection()，用裸 fd 交给 QSslSocket，
// 避免 QTcpSocket/QSslSocket 双重 socket notifier 导致 TLS 握手卡住。
class LocalHttpsServer : public QTcpServer {
    Q_OBJECT
public:
    explicit LocalHttpsServer(QObject* parent = nullptr);

    void setCertStore(CertStore* store) { m_certStore = store; }
    // /status 里带出本机贺卡样式与默认打印机，供 SaaS 页面读取
    void setCardInfoProvider(std::function<QJsonObject()> provider) { m_cardInfo = std::move(provider); }

    bool start(quint16 port);
    void stop();

signals:
    // 收到 /print 请求（App 连接到此信号转发给 PrintManager）
    void printRequested(const PrintJob& job);
    void listenFailed(const QString& message);

public slots:
    // PrintManager 打印完成回调
    void onPrintFinished(const QString& jobId, bool ok, const QString& message);

protected:
    void incomingConnection(qintptr socketDescriptor) override;

private:
    void onReadyRead(QSslSocket* ssl);
    void handleRequest(QSslSocket* ssl, const QByteArray& raw);

    void respondJson(QSslSocket* ssl, const QByteArray& json, int status = 200);
    void respondScript(QSslSocket* ssl);
    void respondNotFound(QSslSocket* ssl);

    CertStore* m_certStore = nullptr;
    std::function<QJsonObject()> m_cardInfo;
    QHash<QString, QList<std::function<void(bool, const QString&)>>> m_pending;
    QHash<QSslSocket*, QByteArray> m_recv;
};
