#include "print/PrintPage.h"

#include <QDateTime>
#include <QDir>
#include <QPageLayout>
#include <QPageSize>
#include <QPrinter>
#include <QStandardPaths>

#include "print/CardConfig.h"

void setupCardPrinter(QPrinter& printer, const PrintJob& job)
{
    const CardConfig& c = job.config;
    if (job.printerName.contains(QLatin1String("Print to PDF"), Qt::CaseInsensitive)) {
        // “Microsoft Print to PDF”是交互式虚拟打印机；后台线程拿不到另存为对话框，
        // 直接输出到“文档\智朵打印”，避免打印请求永久挂起。
        QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        if (dir.isEmpty()) {
            dir = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
        }
        dir += QStringLiteral("/智朵打印");
        QDir().mkpath(dir);
        const QString path = dir + QStringLiteral("/贺卡_%1.pdf")
                                        .arg(QDateTime::currentDateTime().toString(
                                            QStringLiteral("yyyyMMdd_HHmmss_zzz")));
        printer.setOutputFormat(QPrinter::PdfFormat);
        printer.setOutputFileName(path);
    } else if (!job.printerName.isEmpty()) {
        printer.setPrinterName(job.printerName);
    }
    printer.setPageSize(QPageSize(QSizeF(c.widthMm, c.heightMm), QPageSize::Millimeter,
                                  QString(), QPageSize::ExactMatch));
    printer.setResolution(300);
    printer.setFullPage(true);
    printer.setPageMargins(QMarginsF(0.0, 0.0, 0.0, 0.0), QPageLayout::Millimeter);
    printer.setColorMode(QPrinter::Color);
    printer.setCopyCount(job.copies);
}

QRectF foldContentRect(double width, double height, const QString& style)
{
    if (style == QLatin1String("fold_left_right_l")) {
        return QRectF(width / 2.0, 0.0, width / 2.0, height); // 右半
    }
    if (style == QLatin1String("fold_left_right_r")) {
        return QRectF(0.0, 0.0, width / 2.0, height);         // 左半
    }
    if (style == QLatin1String("fold_top_bottom_t")) {
        return QRectF(0.0, height / 2.0, width, height / 2.0); // 下半
    }
    if (style == QLatin1String("fold_top_bottom_b")) {
        return QRectF(0.0, 0.0, width, height / 2.0);          // 上半
    }
    return QRectF(0.0, 0.0, width, height);
}
