#pragma once

#include <QRectF>
#include <QString>

class QPrinter;
struct PrintJob;

// 贺卡纸张：先设打印机名再设纸张，避免打印机默认 DEVMODE 把纸张打回 A4。
void setupCardPrinter(QPrinter& printer, const PrintJob& job);

// 翻折样式下内容所在的主面，单位为设备像素。
QRectF foldContentRect(double width, double height, const QString& style);
