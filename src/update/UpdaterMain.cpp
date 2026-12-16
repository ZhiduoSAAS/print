// 独立更新器：
//   --check-url <url> 立即检测更新 → 弹确认框 → 让运行中的客户端正常退出
//   → 下载安装包 → /S 静默安装 → 重启客户端
// 客户端启动时把本程序复制到临时目录并拉起，避免安装包覆盖正在运行的更新器。

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>

#ifdef Q_OS_WIN
#include <windows.h>
#include <shellapi.h>
#endif

namespace {

QString g_logPath;

void logLine(const QString& message)
{
    if (g_logPath.isEmpty()) {
        return;
    }
    QFile file(g_logPath);
    if (file.open(QIODevice::Append | QIODevice::Text)) {
        file.write(QStringLiteral("[%1] %2\n")
                       .arg(QDateTime::currentDateTime().toString(
                                QStringLiteral("yyyy-MM-dd HH:mm:ss")),
                            message)
                       .toUtf8());
    }
}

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

bool waitForProcess(qint64 pid, int timeoutMs)
{
#ifdef Q_OS_WIN
    if (pid <= 0) {
        return true;
    }
    HANDLE handle = OpenProcess(SYNCHRONIZE, FALSE, static_cast<DWORD>(pid));
    if (handle == nullptr) {
        return true; // 已经退出
    }
    logLine(QStringLiteral("等待客户端退出，pid=%1").arg(pid));
    const bool exited = WaitForSingleObject(handle, timeoutMs) == WAIT_OBJECT_0;
    CloseHandle(handle);
    return exited;
#else
    Q_UNUSED(pid)
    Q_UNUSED(timeoutMs)
    return true;
#endif
}

bool requestClientQuit(const QString& ipcName, qint64 pid)
{
    if (ipcName.isEmpty()) {
        return waitForProcess(pid, 15000);
    }
    QLocalSocket socket;
    socket.connectToServer(ipcName);
    if (!socket.waitForConnected(3000)) {
        logLine(QStringLiteral("连接客户端退出通道失败: %1").arg(socket.errorString()));
        return waitForProcess(pid, 3000);
    }
    socket.write("quit\n");
    socket.waitForBytesWritten(2000);
    socket.waitForDisconnected(5000);
    return waitForProcess(pid, 15000);
}

bool fetchUpdate(const QString& checkUrl, QString* version, QString* url, bool* force,
                 QString* updateLog, QString* error)
{
    QNetworkAccessManager nam;
    QNetworkRequest request{QUrl(checkUrl)};
    request.setRawHeader("Accept", "application/json");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(20000);
    QNetworkReply* reply = nam.get(request);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();

    const bool ok = reply->error() == QNetworkReply::NoError;
    const QByteArray raw = reply->readAll();
    const QString message = reply->errorString();
    reply->deleteLater();
    if (!ok) {
        *error = message;
        return false;
    }
    const QJsonDocument jsonDoc = QJsonDocument::fromJson(raw);
    const QJsonObject data = jsonDoc.object().value(QStringLiteral("data")).toObject();
    *version = data.value(QStringLiteral("version")).toString().trimmed();
    *url = data.value(QStringLiteral("url")).toString().trimmed();
    *force = data.value(QStringLiteral("force_update")).toBool();
    *updateLog = data.value(QStringLiteral("update_log")).toString();
    if (version->isEmpty() || url->isEmpty()) {
        *error = QStringLiteral("更新接口未配置版本或安装包地址");
        return false;
    }
    return true;
}

bool confirmUpdate(const QString& currentVersion, const QString& latestVersion,
                   const QString& updateLog, bool force)
{
#ifdef Q_OS_WIN
    QString text = QStringLiteral("当前版本：%1\n最新版本：%2")
                       .arg(currentVersion, latestVersion);
    if (!updateLog.trimmed().isEmpty()) {
        text += QStringLiteral("\n\n") + updateLog.trimmed();
    }
    text += force ? QStringLiteral("\n\n将立即更新。")
                  : QStringLiteral("\n\n是否立即下载并安装？");
    const UINT flags = MB_TOPMOST | MB_SETFOREGROUND
                       | (force ? (MB_OK | MB_ICONINFORMATION)
                                : (MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON1));
    const int result = MessageBoxW(nullptr, reinterpret_cast<LPCWSTR>(text.utf16()),
                                   L"发现新版本", flags);
    return force || result == IDYES;
#else
    Q_UNUSED(currentVersion)
    Q_UNUSED(latestVersion)
    Q_UNUSED(updateLog)
    Q_UNUSED(force)
    return false;
#endif
}

bool downloadFile(const QString& url, const QString& target, QString* error)
{
    QNetworkAccessManager nam;
    QNetworkRequest request{QUrl(url)};
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);
    request.setTransferTimeout(120000);
    QNetworkReply* reply = nam.get(request);
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    loop.exec();

    const bool ok = reply->error() == QNetworkReply::NoError;
    const QByteArray data = reply->readAll();
    const QString message = reply->errorString();
    reply->deleteLater();
    if (!ok) {
        *error = message;
        return false;
    }
    if (data.isEmpty()) {
        *error = QStringLiteral("下载内容为空");
        return false;
    }
    QFile file(target);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        *error = QStringLiteral("无法写入临时文件");
        return false;
    }
    file.write(data);
    file.close();
    return true;
}

bool runInstallerSilently(const QString& installer, const QString& workingDir, QString* error)
{
#ifdef Q_OS_WIN
    const std::wstring file = QDir::toNativeSeparators(installer).toStdWString();
    const std::wstring dir = QDir::toNativeSeparators(workingDir).toStdWString();

    SHELLEXECUTEINFOW sei = {};
    sei.cbSize = sizeof(sei);
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = L"runas";
    sei.lpFile = file.c_str();
    sei.lpParameters = L"/S";
    sei.lpDirectory = dir.c_str();
    sei.nShow = SW_HIDE;

    logLine(QStringLiteral("启动静默安装: %1 /S").arg(installer));
    if (!ShellExecuteExW(&sei)) {
        *error = QStringLiteral("启动安装程序失败，错误码 %1").arg(GetLastError());
        return false;
    }
    if (sei.hProcess != nullptr) {
        WaitForSingleObject(sei.hProcess, INFINITE);
        DWORD code = 0;
        GetExitCodeProcess(sei.hProcess, &code);
        CloseHandle(sei.hProcess);
        if (code != 0) {
            *error = QStringLiteral("安装程序退出码 %1").arg(code);
            return false;
        }
    }
    return true;
#else
    Q_UNUSED(installer)
    Q_UNUSED(workingDir)
    *error = QStringLiteral("当前平台不支持静默更新");
    return false;
#endif
}

void startClient(const QString& exePath)
{
#ifdef Q_OS_WIN
    if (!QFile::exists(exePath)) {
        logLine(QStringLiteral("重启失败，找不到客户端: %1").arg(exePath));
        return;
    }
    const std::wstring file = QDir::toNativeSeparators(exePath).toStdWString();
    const std::wstring dir =
        QDir::toNativeSeparators(QFileInfo(exePath).absolutePath()).toStdWString();
    ShellExecuteW(nullptr, L"open", file.c_str(), nullptr, dir.c_str(), SW_SHOWNORMAL);
    logLine(QStringLiteral("已重启客户端: %1").arg(exePath));
#else
    Q_UNUSED(exePath)
#endif
}

} // namespace

int main(int argc, char* argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName(QStringLiteral("ZhiDuoPrintUpdater"));

    QCommandLineParser parser;
    parser.addHelpOption();
    const QCommandLineOption checkUrlOption(QStringLiteral("check-url"),
                                            QStringLiteral("更新检查接口"), QStringLiteral("url"));
    const QCommandLineOption currentVersionOption(QStringLiteral("current-version"),
                                                  QStringLiteral("当前版本"), QStringLiteral("version"));
    const QCommandLineOption ipcOption(QStringLiteral("ipc"),
                                       QStringLiteral("客户端退出 IPC 名称"), QStringLiteral("name"));
    const QCommandLineOption urlOption(QStringLiteral("url"),
                                       QStringLiteral("直接安装的安装包地址"), QStringLiteral("url"));
    const QCommandLineOption pidOption(QStringLiteral("pid"),
                                       QStringLiteral("等待退出的客户端进程 ID"), QStringLiteral("pid"));
    const QCommandLineOption exeOption(QStringLiteral("exe"),
                                       QStringLiteral("安装完成后重启的客户端路径"), QStringLiteral("exe"));
    const QCommandLineOption versionOption(QStringLiteral("version"),
                                           QStringLiteral("直接安装的目标版本"), QStringLiteral("version"));
    parser.addOptions({ checkUrlOption, currentVersionOption, ipcOption, urlOption, pidOption,
                        exeOption, versionOption });
    parser.process(app);

    const QString checkUrl = parser.value(checkUrlOption).trimmed();
    const QString currentVersion = parser.value(currentVersionOption).trimmed();
    const QString ipcName = parser.value(ipcOption).trimmed();
    QString url = parser.value(urlOption).trimmed();
    QString version = parser.value(versionOption).trimmed();
    const QString exePath = parser.value(exeOption).trimmed();
    const qint64 pid = parser.value(pidOption).trimmed().toLongLong();

    // 日志放在客户端安装目录的 data/logs（本程序通常从临时目录运行）
    QString dataRoot = QCoreApplication::applicationDirPath();
    if (!exePath.isEmpty()) {
        dataRoot = QFileInfo(exePath).absolutePath();
    }
    QDir().mkpath(dataRoot + QStringLiteral("/data/logs"));
    g_logPath = dataRoot + QStringLiteral("/data/logs/updater_%1.log")
                              .arg(QDate::currentDate().toString(QStringLiteral("yyyyMMdd")));

    logLine(QStringLiteral("更新器启动，check=%1 current=%2 url=%3")
                .arg(checkUrl, currentVersion, url));
    if (exePath.isEmpty()) {
        logLine(QStringLiteral("缺少 --exe 参数，退出"));
        return 1;
    }

    if (!checkUrl.isEmpty()) {
        QString error;
        bool force = false;
        QString updateLog;
        QString latestVersion;
        QString installerUrl;
        if (!fetchUpdate(checkUrl, &latestVersion, &installerUrl, &force, &updateLog, &error)) {
            logLine(QStringLiteral("检查更新失败: %1").arg(error));
            return 1;
        }
        if (compareVersion(latestVersion, currentVersion) <= 0) {
            logLine(QStringLiteral("当前已是最新版本 %1").arg(currentVersion));
            return 0;
        }
        if (!confirmUpdate(currentVersion, latestVersion, updateLog, force)) {
            logLine(QStringLiteral("用户取消更新"));
            return 0;
        }
        if (!requestClientQuit(ipcName, pid)) {
            logLine(QStringLiteral("客户端未能退出，取消本次更新"));
            MessageBoxW(nullptr, L"请先退出客户端后再更新。", L"更新已取消",
                        MB_OK | MB_ICONWARNING | MB_TOPMOST);
            return 1;
        }
        url = installerUrl;
        version = latestVersion;
    } else {
        waitForProcess(pid, 180000);
    }

    const QString tempDir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    const QString installer =
        tempDir + QStringLiteral("/zhiduo_update_%1_%2.exe")
                      .arg(version.isEmpty() ? QStringLiteral("latest") : version)
                      .arg(QDateTime::currentMSecsSinceEpoch());

    QString error;
    logLine(QStringLiteral("开始下载安装包"));
    if (!downloadFile(url, installer, &error)) {
        logLine(QStringLiteral("下载失败: %1").arg(error));
        startClient(exePath);
        return 1;
    }
    logLine(QStringLiteral("下载完成: %1").arg(installer));

    if (!runInstallerSilently(installer, QFileInfo(exePath).absolutePath(), &error)) {
        logLine(QStringLiteral("静默安装失败: %1").arg(error));
        startClient(exePath);
        return 1;
    }

    logLine(QStringLiteral("安装完成，准备重启客户端"));
    startClient(exePath);
    return 0;
}
