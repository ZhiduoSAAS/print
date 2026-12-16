#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>

// 本机打印机信息。
struct PrinterInfo {
    QString name;
    bool isDefault = false;
    QString status = QStringLiteral("online"); // online / offline

    QJsonObject toJson() const
    {
        QJsonObject o;
        o.insert(QStringLiteral("name"), name);
        o.insert(QStringLiteral("is_default"), isDefault);
        o.insert(QStringLiteral("status"), status);
        return o;
    }
};

inline QJsonArray printersToJson(const QList<PrinterInfo>& list)
{
    QJsonArray arr;
    for (const PrinterInfo& p : list) {
        arr.append(p.toJson());
    }
    return arr;
}
