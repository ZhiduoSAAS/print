#pragma once

#include <QString>

// 开机自启：HKCU\Software\Microsoft\Windows\CurrentVersion\Run
namespace WinAutoStart {
bool setEnabled(bool enable, const QString& appName, const QString& exePath);
bool isEnabled(const QString& appName);
}
