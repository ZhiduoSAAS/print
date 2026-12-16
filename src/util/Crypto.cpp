#include "util/Crypto.h"

#include <windows.h>
#include <wincrypt.h>

#include <QByteArray>

QString Crypto::protect(const QString& plain)
{
    if (plain.isEmpty()) {
        return QString();
    }

    const QByteArray data = plain.toUtf8();
    DATA_BLOB in;
    in.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(data.data()));
    in.cbData = static_cast<DWORD>(data.size());

    DATA_BLOB out;
    out.pbData = nullptr;
    out.cbData = 0;

    if (!CryptProtectData(&in, L"ZhiDuoPrint", nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &out)) {
        return QString();
    }

    const QByteArray raw(reinterpret_cast<const char*>(out.pbData),
                         static_cast<int>(out.cbData));
    LocalFree(out.pbData);
    return QString::fromLatin1(raw.toBase64());
}

QString Crypto::unprotect(const QString& base64)
{
    if (base64.isEmpty()) {
        return QString();
    }

    const QByteArray raw = QByteArray::fromBase64(base64.toLatin1());
    DATA_BLOB in;
    in.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(raw.data()));
    in.cbData = static_cast<DWORD>(raw.size());

    DATA_BLOB out;
    out.pbData = nullptr;
    out.cbData = 0;

    if (!CryptUnprotectData(&in, nullptr, nullptr, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &out)) {
        return QString();
    }

    const QByteArray plain(reinterpret_cast<const char*>(out.pbData),
                           static_cast<int>(out.cbData));
    LocalFree(out.pbData);
    return QString::fromUtf8(plain);
}
