#include "net/BranchService.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>

#include "Config.h"

namespace {
// 服务端只接受 10/20/50/100
constexpr int kPageSize = 100;
}

BranchService::BranchService(const Config* config, QObject* parent)
    : QObject(parent), m_config(config)
{
    m_nam = new QNetworkAccessManager(this);
}

void BranchService::fetch()
{
    // 每次拉取使用新的代次：并发/重复调用只保留最后一次的结果
    ++m_fetchId;
    m_branches.clear();
    m_branchIds.clear();
    fetchPage(1, m_fetchId);
}

void BranchService::fetchPage(int page, quint64 fetchId)
{
    if (fetchId != m_fetchId) {
        return;
    }
    if (!m_config || m_config->token().isEmpty()) {
        emit failed(QStringLiteral("请先登录"));
        return;
    }

    QUrl url(m_config->apiBaseUrl() + QStringLiteral("/branch"));
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("page"), QString::number(page));
    query.addQueryItem(QStringLiteral("pageSize"), QString::number(kPageSize));
    query.addQueryItem(QStringLiteral("status"), QStringLiteral("1"));
    url.setQuery(query);

    QNetworkRequest req(url);
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    req.setRawHeader("Accept", "application/json");
    // API 从 Cookie 取登录 token，客户端没有浏览器的 Cookie，这里手工带上
    req.setRawHeader("Cookie", "token=" + m_config->token().toUtf8());
    req.setTransferTimeout(15000);

    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, page, fetchId]() {
        reply->deleteLater();
        // 已有更新的拉取请求，丢弃本次旧响应，避免列表重复/错乱
        if (fetchId != m_fetchId) {
            return;
        }
        const QByteArray raw = reply->readAll();
        if (reply->error() != QNetworkReply::NoError) {
            emit failed(QStringLiteral("门店加载失败: %1").arg(reply->errorString()));
            return;
        }

        const QJsonObject root = QJsonDocument::fromJson(raw).object();
        const int code = root.value(QStringLiteral("code")).toInt();
        if (code != 200 && code != 0) {
            emit failed(root.value(QStringLiteral("msg")).toString(QStringLiteral("门店加载失败")));
            return;
        }

        const QJsonObject data = root.value(QStringLiteral("data")).toObject();
        const QJsonArray rows = data.value(QStringLiteral("list")).toArray();
        for (const QJsonValue& item : rows) {
            const QJsonObject object = item.toObject();
            BranchOption branch;
            branch.id = object.value(QStringLiteral("id")).toVariant().toULongLong();
            branch.name = object.value(QStringLiteral("name")).toString();
            if (branch.id == 0 || branch.name.isEmpty()) {
                continue;
            }
            // 按门店 ID 去重，分页重叠或重复响应不会产生重复项
            if (m_branchIds.contains(branch.id)) {
                continue;
            }
            m_branchIds.insert(branch.id);
            m_branches.append(branch);
        }

        const int total = data.value(QStringLiteral("total")).toInt();
        if (!rows.isEmpty() && page * kPageSize < total) {
            fetchPage(page + 1, fetchId);
            return;
        }
        emit loaded(m_branches);
    });
}
