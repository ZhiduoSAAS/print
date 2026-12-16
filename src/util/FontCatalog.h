#pragma once

#include <QString>

// 服务器下发的字体条目（GET /api/print/fonts）。
struct HandwritingFont {
    QString name;    // 字体族名
    QString url;     // 字体文件下载地址
    qint64 size = 0; // 文件大小（字节）
};
