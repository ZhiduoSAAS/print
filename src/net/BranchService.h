#pragma once

#include <QList>
#include <QObject>
#include <QSet>
#include <QString>

class Config;
class QNetworkAccessManager;

// 发货门店选项：客户端只允许绑定其中一家。
struct BranchOption {
    quint64 id = 0;
    QString name;
};

// 门店服务：用登录 token 分页拉取当前账号的发货门店列表。
class BranchService : public QObject {
    Q_OBJECT
public:
    explicit BranchService(const Config* config, QObject* parent = nullptr);

    void fetch();

signals:
    void loaded(const QList<BranchOption>& branches);
    void failed(const QString& message);

private:
    void fetchPage(int page, quint64 fetchId);

    const Config* m_config = nullptr;
    QNetworkAccessManager* m_nam = nullptr;
    QList<BranchOption> m_branches;
    QSet<quint64> m_branchIds;
    // 并发刷新时只采用最后一次请求的结果
    quint64 m_fetchId = 0;
};
