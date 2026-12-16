#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QMetaType>
#include <QString>

// 贺卡配置结构（对齐 card.vue 的 CardConfig）。
struct CardLine {
    QString text;
    QString align = QStringLiteral("left"); // left / center / right
};

struct CardConfig {
    double widthMm = 90.0;
    double heightMm = 90.0;
    // plain / fold_left_right_l / fold_left_right_r / fold_top_bottom_t / fold_top_bottom_b
    QString cardStyle = QStringLiteral("plain");
    QString fontFamily = QStringLiteral("Microsoft YaHei");
    int fontSizePx = 16;
    double lineHeight = 1.5; // 1~3 倍行距
    double paddingTop = 5.0;
    double paddingBottom = 5.0;
    double paddingLeft = 5.0;
    double paddingRight = 5.0;
    bool filterSpecialChars = true;

    static CardConfig fromJson(const QJsonObject& o);
    QJsonObject toJson() const;
};

struct PrintJob {
    QString jobId;
    QString printerName;
    QString templateId;
    int copies = 1;
    CardConfig config;
    // 任务是否带 config；不带时用本机保存的贺卡样式。
    bool hasConfig = false;
    QList<CardLine> lines;
    // 非空时走 HTML 渲染，lines 被忽略；字符串上限受协议字段长度限制。
    QString html;

    static PrintJob fromJson(const QJsonObject& o);
};

// 上报给 SaaS 的样式：字段都在网关共享字典内（size/padding 必须嵌套）。
QJsonObject cardConfigWireJson(const CardConfig& c);

Q_DECLARE_METATYPE(PrintJob)

// 文案过滤：去掉常见无法打印的特殊字符（emoji、零宽等），保留中文/字母/数字/常见标点。
QString filterSpecialChars(const QString& in);
