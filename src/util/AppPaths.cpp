#include "util/AppPaths.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>

namespace {
bool g_migrated = false;

QString legacyAppDataDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
}

void copyDirectory(const QString& from, const QString& to)
{
    QDir source(from);
    if (!source.exists()) {
        return;
    }
    QDir().mkpath(to);
    const QFileInfoList files = source.entryInfoList(QDir::Files | QDir::NoDotAndDotDot);
    for (const QFileInfo& file : files) {
        const QString target = to + QLatin1Char('/') + file.fileName();
        if (!QFile::exists(target)) {
            QFile::copy(file.absoluteFilePath(), target);
        }
    }
    const QStringList dirs = source.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& dir : dirs) {
        copyDirectory(from + QLatin1Char('/') + dir, to + QLatin1Char('/') + dir);
    }
}

} // namespace

namespace AppPaths {

QString dataDir()
{
    return QCoreApplication::applicationDirPath() + QStringLiteral("/data");
}

QString settingsPath()
{
    return dataDir() + QStringLiteral("/settings.ini");
}

void ensureDataDir()
{
    QDir().mkpath(dataDir());
    if (g_migrated) {
        return;
    }
    g_migrated = true;

    const QString legacy = legacyAppDataDir();
    if (legacy.isEmpty()) {
        return;
    }
    const QString target = dataDir();
    if (QDir::cleanPath(legacy) == QDir::cleanPath(target)) {
        return;
    }
    // 旧版字体缓存、证书缓存一次性迁移到运行目录
    for (const QString& sub : { QStringLiteral("fonts"), QStringLiteral("certs") }) {
        const QString from = legacy + QLatin1Char('/') + sub;
        const QString to = target + QLatin1Char('/') + sub;
        if (!QDir(to).exists() || QDir(to).entryList(QDir::Files).isEmpty()) {
            copyDirectory(from, to);
        }
    }
}

} // namespace AppPaths
