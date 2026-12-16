#pragma once

#include <QString>

// Windows DPAPI 加解密，用于本地存储口令/token。
// 失败时返回空字符串。
namespace Crypto {
QString protect(const QString& plain);
QString unprotect(const QString& base64);
}
