#pragma once

#include <QObject>
#include <QString>

class QNetworkAccessManager;

// 登录服务：POST 登录 SaaS，解析 token/user/expire_at。
class LoginService : public QObject {
    Q_OBJECT
public:
    explicit LoginService(const QString& apiBaseUrl, QObject* parent = nullptr);

    void login(const QString& account, const QString& password);

signals:
    void loginSucceeded(const QString& token, const QString& expireAt, const QString& user);
    void loginFailed(const QString& message);

private:
    QString m_apiBaseUrl;
    QNetworkAccessManager* m_nam = nullptr;
};
