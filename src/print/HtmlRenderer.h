#pragma once

#include <QSizeF>
#include <QString>

#include <utility>

#include "print/CardConfig.h"

class QPainter;

// HTML 渲染器：QTextDocument 解析 Qt 富文本子集，按 CSS 96dpi 排版后缩放到打印机分辨率。
class HtmlRenderer {
public:
    // 返回 {ok, message}。阻塞执行（应在工作线程调用）。
    static std::pair<bool, QString> print(const PrintJob& job);

    // 在任意设备上按贺卡版式绘制 HTML，打印与自测共用。
    static void paint(QPainter& painter, const QString& html, const CardConfig& config,
                      const QSizeF& pageSizePx, double dpi);
};
