#include "util/DeviceName.h"

#include <windows.h>

#include <QHostInfo>

QString DeviceName::computerName()
{
    const QString env = qEnvironmentVariable("COMPUTERNAME");
    if (!env.isEmpty()) {
        return env;
    }

    wchar_t buf[MAX_COMPUTERNAME_LENGTH + 1] = { 0 };
    DWORD size = MAX_COMPUTERNAME_LENGTH + 1;
    if (GetComputerNameW(buf, &size)) {
        return QString::fromWCharArray(buf);
    }
    return QHostInfo::localHostName();
}
