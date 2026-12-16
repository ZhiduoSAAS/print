#pragma once

#include <QString>

// 日志：qInstallMessageHandler 重定向到按天滚动的文件。
namespace Logger {
void init(const QString& dir);
QString logDir();
}
