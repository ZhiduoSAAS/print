#include "net/LoginService.h"

#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>

#include "util/DeviceName.h"

LoginService::LoginService(const QString& apiBaseUrl, QObject* parent)
    : QObject(parent), m_apiBaseUrl(apiBaseUrl)
{
    m_nam = new QNetworkAccessManager(this);
}

void LoginService::login(const QString& account, const QString& password)
{
    QUrl url(m_apiBaseUrl + QStringLiteral("/passport/login"));
    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Accept", "application/json");
    // 无超时会一直停留在“登录中…”：15s 内无数据传输即失败并提示
    req.setTransferTimeout(15000);

    QJsonObject body;
    body.insert(QStringLiteral("account"), account);
    body.insert(QStringLiteral("password"), password);
    body.insert(QStringLiteral("device"), DeviceName::computerName());

    QNetworkReply* reply = m_nam->post(req, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const QByteArray raw = reply->readAll();

        if (reply->error() != QNetworkReply::NoError) {
            qWarning() << "登录请求失败:" << reply->error() << reply->errorString()
                       << "url:" << reply->url().toString();
            emit loginFailed(QStringLiteral("网络错误: %1").arg(reply->errorString()));
            return;
        }

        const QJsonDocument jsonDocRoot = QJsonDocument::fromJson(raw);

        const QJsonObject root = jsonDocRoot.object();
        const int code = root.value(QStringLiteral("code")).toInt();
        if (code != 200 && code != 0) {
            emit loginFailed(root.value(QStringLiteral("msg")).toString(
                root.value(QStringLiteral("message")).toString(QStringLiteral("登录失败"))));
            return;
        }

        const QJsonObject data = root.value(QStringLiteral("data")).toObject();
        const QString token = data.value(QStringLiteral("token")).toString();
        if (token.isEmpty()) {
            // 常见原因：超管/内部账号不允许登录客户端，或账号需要动态验证码。
            // 只记录字段名，不记录 token/密码等值。
            qWarning() << "登录响应缺少 token, need_otp:" << data.value(QStringLiteral("need_otp")).toBool()
                       << "root keys:" << root.keys() << "data keys:" << data.keys();
            const QString msg = root.value(QStringLiteral("msg")).toString();
            emit loginFailed(msg.isEmpty() ? QStringLiteral("您的账号被禁止登录客户端") : msg);
            return;
        }

        const QJsonObject userObject = data.value(QStringLiteral("user")).toObject();
        if (userObject.contains(QStringLiteral("mch_id"))
            && userObject.value(QStringLiteral("mch_id")).toVariant().toLongLong() <= 0) {
            qWarning() << "登录账号没有商户，禁止登录客户端";
            emit loginFailed(QStringLiteral("您的账号被禁止登录客户端"));
            return;
        }

        const QString expireAt = data.value(QStringLiteral("expire_at")).toString();
        // Go 登录结果：user 是对象，账号字段为 username（兼容账号明文/旧字段）
        QString user;
        const QJsonValue userValue = data.value(QStringLiteral("user"));
        if (userValue.isObject()) {
            const QJsonObject userObj = userValue.toObject();
            user = userObj.value(QStringLiteral("username")).toString();
            if (user.isEmpty()) {
                user = userObj.value(QStringLiteral("account")).toString();
            }
        } else {
            user = userValue.toString();
        }
        emit loginSucceeded(token, expireAt, user);
    });
}
