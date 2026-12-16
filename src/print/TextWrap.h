#pragma once

#include <QFontMetricsF>
#include <QList>
#include <QString>
#include <QStringList>
#include <QTextOption>

// 文本排版辅助：预览与实际打印共用，保证两者一致。

// 分词：连续的 ASCII 字母/数字作为一个词，其余字符逐个拆分（中文逐字可断行）。
inline QStringList tokenize(const QString& text)
{
    QStringList tokens;
    QString cur;
    for (const QChar& ch : text) {
        const bool asciiWord = ch.isLetterOrNumber() && ch.unicode() < 128;
        if (asciiWord) {
            cur.append(ch);
        } else {
            if (!cur.isEmpty()) {
                tokens << cur;
                cur.clear();
            }
            tokens << QString(ch);
        }
    }
    if (!cur.isEmpty()) {
        tokens << cur;
    }
    return tokens;
}

// 按最大宽度换行，返回每一行的文本。
inline QList<QString> wrapText(const QString& text, QFontMetricsF& fm, double maxWidth)
{
    QList<QString> result;
    if (text.isEmpty()) {
        result << QStringLiteral("");
        return result;
    }
    const QStringList tokens = tokenize(text);
    QString line;
    for (const QString& tok : tokens) {
        if (line.isEmpty()) {
            line = tok;
            continue;
        }
        const QString candidate = line + tok;
        if (fm.horizontalAdvance(candidate) <= maxWidth) {
            line = candidate;
        } else {
            result << line;
            line = tok;
        }
    }
    if (!line.isEmpty()) {
        result << line;
    }
    return result;
}

// 水平对齐 → Qt 对齐标志。
inline int alignFlag(const QString& align)
{
    if (align == QLatin1String("center")) {
        return Qt::AlignHCenter;
    }
    if (align == QLatin1String("right")) {
        return Qt::AlignRight;
    }
    return Qt::AlignLeft;
}
