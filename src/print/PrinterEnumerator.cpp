#include "print/PrinterEnumerator.h"

#include <windows.h>
#include <winspool.h>

#include <QByteArray>

QString PrinterEnumerator::preferredName(const QString& saved)
{
    QString fallback;
    for (const PrinterInfo& printer : enumerate()) {
        if (!saved.isEmpty() && printer.name == saved) {
            return saved;
        }
        if (fallback.isEmpty() && printer.isDefault) {
            fallback = printer.name;
        }
    }
    return fallback.isEmpty() ? saved : fallback;
}

QList<PrinterInfo> PrinterEnumerator::enumerate()
{
    QList<PrinterInfo> result;

    const DWORD flags = PRINTER_ENUM_LOCAL | PRINTER_ENUM_CONNECTIONS;
    const DWORD level = 2;
    DWORD needed = 0;
    DWORD count = 0;

    EnumPrintersW(flags, nullptr, level, nullptr, 0, &needed, &count);
    if (needed == 0) {
        return result;
    }

    QByteArray buf(static_cast<int>(needed), Qt::Uninitialized);
    PRINTER_INFO_2W* info = reinterpret_cast<PRINTER_INFO_2W*>(buf.data());
    if (!EnumPrintersW(flags, nullptr, level, reinterpret_cast<LPBYTE>(info), needed, &needed, &count)) {
        return result;
    }

    for (DWORD i = 0; i < count; ++i) {
        PrinterInfo p;
        p.name = QString::fromWCharArray(info[i].pPrinterName);
        p.isDefault = (info[i].Attributes & PRINTER_ATTRIBUTE_DEFAULT) != 0;
        p.status = (info[i].Status & PRINTER_STATUS_OFFLINE) != 0
                       ? QStringLiteral("offline")
                       : QStringLiteral("online");
        result.append(p);
    }
    return result;
}
