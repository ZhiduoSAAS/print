#include "util/FontInstaller.h"

#include <windows.h>
#include <shlobj.h>

#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QUrl>

#include "util/AppPaths.h"

FontInstaller::FontInstaller(QObject* parent) : QObject(parent)
{
    m_nam = new QNetworkAccessManager(this);
}

void FontInstaller::install(const QString& name, const QString& url)
{
    QString fileName = QUrl(url).fileName();
    if (fileName.isEmpty()) {
        fileName = name + QStringLiteral(".ttf");
    }

    QNetworkRequest req((QUrl(url)));
    req.setRawHeader("Accept", "*/*");
    req.setTransferTimeout(60000);

    QNetworkReply* reply = m_nam->get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply, name, fileName]() {
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            emit finished(name, false, QStringLiteral("下载失败：%1").arg(reply->errorString()));
            return;
        }
        const QByteArray data = reply->readAll();
        if (data.isEmpty()) {
            emit finished(name, false, QStringLiteral("字体文件为空"));
            return;
        }
        installData(name, fileName, data);
    });
}

void FontInstaller::loadCachedFonts()
{
    AppPaths::ensureDataDir();
    QDir dir(AppPaths::dataDir() + QStringLiteral("/fonts"));
    const QStringList files = dir.entryList(
        { QStringLiteral("*.ttf"), QStringLiteral("*.otf"), QStringLiteral("*.ttc") }, QDir::Files);
    for (const QString& file : files) {
        QFontDatabase::addApplicationFont(dir.filePath(file));
    }
}

void FontInstaller::installData(const QString& name, const QString& fileName, const QByteArray& data)
{
    // 1) 写入本程序字体缓存（运行目录 data/fonts，供 AddFontResource 与启动加载）
    const QString dir = AppPaths::dataDir() + QStringLiteral("/fonts");
    QDir().mkpath(dir);
    const QString cachePath = dir + QLatin1Char('/') + fileName;
    {
        QFile f(cachePath);
        if (!f.open(QIODevice::WriteOnly)) {
            emit finished(name, false, QStringLiteral("无法写入字体缓存"));
            return;
        }
        f.write(data);
    }

    // 2) 复制到系统字体目录（持久化；失败则仅当前会话生效）
    QString registerPath = cachePath;
    wchar_t fontsDir[MAX_PATH] = { 0 };
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_FONTS, nullptr, SHGFP_TYPE_CURRENT, fontsDir))) {
        const QString systemPath = QString::fromWCharArray(fontsDir) + QLatin1Char('\\') + fileName;
        QFile::remove(systemPath);
        if (QFile::copy(cachePath, systemPath)) {
            registerPath = systemPath;
        }
    }

    // 3) 注册到当前会话（立即生效）
    const int added = AddFontResourceW(reinterpret_cast<LPCWSTR>(registerPath.utf16()));
    if (added == 0) {
        emit finished(name, false, QStringLiteral("安装失败（错误码 %1）").arg(GetLastError()));
        return;
    }
    PostMessageW(HWND_BROADCAST, WM_FONTCHANGE, 0, 0);

    // 4) 立即加入 Qt 字体库：Qt 不会自动感知 AddFontResource，否则预览/打印仍回退默认字体
    QFontDatabase::addApplicationFont(registerPath);

    emit finished(name, true, QString());
}
