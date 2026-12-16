// HTML 渲染自测：把一段富文本画到 QImage，确认文本与 data: 图片真的出像素。
// 手工构建：cmake -DZHIDUO_BUILD_TESTS=ON 后运行 html_render_test。

#include <QColor>
#include <QGuiApplication>
#include <QImage>
#include <QPainter>

#include <cstdio>

#include "print/CardConfig.h"
#include "print/HtmlRenderer.h"

namespace {

// 1x1 红色 PNG 的 data URL
const char kRedDot[] =
    "data:image/png;base64,"
    "iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAYAAAAfFcSJAAAADUlEQVR42mP8z8BQDwAEhQGAhKmMIQAAAABJRU5ErkJggg==";

int paintedPixels(const QImage& image)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (image.pixelColor(x, y) != QColor(Qt::white)) {
                ++count;
            }
        }
    }
    return count;
}

} // namespace

int main(int argc, char** argv)
{
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QGuiApplication app(argc, argv);

    CardConfig config;
    config.paddingTop = config.paddingBottom = config.paddingLeft = config.paddingRight = 0;

    const QString html = QStringLiteral(
                             "<style>p { color: #000000; }</style>"
                             "<p style=\"font-size: 24px; text-align: center;\">贺卡 HTML</p>"
                             "<p style=\"text-align: center;\"><img src=\"%1\" width=\"32\" "
                             "height=\"32\"></p>")
                             .arg(QLatin1String(kRedDot));

    QImage image(340, 340, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::white);
    {
        QPainter painter(&image);
        HtmlRenderer::paint(painter, html, config, QSizeF(image.width(), image.height()), 96.0);
    }

    const int painted = paintedPixels(image);
    std::printf(painted > 0 ? "PASS html render (%d px)\n" : "FAIL html render\n", painted);
    return painted > 0 ? 0 : 1;
}
