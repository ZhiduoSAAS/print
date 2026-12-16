#pragma once

#include "print/PrinterInfo.h"

class PrinterEnumerator {
public:
    static QList<PrinterInfo> enumerate();
    // 设置里选定的打印机若已不存在，回退系统默认；都取不到时返回原值。
    static QString preferredName(const QString& saved);
};
