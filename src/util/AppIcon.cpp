#include "util/AppIcon.h"

#include <QColor>
#include <QDebug>
#include <QFont>
#include <QIcon>
#include <QLinearGradient>
#include <QPainter>
#include <QPixmap>

namespace {

// 资源缺失时的兜底图标（渐变圆角 + “印”字），避免窗口/托盘出现空白。
QPixmap fallbackPixmap(int size)
{
    QPixmap pm(size, size);
    pm.fill(Qt::transparent);

    QPainter p(&pm);
    p.setRenderHint(QPainter::Antialiasing, true);

    QLinearGradient g(0, 0, 0, size);
    g.setColorAt(0.0, QColor(QStringLiteral("#3B82F6")));
    g.setColorAt(1.0, QColor(QStringLiteral("#1D4ED8")));
    p.setBrush(g);
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(QRectF(0, 0, size, size), size * 0.22, size * 0.22);

    QFont f(QStringLiteral("Microsoft YaHei"));
    f.setPixelSize(int(size * 0.5));
    f.setBold(true);
    p.setFont(f);
    p.setPen(Qt::white);
    p.drawText(QRectF(0, 0, size, size), Qt::AlignCenter, QStringLiteral("印"));
    return pm;
}

} // namespace

QIcon appIcon()
{
    // 项目 logo：resources/logo-108.png（同时编译进 exe 图标 resources/app.ico）
    QIcon icon(QStringLiteral(":/logo-108.png"));
    if (!icon.isNull()) {
        return icon;
    }

    qWarning() << "logo-108.png 资源加载失败，使用兜底图标";
    QIcon fallback;
    const int sizes[] = { 16, 24, 32, 48, 64, 128 };
    for (int s : sizes) {
        fallback.addPixmap(fallbackPixmap(s));
    }
    return fallback;
}
