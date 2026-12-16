#include "print/CardRenderer.h"
#include "print/PrintPage.h"
#include "print/TextWrap.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QPrinter>
#include <QRectF>
#include <QStringList>

std::pair<bool, QString> CardRenderer::print(const PrintJob& job)
{
    if (job.printerName.contains(QLatin1String("XPS"), Qt::CaseInsensitive)) {
        return { false, QStringLiteral("XPS 虚拟打印机不支持静默打印，请选择实际打印机") };
    }
    const CardConfig& c = job.config;

    QPrinter printer(QPrinter::HighResolution);
    setupCardPrinter(printer, job);

    QPainter painter(&printer);
    if (!painter.isActive()) {
        return { false, QStringLiteral("无法打开打印机: %1").arg(printer.printerName()) };
    }

    const double mmToPx = printer.resolution() / 25.4;
    const double pageW = c.widthMm * mmToPx;
    const double pageH = c.heightMm * mmToPx;

    QRectF content = foldContentRect(pageW, pageH, c.cardStyle);
    content.adjust(c.paddingLeft * mmToPx, c.paddingTop * mmToPx,
                   -c.paddingRight * mmToPx, -c.paddingBottom * mmToPx);

    QFont font(c.fontFamily);
    font.setPointSizeF(c.fontSizePx * 72.0 / 96.0);
    painter.setFont(font);
    QFontMetricsF fm(font, &printer);

    const double lineHeightPx = fm.lineSpacing() * c.lineHeight;

    // 展开换行后的行 + 各自的水平对齐
    struct DrawLine {
        QString text;
        int flag;
    };
    QList<DrawLine> drawLines;
    for (const CardLine& line : job.lines) {
        const QString text = c.filterSpecialChars ? filterSpecialChars(line.text) : line.text;
        const QList<QString> wrapped = wrapText(text, fm, content.width());
        for (const QString& seg : wrapped) {
            drawLines.append({ seg, alignFlag(line.align) });
        }
    }

    if (drawLines.isEmpty()) {
        drawLines.append({ QStringLiteral(""), Qt::AlignLeft });
    }

    const double blockHeight = drawLines.size() * lineHeightPx;
    double top = content.top() + (content.height() - blockHeight) / 2.0; // 垂直居中
    if (top < content.top()) {
        top = content.top();
    }

    for (const DrawLine& dl : drawLines) {
        painter.drawText(QRectF(content.left(), top, content.width(), lineHeightPx),
                         Qt::AlignVCenter | Qt::TextSingleLine | dl.flag, dl.text);
        top += lineHeightPx;
    }

    painter.end();
    return { true, QString() };
}
