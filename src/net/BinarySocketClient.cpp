#include "net/BinarySocketClient.h"

#include <QAbstractSocket>
#include <QDateTime>
#include <QNetworkRequest>
#include <QUrlQuery>
#include <QWebSocket>

#include "net/BinaryProtocol.h"

namespace {
constexpr int kMaxReconnectDelayMs = 60000;
constexpr int kHeartbeatIntervalMs = 30000;
constexpr int kLivenessTimeoutMs = 75000;

bool isAuthFailure(const QString& message)
{
    return message.contains(QLatin1String("401"))
           || message.contains(QLatin1String("unauthorized"), Qt::CaseInsensitive)
           || message.contains(QLatin1String("invalid token"), Qt::CaseInsensitive);
}
} // namespace

BinarySocketClient::BinarySocketClient(QObject* parent) : QObject(parent)
{
    m_socket = new QWebSocket(QString(), QWebSocketProtocol::VersionLatest, this);
    connect(m_socket, &QWebSocket::connected, this, &BinarySocketClient::onSocketConnected);
    connect(m_socket, &QWebSocket::disconnected, this, &BinarySocketClient::onSocketDisconnected);
    connect(m_socket, &QWebSocket::binaryMessageReceived, this,
            &BinarySocketClient::onBinaryMessage);
    connect(m_socket, &QWebSocket::textMessageReceived, this, &BinarySocketClient::onTextMessage);
    connect(m_socket, &QWebSocket::pong, this, &BinarySocketClient::onPong);
    connect(m_socket, QOverload<QAbstractSocket::SocketError>::of(&QWebSocket::error), this,
            [this](QAbstractSocket::SocketError) {
                if (m_connected) {
                    return;
                }
                const QString message = m_socket->errorString();
                emit errorOccurred(message);
                if (isAuthFailure(message) && !m_authFailed) {
                    m_authFailed = true;
                    m_reconnectTimer->stop();
                    emit authenticationFailed();
                }
            });

    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    connect(m_reconnectTimer, &QTimer::timeout, this, [this]() {
        if (!m_connected && !m_manualClose && !m_authFailed) {
            m_socket->open(QNetworkRequest(buildUrl(m_baseUrl)));
        }
    });

    m_heartbeatTimer = new QTimer(this);
    m_heartbeatTimer->setInterval(kHeartbeatIntervalMs);
    connect(m_heartbeatTimer, &QTimer::timeout, this, &BinarySocketClient::sendHeartbeat);

    m_livenessTimer = new QTimer(this);
    m_livenessTimer->setSingleShot(true);
    m_livenessTimer->setInterval(kLivenessTimeoutMs);
    connect(m_livenessTimer, &QTimer::timeout, this, [this]() {
        // 长时间没有任何业务帧或 pong：判定连接僵死，重新握手
        m_socket->abort();
    });
}

BinarySocketClient::~BinarySocketClient()
{
    m_manualClose = true;
    stopTimers();
    // 析构期间不再向外发信号，避免槽函数访问半销毁对象
    m_socket->disconnect(this);
    m_socket->abort();
}

void BinarySocketClient::setToken(const QString& token)
{
    m_token = token;
}

void BinarySocketClient::connectToServer(const QUrl& baseUrl)
{
    m_baseUrl = baseUrl;
    m_manualClose = false;
    m_authFailed = false;
    m_connected = false;
    m_reconnectDelayMs = 1000;
    stopTimers();
    m_reconnectTimer->stop();

    if (m_socket->state() != QAbstractSocket::UnconnectedState) {
        m_socket->abort();
    }
    m_socket->open(QNetworkRequest(buildUrl(m_baseUrl)));
}

void BinarySocketClient::disconnectFromServer()
{
    m_manualClose = true;
    stopTimers();
    m_reconnectTimer->stop();
    m_connected = false;
    m_socket->close();
}

QUrl BinarySocketClient::buildUrl(const QUrl& baseUrl) const
{
    QUrl url = baseUrl;
    QString scheme = url.scheme().toLower();
    if (scheme == QLatin1String("https")) {
        url.setScheme(QStringLiteral("wss"));
    } else if (scheme == QLatin1String("http")) {
        url.setScheme(QStringLiteral("ws"));
    } else if (scheme != QLatin1String("ws") && scheme != QLatin1String("wss")) {
        url.setScheme(QStringLiteral("wss"));
    }

    // 默认网关路径为 /socket；允许配置里显式写全路径。
    if (url.path().isEmpty() || url.path() == QLatin1String("/")) {
        url.setPath(QStringLiteral("/socket"));
    }

    QUrlQuery query;
    query.addQueryItem(QStringLiteral("token"), m_token);
    query.addQueryItem(QStringLiteral("client_type"), QStringLiteral("print"));
    url.setQuery(query);
    return url;
}

void BinarySocketClient::onSocketConnected()
{
    m_connected = true;
    m_reconnectDelayMs = 1000;
    m_heartbeatTimer->start();
    m_livenessTimer->start();
    emit connected();
    sendHeartbeat();
}

void BinarySocketClient::onSocketDisconnected()
{
    const bool wasConnected = m_connected;
    m_connected = false;
    stopTimers();
    if (!m_connected && isAuthFailure(m_socket->errorString())) {
        m_authFailed = true;
    }
    if (wasConnected) {
        emit disconnected();
    }
    scheduleReconnect();
}

void BinarySocketClient::onBinaryMessage(const QByteArray& frame)
{
    // 任何下行帧都说明链路存活
    if (m_connected) {
        m_livenessTimer->start();
    }

    QString event;
    QJsonObject data;
    QString error;
    const BinaryProtocol::DecodeResult result =
        BinaryProtocol::decodeServerFrame(frame, &event, &data, &error);
    if (result == BinaryProtocol::DecodeResult::UnknownEvent) {
        // 网关新增事件：当前客户端不处理，但不能因此断连或报错
        return;
    }
    if (result != BinaryProtocol::DecodeResult::Ok) {
        emit errorOccurred(QStringLiteral("下行协议帧解析失败: %1").arg(error));
        return;
    }
    if (event == QLatin1String("heartbeat")) {
        return;
    }
    if (event == QLatin1String("error")) {
        emit errorOccurred(QStringLiteral("网关错误 %1: %2")
                               .arg(data.value(QStringLiteral("code")).toInt())
                               .arg(data.value(QStringLiteral("message")).toString()));
        return;
    }
    emit eventReceived(event, data);
}

void BinarySocketClient::onTextMessage(const QString& text)
{
    // 服务端只接受 Binary 帧；收到文本说明对端不兼容，直接报错并重连
    Q_UNUSED(text);
    emit errorOccurred(QStringLiteral("网关返回了文本帧，协议不匹配"));
    m_socket->abort();
}

void BinarySocketClient::onPong()
{
    if (m_connected) {
        m_livenessTimer->start();
    }
}

void BinarySocketClient::sendHeartbeat()
{
    if (!m_connected) {
        return;
    }
    QJsonObject fields;
    fields.insert(QStringLiteral("request_id"), nextRequestId());
    fields.insert(QStringLiteral("at"), double(QDateTime::currentMSecsSinceEpoch()));
    if (!sendEvent(QStringLiteral("print:heartbeat"), fields)) {
        m_socket->abort();
    }
}

bool BinarySocketClient::sendEvent(const QString& event, const QJsonObject& fields)
{
    QString error;
    const QByteArray frame = BinaryProtocol::encodeEvent(event, fields, &error);
    if (frame.isEmpty()) {
        emit errorOccurred(QStringLiteral("上行协议帧编码失败: %1").arg(error));
        return false;
    }
    if (m_socket->state() != QAbstractSocket::ConnectedState) {
        return false;
    }
    m_socket->sendBinaryMessage(frame);
    return true;
}

void BinarySocketClient::scheduleReconnect()
{
    if (m_manualClose || m_authFailed || m_reconnectTimer->isActive()) {
        return;
    }
    m_reconnectTimer->start(m_reconnectDelayMs);
    m_reconnectDelayMs = qMin(m_reconnectDelayMs * 2, kMaxReconnectDelayMs);
}

void BinarySocketClient::stopTimers()
{
    m_heartbeatTimer->stop();
    m_livenessTimer->stop();
}

QString BinarySocketClient::nextRequestId()
{
    static quint64 counter = 0;
    ++counter;
    return QStringLiteral("req_%1_%2")
        .arg(QDateTime::currentMSecsSinceEpoch())
        .arg(counter);
}
