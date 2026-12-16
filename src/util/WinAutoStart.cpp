#include "util/WinAutoStart.h"

#include <QDir>
#include <QSettings>

namespace {
const char* kRunKey =
    "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run";
}

bool WinAutoStart::setEnabled(bool enable, const QString& appName, const QString& exePath)
{
    QSettings s(QString::fromLatin1(kRunKey), QSettings::NativeFormat);
    if (enable) {
        // --autostart 让客户端区分“开机自启”和手动启动：配置正常时直接驻留托盘
        const QString cmd = QLatin1Char('"') + QDir::toNativeSeparators(exePath)
                            + QLatin1String("\" --autostart");
        s.setValue(appName, cmd);
    } else {
        s.remove(appName);
    }
    s.sync();
    return s.status() == QSettings::NoError;
}

bool WinAutoStart::isEnabled(const QString& appName)
{
    QSettings s(QString::fromLatin1(kRunKey), QSettings::NativeFormat);
    return s.contains(appName);
}
