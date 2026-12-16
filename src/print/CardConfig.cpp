#include "print/CardConfig.h"

namespace {
double mmDouble(const QJsonValue& v, double fallback)
{
    if (v.isDouble() || v.isString()) {
        const double d = v.toDouble();
        if (d > 0) {
            return d;
        }
    }
    return fallback;
}

double safeDouble(const QJsonValue& v, double fallback)
{
    if (v.isDouble() || v.isString()) {
        return v.toDouble();
    }
    return fallback;
}

// 兼容布尔与数字 0/1、字符串 "1"/"true"
bool boolLike(const QJsonValue& v, bool fallback)
{
    if (v.isBool()) {
        return v.toBool();
    }
    if (v.isDouble()) {
        return v.toInt() != 0;
    }
    if (v.isString()) {
        const QString s = v.toString().trimmed().toLower();
        if (s == QLatin1String("1") || s == QLatin1String("true") || s == QLatin1String("yes")) {
            return true;
        }
        if (s == QLatin1String("0") || s == QLatin1String("false") || s == QLatin1String("no")) {
            return false;
        }
    }
    return fallback;
}
}

CardConfig CardConfig::fromJson(const QJsonObject& o)
{
    CardConfig c;

    // 尺寸：支持三种来源 —— 嵌套 size{w,h}、平铺 width/height、size_type（如 "90x90"）
    const QJsonValue size = o.value(QStringLiteral("size"));
    if (size.isObject()) {
        const QJsonObject s = size.toObject();
        c.widthMm = mmDouble(s.value(QStringLiteral("w")), c.widthMm);
        c.heightMm = mmDouble(s.value(QStringLiteral("h")), c.heightMm);
    }
    c.widthMm = mmDouble(o.value(QStringLiteral("width")), c.widthMm);
    c.heightMm = mmDouble(o.value(QStringLiteral("height")), c.heightMm);

    const QString sizeType = o.value(QStringLiteral("size_type")).toString();
    if (!sizeType.isEmpty() && sizeType != QLatin1String("custom") && sizeType.contains(QLatin1Char('x'))) {
        const QStringList wh = sizeType.split(QLatin1Char('x'));
        if (wh.size() == 2) {
            const double w = wh.at(0).toDouble();
            const double h = wh.at(1).toDouble();
            if (w > 0 && h > 0) {
                c.widthMm = w;
                c.heightMm = h;
            }
        }
    }

    const QString style = o.value(QStringLiteral("card_style")).toString();
    if (!style.isEmpty()) {
        c.cardStyle = style;
    }

    const QString font = o.value(QStringLiteral("font_family")).toString();
    if (!font.isEmpty()) {
        c.fontFamily = font;
    }
    const int fs = o.value(QStringLiteral("font_size")).toInt();
    if (fs > 0) {
        c.fontSizePx = fs;
    }

    const double lh = safeDouble(o.value(QStringLiteral("line_height")), c.lineHeight);
    if (lh > 0) {
        c.lineHeight = lh;
    }

    // 内容间距：支持嵌套 padding{top,bottom,left,right} 与平铺 padding_top/bottom/left/right
    const QJsonValue pad = o.value(QStringLiteral("padding"));
    if (pad.isObject()) {
        const QJsonObject p = pad.toObject();
        c.paddingTop = safeDouble(p.value(QStringLiteral("top")), c.paddingTop);
        c.paddingBottom = safeDouble(p.value(QStringLiteral("bottom")), c.paddingBottom);
        c.paddingLeft = safeDouble(p.value(QStringLiteral("left")), c.paddingLeft);
        c.paddingRight = safeDouble(p.value(QStringLiteral("right")), c.paddingRight);
    }
    c.paddingTop = safeDouble(o.value(QStringLiteral("padding_top")), c.paddingTop);
    c.paddingBottom = safeDouble(o.value(QStringLiteral("padding_bottom")), c.paddingBottom);
    c.paddingLeft = safeDouble(o.value(QStringLiteral("padding_left")), c.paddingLeft);
    c.paddingRight = safeDouble(o.value(QStringLiteral("padding_right")), c.paddingRight);

    if (o.contains(QStringLiteral("filter_special_chars"))) {
        c.filterSpecialChars = boolLike(o.value(QStringLiteral("filter_special_chars")), c.filterSpecialChars);
    }
    return c;
}

PrintJob PrintJob::fromJson(const QJsonObject& o)
{
    PrintJob j;
    j.jobId = o.value(QStringLiteral("job_id")).toString();
    // 本地集成用 printer，云端 print:job 用 printer_name，两者都兼容
    j.printerName = o.value(QStringLiteral("printer")).toString();
    if (j.printerName.isEmpty()) {
        j.printerName = o.value(QStringLiteral("printer_name")).toString();
    }
    j.templateId = o.value(QStringLiteral("template")).toString();
    const int cp = o.value(QStringLiteral("copies")).toInt(1);
    j.copies = cp > 0 ? cp : 1;

    // 配置：优先 content.config 内联，其次顶层 config，其次顶层字段平铺（前端 card.vue 形态）
    const QJsonObject content = o.value(QStringLiteral("content")).toObject();
    QJsonObject cfgObj = o.value(QStringLiteral("config")).toObject();
    j.hasConfig = !cfgObj.isEmpty();
    if (content.contains(QStringLiteral("config"))) {
        cfgObj = content.value(QStringLiteral("config")).toObject();
        j.hasConfig = !cfgObj.isEmpty();
    }
    if (cfgObj.isEmpty()) {
        cfgObj = o; // 无嵌套 config 时，把整个 payload 当配置解析（平铺字段）
        j.hasConfig = o.contains(QStringLiteral("size"))
                      || o.contains(QStringLiteral("size_type"))
                      || o.contains(QStringLiteral("card_style"))
                      || o.contains(QStringLiteral("font_size"));
    }
    j.config = CardConfig::fromJson(cfgObj);

    // HTML 内容：本地接口放顶层，云端任务放 content
    j.html = o.value(QStringLiteral("html")).toString();
    if (content.contains(QStringLiteral("html"))) {
        const QString html = content.value(QStringLiteral("html")).toString();
        if (!html.isEmpty()) {
            j.html = html;
        }
    }

    // 文字行
    QJsonArray linesArr = content.value(QStringLiteral("lines")).toArray();
    if (linesArr.isEmpty()) {
        linesArr = o.value(QStringLiteral("lines")).toArray();
    }
    for (const QJsonValue& v : linesArr) {
        if (v.isObject()) {
            CardLine line;
            line.text = v.toObject().value(QStringLiteral("text")).toString();
            line.align = v.toObject().value(QStringLiteral("align")).toString(QStringLiteral("left"));
            j.lines.append(line);
        } else if (v.isString()) {
            CardLine line;
            line.text = v.toString();
            j.lines.append(line);
        }
    }
    return j;
}

QString filterSpecialChars(const QString& in)
{
    QString out;
    out.reserve(in.size());
    for (const QChar& ch : in) {
        // 保留可打印字符：剔除控制字符、代理对（emoji）、零宽字符等
        const ushort u = ch.unicode();
        if (ch.isSurrogate()) {
            continue;
        }
        if (u < 0x20 || u == 0x200B || u == 0x200C || u == 0x200D || u == 0xFEFF) {
            continue;
        }
        out.append(ch);
    }
    return out;
}

QJsonObject cardConfigWireJson(const CardConfig& c)
{
    QJsonObject size;
    size.insert(QStringLiteral("w"), c.widthMm);
    size.insert(QStringLiteral("h"), c.heightMm);

    QJsonObject padding;
    padding.insert(QStringLiteral("top"), c.paddingTop);
    padding.insert(QStringLiteral("bottom"), c.paddingBottom);
    padding.insert(QStringLiteral("left"), c.paddingLeft);
    padding.insert(QStringLiteral("right"), c.paddingRight);

    QJsonObject o;
    o.insert(QStringLiteral("size"), size);
    o.insert(QStringLiteral("card_style"), c.cardStyle);
    o.insert(QStringLiteral("font_family"), c.fontFamily);
    o.insert(QStringLiteral("font_size"), c.fontSizePx);
    o.insert(QStringLiteral("line_height"), c.lineHeight);
    o.insert(QStringLiteral("padding"), padding);
    o.insert(QStringLiteral("filter_special_chars"), c.filterSpecialChars);
    return o;
}

QJsonObject CardConfig::toJson() const
{
    QJsonObject o;
    o.insert(QStringLiteral("width"), widthMm);
    o.insert(QStringLiteral("height"), heightMm);
    o.insert(QStringLiteral("card_style"), cardStyle);
    o.insert(QStringLiteral("font_family"), fontFamily);
    o.insert(QStringLiteral("font_size"), fontSizePx);
    o.insert(QStringLiteral("line_height"), lineHeight);
    o.insert(QStringLiteral("padding_top"), paddingTop);
    o.insert(QStringLiteral("padding_bottom"), paddingBottom);
    o.insert(QStringLiteral("padding_left"), paddingLeft);
    o.insert(QStringLiteral("padding_right"), paddingRight);
    o.insert(QStringLiteral("filter_special_chars"), filterSpecialChars ? 1 : 0);
    return o;
}
