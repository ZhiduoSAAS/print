#include "local/LocalHttpsServer.h"

#include <QDateTime>
#include <QFile>
#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPointer>
#include <QSslSocket>
#include <QTcpSocket>

#include <memory>

#include "local/CertStore.h"
#include "print/PrinterEnumerator.h"

LocalHttpsServer::LocalHttpsServer(QObject* parent) : QTcpServer(parent) {}

bool LocalHttpsServer::start(quint16 port)
{
    if (isListening()) {
        close();
    }
    if (!listen(QHostAddress::LocalHost, port)) {
        emit listenFailed(errorString());
        return false;
    }
    return true;
}

void LocalHttpsServer::stop()
{
    close();
}

void LocalHttpsServer::incomingConnection(qintptr socketDescriptor)
{
    QSslSocket* ssl = new QSslSocket(this);
    ssl->setSocketDescriptor(socketDescriptor);

    if (m_certStore && m_certStore->isValid()) {
        // 完整证书链（叶子 + 中间 + 根），顺序必须叶子在前，否则浏览器无法构建信任链
        QList<QSslCertificate> fullChain;
        fullChain << m_certStore->localCertificate();
        fullChain << m_certStore->chain();
        ssl->setLocalCertificateChain(fullChain);
        ssl->setPrivateKey(m_certStore->privateKey());
    }

    connect(ssl, &QSslSocket::encrypted, this, [this, ssl]() {
        connect(ssl, &QSslSocket::readyRead, this, [this, ssl]() { onReadyRead(ssl); });
        if (ssl->bytesAvailable() > 0) {
            onReadyRead(ssl);
        }
    });
    connect(ssl, &QSslSocket::disconnected, this, [this, ssl]() {
        m_recv.remove(ssl);
        ssl->deleteLater();
    });
    connect(ssl, QOverload<const QList<QSslError>&>::of(&QSslSocket::sslErrors),
            this, [ssl](const QList<QSslError>& errors) {
                for (const QSslError& e : errors) {
                    qWarning() << "TLS 握手错误:" << e.errorString();
                }
                ssl->ignoreSslErrors(); // 本地回环，客户端可忽略证书校验
            });
    connect(ssl, QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
            this, [ssl](QAbstractSocket::SocketError) {
                qWarning() << "TLS socket 错误:" << ssl->errorString();
            });

    // 本地回环接口不做双向认证；否则浏览器会弹出“选择客户端证书”
    ssl->setPeerVerifyMode(QSslSocket::VerifyNone);
    ssl->startServerEncryption();
}

void LocalHttpsServer::onReadyRead(QSslSocket* ssl)
{
    // 累积到按连接缓冲区，避免 TCP 分段导致请求头/body 被截断
    QByteArray& buf = m_recv[ssl];
    buf += ssl->readAll();

    const int headerEnd = buf.indexOf("\r\n\r\n");
    if (headerEnd < 0) {
        if (buf.size() > 65536) {
            ssl->disconnectFromHost();
        }
        return;
    }

    int contentLength = 0;
    const QByteArray headers = buf.left(headerEnd);
    for (const QByteArray& line : headers.split('\n')) {
        const int colon = line.indexOf(':');
        if (colon < 0) {
            continue;
        }
        const QByteArray name = line.left(colon).trimmed().toLower();
        if (name == "content-length") {
            contentLength = line.mid(colon + 1).trimmed().toInt();
        }
    }
    const int total = headerEnd + 4 + contentLength;
    if (buf.size() < total) {
        return; // body 未收全
    }

    const QByteArray raw = buf.left(total);
    buf.remove(0, total);
    // 不在 QSslSocket::readyRead 信号栈里直接解析/打印：排队到事件循环，
    // 避免打印对话框或 socket 状态变化造成信号重入、内存状态被破坏。
    QPointer<QSslSocket> guard(ssl);
    QMetaObject::invokeMethod(this, [this, guard, raw]() {
        if (guard) {
            handleRequest(guard.data(), raw);
        }
    }, Qt::QueuedConnection);
}

void LocalHttpsServer::handleRequest(QSslSocket* ssl, const QByteArray& raw)
{
    const int firstLineEnd = raw.indexOf("\r\n");
    if (firstLineEnd < 0) {
        respondNotFound(ssl);
        return;
    }
    const QByteArray requestLine = raw.left(firstLineEnd);
    const QList<QByteArray> parts = requestLine.split(' ');
    if (parts.size() < 2) {
        respondNotFound(ssl);
        return;
    }
    const QByteArray method = parts.at(0);
    QString path = QString::fromUtf8(parts.at(1));
    const int queryIdx = path.indexOf(QLatin1Char('?'));
    if (queryIdx >= 0) {
        path = path.left(queryIdx);
    }

    // CORS 预检
    if (method == "OPTIONS") {
        respondJson(ssl, QByteArray(), 204);
        return;
    }

    if (path == QLatin1String("/status")) {
        QJsonObject o;
        o.insert(QStringLiteral("app"), QStringLiteral("智朵软联打印客户端"));
        o.insert(QStringLiteral("version"), QStringLiteral("1.0.0"));
        o.insert(QStringLiteral("running"), true);
        o.insert(QStringLiteral("printers"), PrinterEnumerator::enumerate().size());
        o.insert(QStringLiteral("connected"), true);
        if (m_cardInfo) {
            const QJsonObject info = m_cardInfo();
            o.insert(QStringLiteral("config"), info.value(QStringLiteral("config")));
            o.insert(QStringLiteral("printer_name"), info.value(QStringLiteral("printer_name")));
        }
        respondJson(ssl, QJsonDocument(o).toJson(QJsonDocument::Compact));
        return;
    }

    if (path == QLatin1String("/printers")) {
        respondJson(ssl, QJsonDocument(printersToJson(PrinterEnumerator::enumerate()))
                             .toJson(QJsonDocument::Compact));
        return;
    }

    if (path == QLatin1String("/print.js")) {
        respondScript(ssl);
        return;
    }

    if (path == QLatin1String("/print") && method == "POST") {
        const int headerEnd = raw.indexOf("\r\n\r\n");
        const QByteArray body = raw.mid(headerEnd + 4);
        // 必须让 QJsonDocument 活到对象使用结束；直接对临时文档取 object() 可能引用已释放数据
        const QJsonDocument doc = QJsonDocument::fromJson(body);
        const QJsonObject o = doc.object();

        PrintJob job = PrintJob::fromJson(o);
        if (job.jobId.isEmpty()) {
            job.jobId = QStringLiteral("local_%1").arg(QDateTime::currentMSecsSinceEpoch());
        }

        // 浏览器可能先超时/断开：打印完成时 socket 可能已释放或仍处于断开状态，
        // QPointer + 断连标记 + 连接状态三重判断，避免写失效的 TLS socket。
        QPointer<QSslSocket> socket(ssl);
        auto alive = std::make_shared<bool>(true);
        connect(ssl, &QSslSocket::disconnected, ssl, [alive]() { *alive = false; });
        m_pending[job.jobId].append([socket, alive](bool ok, const QString& message) {
            if (!socket || !*alive || socket->state() != QAbstractSocket::ConnectedState) {
                return;
            }
            QJsonObject r;
            r.insert(QStringLiteral("ok"), ok);
            r.insert(QStringLiteral("message"), message);
            const QByteArray json = QJsonDocument(r).toJson(QJsonDocument::Compact);
            socket->write("HTTP/1.1 200 OK\r\n"
                          "Content-Type: application/json; charset=utf-8\r\n"
                          "Access-Control-Allow-Origin: *\r\n"
                          "Connection: close\r\n"
                          "Content-Length: " + QByteArray::number(json.size()) + "\r\n\r\n");
            socket->write(json);
            socket->disconnectFromHost();
        });
        emit printRequested(job);
        return;
    }

    respondNotFound(ssl);
}

void LocalHttpsServer::onPrintFinished(const QString& jobId, bool ok, const QString& message)
{
    auto it = m_pending.find(jobId);
    if (it == m_pending.end()) {
        return;
    }
    const QList<std::function<void(bool, const QString&)>> callbacks = it.value();
    m_pending.erase(it);
    for (const auto& cb : callbacks) {
        cb(ok, message);
    }
}

void LocalHttpsServer::respondJson(QSslSocket* ssl, const QByteArray& json, int status)
{
    const QByteArray body = json.isEmpty() ? QByteArray("{}") : json;
    const QByteArray statusLine = status == 204 ? QByteArray("HTTP/1.1 204 No Content\r\n")
                                                : QByteArray("HTTP/1.1 200 OK\r\n");
    QByteArray resp = statusLine;
    resp += "Content-Type: application/json; charset=utf-8\r\n"
            "Access-Control-Allow-Origin: *\r\n"
            "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
            "Access-Control-Allow-Headers: Content-Type\r\n"
            "Connection: close\r\n";
    if (status != 204) {
        resp += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
    }
    resp += "\r\n";
    if (status != 204) {
        resp += body;
    }
    ssl->write(resp);
    ssl->disconnectFromHost();
}

void LocalHttpsServer::respondScript(QSslSocket* ssl)
{
    QByteArray script;
    QFile f(QStringLiteral(":/print.js"));
    if (f.open(QIODevice::ReadOnly)) {
        script = f.readAll();
    }
    QByteArray resp = "HTTP/1.1 200 OK\r\n"
                      "Content-Type: application/javascript; charset=utf-8\r\n"
                      "Access-Control-Allow-Origin: *\r\n"
                      "Connection: close\r\n"
                      "Content-Length: " + QByteArray::number(script.size()) + "\r\n\r\n";
    resp += script;
    ssl->write(resp);
    ssl->disconnectFromHost();
}

void LocalHttpsServer::respondNotFound(QSslSocket* ssl)
{
    const QByteArray body = "{\"ok\":false,\"message\":\"not found\"}";
    QByteArray resp = "HTTP/1.1 404 Not Found\r\n"
                      "Content-Type: application/json; charset=utf-8\r\n"
                      "Access-Control-Allow-Origin: *\r\n"
                      "Connection: close\r\n"
                      "Content-Length: " + QByteArray::number(body.size()) + "\r\n\r\n";
    resp += body;
    ssl->write(resp);
    ssl->disconnectFromHost();
}
