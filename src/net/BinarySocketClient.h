#pragma once

#include <QJsonObject>
#include <QObject>
#include <QTimer>
#include <QUrl>

class QWebSocket;

// 原生 WebSocket 客户端：连接 Go 网关 /socket，使用二进制协议 v2。
// 握手凭据放在查询参数（token、client_type=print），业务帧全部为 Binary；
// 应用层心跳为 print:heartbeat，用于续期服务端 90 秒的客户端登记 TTL。
class BinarySocketClient : public QObject {
    Q_OBJECT
public:
    explicit BinarySocketClient(QObject* parent = nullptr);
    ~BinarySocketClient() override;

    void setToken(const QString& token);
    void connectToServer(const QUrl& baseUrl);
    void disconnectFromServer();
    bool isConnected() const { return m_connected; }

    // 发送一条已注册的上行事件；未连接或编码失败返回 false。
    bool sendEvent(const QString& event, const QJsonObject& fields);

signals:
    void connected();
    void disconnected();
    void eventReceived(const QString& event, const QJsonObject& data);
    void errorOccurred(const QString& message);
    // 握手返回 401 / invalid token：token 已失效，调用方应重新登录
    void authenticationFailed();

private:
    void onSocketConnected();
    void onSocketDisconnected();
    void onBinaryMessage(const QByteArray& frame);
    void onTextMessage(const QString& text);
    void onPong();
    void sendHeartbeat();
    void scheduleReconnect();
    void stopTimers();

    QUrl buildUrl(const QUrl& baseUrl) const;
    static QString nextRequestId();

    QWebSocket* m_socket = nullptr;
    QTimer* m_reconnectTimer = nullptr;
    QTimer* m_heartbeatTimer = nullptr;
    QTimer* m_livenessTimer = nullptr;

    QUrl m_baseUrl;
    QString m_token;
    bool m_connected = false;
    bool m_manualClose = false;
    bool m_authFailed = false;
    int m_reconnectDelayMs = 1000;
};
