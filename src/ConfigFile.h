#pragma once

#include <QString>

// 本地运行配置（域名、证书查询密钥等）：优先环境变量，其次 config.env。
// config.env 不进入 Git，仓库只保留 config.example.env 模板。
namespace ConfigFile {

// 启动时调用一次；依次查找 <exe>/config.env、%PROGRAMDATA%/ZhiDuoPrint/config.env、
// 用户配置目录/config.env，读到第一个存在的文件。
void load();

// 环境变量优先于文件；都没有时返回 fallback。
QString value(const QString& key, const QString& fallback = QString());

// 实际加载的文件路径（未加载则返回空），用于日志。
QString sourcePath();

} // namespace ConfigFile
