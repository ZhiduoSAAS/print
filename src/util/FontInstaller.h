#pragma once

#include <QObject>
#include <QString>

class QNetworkAccessManager;

// 下载并安装字体：下载 → 缓存 → 复制到系统字体目录 → 注册到当前会话（立即生效）。
class FontInstaller : public QObject {
    Q_OBJECT
public:
    explicit FontInstaller(QObject* parent = nullptr);

    // name 为字体族名（用于信号回传与组合框显示）；url 为字体文件下载地址。
    void install(const QString& name, const QString& url);

    // 启动时把 <exe>/data/fonts 下已缓存的字体注册到当前 Qt 会话（无需管理员权限）。
    static void loadCachedFonts();

signals:
    void finished(const QString& name, bool ok, const QString& message);

private:
    void installData(const QString& name, const QString& fileName, const QByteArray& data);

    QNetworkAccessManager* m_nam = nullptr;
};
