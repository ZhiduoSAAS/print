#include "update/UpdateService.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QStringList>
#include <QUrl>

namespace {

// 简单三段式版本比较：a > b 返回 1，等于返回 0，小于返回 -1
int compareVersion(const QString& a, const QString& b)
{
    const QStringList pa = a.split(QLatin1Char('.'));
    const QStringList pb = b.split(QLatin1Char('.'));
    const int n = qMax(pa.size(), pb.size());
    for (int i = 0; i < n; ++i) {
        const int na = i < pa.size() ? pa.at(i).toInt() : 0;
        const int nb = i < pb.size() ? pb.at(i).toInt() : 0;
        if (na != nb) {
            return na > nb ? 1 : -1;
        }
    }
    return 0;
}

bool startDetachedWithAppPath(const QString& program, const QStringList& args,
                              const QString& appDir)
{
    // 更新器从临时目录运行时，需要能加载安装目录里的 Qt / OpenSSL 运行库
    QProcess process;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("PATH"),
               appDir + QLatin1Char(';') + env.value(QStringLiteral("PATH")));
    process.setProcessEnvironment(env);
    process.setProgram(program);
    process.setArguments(args);
    process.setWorkingDirectory(appDir);
    return process.startDetached();
}

} // namespace

UpdateService::UpdateService(const QString& checkUrl, const QString& currentVersion, QObject* parent)
    : QObject(parent), m_checkUrl(checkUrl), m_currentVersion(currentVersion)
{
    m_nam = new QNetworkAccessManager(this);
}

void UpdateService::checkForUpdate()
{
    QNetworkRequest req{QUrl(m_checkUrl)};
    req.setRawHeader("Accept", "application/json");
    req.setTransferTimeout(15000);
    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit checkFailed(reply->errorString());
            return;
        }
        const QJsonDocument jsonDocRoot = QJsonDocument::fromJson(reply->readAll());
        const QJsonObject root = jsonDocRoot.object();
        const QJsonObject data = root.value(QStringLiteral("data")).toObject();
        const QString version = data.value(QStringLiteral("version")).toString();
        const QString url = data.value(QStringLiteral("url")).toString();
        const bool force = data.value(QStringLiteral("force_update")).toBool();
        const QString log = data.value(QStringLiteral("update_log")).toString();
        if (version.isEmpty() || url.isEmpty()) {
            emit checkFailed(QStringLiteral("更新接口格式不正确"));
            return;
        }
        if (compareVersion(version, m_currentVersion) > 0) {
            emit updateAvailable(version, log, force);
            QString text = QStringLiteral("当前版本：%1\n最新版本：%2")
                               .arg(m_currentVersion, version);
            if (!log.trimmed().isEmpty()) {
                text += QStringLiteral("\n\n") + log.trimmed();
            }
            if (force) {
                QMessageBox::information(nullptr, QStringLiteral("发现新版本"),
                                         text + QStringLiteral("\n\n将立即更新。"));
            } else {
                const auto answer = QMessageBox::question(
                    nullptr, QStringLiteral("发现新版本"),
                    text + QStringLiteral("\n\n是否立即下载并安装？"),
                    QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
                if (answer != QMessageBox::Yes) {
                    return;
                }
            }
            if (launchUpdater(url, version)) {
                // 更新器已复制到临时目录并启动，等待本进程退出后静默安装
                QCoreApplication::quit();
            } else {
                downloadAndRun(url);
            }
        } else {
            emit noUpdate();
        }
    });
}

bool UpdateService::startUpdateCheck(const QString& checkUrl, const QString& currentVersion,
                                     const QString& ipcName)
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString updater = appDir + QStringLiteral("/ZhiDuoUpdater.exe");
    if (!QFile::exists(updater)) {
        return false;
    }
    const QString temp = QStandardPaths::writableLocation(QStandardPaths::TempLocation)
                         + QStringLiteral("/ZhiDuoUpdater_check_%1.exe")
                               .arg(QCoreApplication::applicationPid());
    QFile::remove(temp);
    if (!QFile::copy(updater, temp)) {
        return false;
    }
    const QStringList args = {
        QStringLiteral("--check-url"), checkUrl,
        QStringLiteral("--current-version"), currentVersion,
        QStringLiteral("--ipc"), ipcName,
        QStringLiteral("--pid"), QString::number(QCoreApplication::applicationPid()),
        QStringLiteral("--exe"), QCoreApplication::applicationFilePath(),
    };
    return startDetachedWithAppPath(temp, args, appDir);
}

bool UpdateService::launchUpdater(const QString& url, const QString& version)
{
    const QString appDir = QCoreApplication::applicationDirPath();
    const QString updater = appDir + QStringLiteral("/ZhiDuoUpdater.exe");
    if (!QFile::exists(updater)) {
        return false;
    }
    const QString temp = QStandardPaths::writableLocation(QStandardPaths::TempLocation)
                         + QStringLiteral("/ZhiDuoUpdater_%1.exe")
                               .arg(QCoreApplication::applicationPid());
    QFile::remove(temp);
    if (!QFile::copy(updater, temp)) {
        emit checkFailed(QStringLiteral("无法准备更新器"));
        return false;
    }
    const QStringList args = {
        QStringLiteral("--url"), url,
        QStringLiteral("--pid"), QString::number(QCoreApplication::applicationPid()),
        QStringLiteral("--exe"), QCoreApplication::applicationFilePath(),
        QStringLiteral("--version"), version,
    };
    const bool started = startDetachedWithAppPath(temp, args, appDir);
    if (!started) {
        emit checkFailed(QStringLiteral("无法启动更新器"));
    }
    return started;
}

void UpdateService::downloadAndRun(const QString& url)
{
    QNetworkRequest req{QUrl(url)};
    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit checkFailed(QStringLiteral("下载失败: %1").arg(reply->errorString()));
            return;
        }
        const QString tmpDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
        const QString path = tmpDir + QStringLiteral("/zhiduo_print_update.exe");
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly)) {
            emit checkFailed(QStringLiteral("无法写入临时文件"));
            return;
        }
        f.write(reply->readAll());
        f.close();
        // 拉起安装器
        QProcess::startDetached(path, {});
    });
}
