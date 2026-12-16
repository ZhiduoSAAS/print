#pragma once

#include <QObject>
#include <QString>

class QNetworkAccessManager;

// 自动更新：检查更新接口（GET /api/print/update）→ 下载安装包 → 拉起安装。
class UpdateService : public QObject {
    Q_OBJECT
public:
    explicit UpdateService(const QString& checkUrl, const QString& currentVersion,
                           QObject* parent = nullptr);

    void checkForUpdate();

    // 复制独立更新器到临时目录并立即启动检测；更新器负责弹框、关闭客户端、
    // 静默安装和重启。更新器不存在时返回 false，由调用方退化为进程内检查。
    bool startUpdateCheck(const QString& checkUrl, const QString& currentVersion,
                          const QString& ipcName);

signals:
    void updateAvailable(const QString& version, const QString& log, bool forceUpdate);
    void noUpdate();
    void checkFailed(const QString& message);

private:
    void downloadAndRun(const QString& url);
    bool launchUpdater(const QString& url, const QString& version);

    QNetworkAccessManager* m_nam = nullptr;
    QString m_checkUrl;
    QString m_currentVersion;
};
