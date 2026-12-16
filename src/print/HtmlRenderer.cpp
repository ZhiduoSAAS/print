#include "print/HtmlRenderer.h"

#include <QFont>
#include <QImage>
#include <QPainter>
#include <QPrinter>
#include <QRegularExpression>
#include <QTextDocument>
#include <QUrl>

#include "print/PrintPage.h"

namespace {

constexpr double kCssDpi = 96.0;

// 只加载内联的 data: 图片：贺卡模板不联网，也不读本地文件。
class HtmlDocument : public QTextDocument {
public:
    using QTextDocument::QTextDocument;

protected:
    QVariant loadResource(int type, const QUrl& name) override
    {
        if (type == QTextDocument::ImageResource) {
            const QString url = name.toString();
            if (url.startsWith(QLatin1String("data:"), Qt::CaseInsensitive)) {
                const int comma = url.indexOf(QLatin1Char(','));
                if (comma > 0
                    && url.left(comma).contains(QLatin1String(";base64"), Qt::CaseInsensitive)) {
                    QByteArray payload = url.mid(comma + 1).toLatin1();
                    if (payload.contains('%')) {
                        payload = QUrl::fromPercentEncoding(payload).toLatin1();
                    }
                    QImage image;
                    if (image.loadFromData(QByteArray::fromBase64(payload))) {
                        return image;
                    }
                }
            }
            return QVariant();
        }
        return QTextDocument::loadResource(type, name);
    }
};

// Qt 富文本引擎不解析 <style> 块；取出后交给 setDefaultStyleSheet，内联样式仍然优先。
QString takeStyleSheets(QString* html)
{
    static const QRegularExpression re(QStringLiteral("<style\\b[^>]*>(.*?)</style\\s*>"),
                                       QRegularExpression::CaseInsensitiveOption
                                           | QRegularExpression::DotMatchesEverythingOption);
    QString css;
    QRegularExpressionMatchIterator it = re.globalMatch(*html);
    while (it.hasNext()) {
        css += it.next().captured(1);
        css += QLatin1Char('\n');
    }
    if (!css.isEmpty()) {
        html->remove(re);
    }
    return css;
}

} // namespace

std::pair<bool, QString> HtmlRenderer::print(const PrintJob& job)
{
    if (job.printerName.contains(QLatin1String("XPS"), Qt::CaseInsensitive)) {
        return { false, QStringLiteral("XPS 虚拟打印机不支持静默打印，请选择实际打印机") };
    }
    if (job.html.trimmed().isEmpty()) {
        return { false, QStringLiteral("HTML 内容为空") };
    }

    QPrinter printer(QPrinter::HighResolution);
    setupCardPrinter(printer, job);

    QPainter painter(&printer);
    if (!painter.isActive()) {
        return { false, QStringLiteral("无法打开打印机: %1").arg(printer.printerName()) };
    }

    const CardConfig& c = job.config;
    const double mmToPx = printer.resolution() / 25.4;
    paint(painter, job.html, c, QSizeF(c.widthMm * mmToPx, c.heightMm * mmToPx),
          printer.resolution());

    painter.end();
    return { true, QString() };
}

void HtmlRenderer::paint(QPainter& painter, const QString& html, const CardConfig& config,
                         const QSizeF& pageSizePx, double dpi)
{
    if (html.isEmpty() || dpi <= 0) {
        return;
    }

    QString markup = html;
    const QString styleSheet = takeStyleSheets(&markup);

    const double mmToPx = dpi / 25.4;
    QRectF content = foldContentRect(pageSizePx.width(), pageSizePx.height(), config.cardStyle);
    content.adjust(config.paddingLeft * mmToPx, config.paddingTop * mmToPx,
                   -config.paddingRight * mmToPx, -config.paddingBottom * mmToPx);
    if (content.width() <= 0 || content.height() <= 0) {
        return;
    }

    const double cssWidth = content.width() * kCssDpi / dpi;
    const double cssHeight = content.height() * kCssDpi / dpi;

    HtmlDocument doc;
    doc.setDocumentMargin(0);
    doc.setDefaultStyleSheet(styleSheet);
    QFont font(QStringLiteral("Microsoft YaHei"));
    font.setPixelSize(16);
    doc.setDefaultFont(font);
    doc.setHtml(markup);
    doc.setTextWidth(cssWidth);
    const double docHeight = doc.size().height();

    painter.save();
    painter.setClipRect(content);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.translate(content.left(), content.top());
    painter.scale(dpi / kCssDpi, dpi / kCssDpi);
    painter.setClipRect(QRectF(0.0, 0.0, cssWidth, cssHeight));
    // 内容短于主面时整体垂直居中，超出则从顶部裁切。
    const double top = docHeight < cssHeight ? (cssHeight - docHeight) / 2.0 : 0.0;
    painter.translate(0.0, top);
    doc.drawContents(&painter, QRectF(0.0, 0.0, cssWidth, docHeight));
    painter.restore();
}
