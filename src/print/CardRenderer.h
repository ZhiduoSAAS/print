#pragma once

#include <utility>

#include <QString>

#include "print/CardConfig.h"

// 贺卡渲染器：QPainter 原生绘制到 QPrinter，精确按 mm 定位。
class CardRenderer {
public:
    // 返回 {ok, message}。阻塞执行（应在工作线程调用）。
    static std::pair<bool, QString> print(const PrintJob& job);
};
