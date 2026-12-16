#pragma once

#include <QString>

// 运行目录下的数据目录：<exe目录>/data
// settings.ini / logs / certs / fonts 都放在这里，便于整个目录备份、迁移。
namespace AppPaths {

QString dataDir();
QString settingsPath();

// 创建 data 目录，并把旧版 %APPDATA%\Saimole\ZhiDuoPrintClient 下的 fonts/certs
// 一次性迁移过来（如果新目录还没有数据）。
void ensureDataDir();

} // namespace AppPaths
