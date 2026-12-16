#include "ConfigFile.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QHash>
#include <QStandardPaths>
#include <QStringList>
#include <QTextStream>

namespace ConfigFile {
namespace {

QHash<QString, QString> g_values;
QString g_source;

QStringList candidatePaths()
{
    QStringList paths;
    const QString appDir = QCoreApplication::applicationDirPath();
    if (!appDir.isEmpty()) {
        paths << appDir + QStringLiteral("/config.env");
    }
    const QString programData = qEnvironmentVariable("PROGRAMDATA");
    if (!programData.isEmpty()) {
        paths << programData + QStringLiteral("/ZhiDuoPrint/config.env");
    }
    const QString userConfig =
        QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (!userConfig.isEmpty()) {
        paths << userConfig + QStringLiteral("/config.env");
    }
    return paths;
}

QString stripValue(QString value)
{
    value = value.trimmed();
    if (value.size() >= 2
        && ((value.startsWith(QLatin1Char('"')) && value.endsWith(QLatin1Char('"')))
            || (value.startsWith(QLatin1Char('\'')) && value.endsWith(QLatin1Char('\''))))) {
        value = value.mid(1, value.size() - 2);
    }
    return value;
}

void parseFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return;
    }
    QTextStream in(&file);
    in.setCodec("UTF-8");
    while (!in.atEnd()) {
        QString line = in.readLine().trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#'))
            || line.startsWith(QLatin1Char(';'))) {
            continue;
        }
        const int sep = line.indexOf(QLatin1Char('='));
        if (sep <= 0) {
            continue;
        }
        const QString key = line.left(sep).trimmed();
        if (key.isEmpty()) {
            continue;
        }
        g_values.insert(key, stripValue(line.mid(sep + 1)));
    }
    g_source = path;
}

} // namespace

void load()
{
    g_values.clear();
    g_source.clear();
    const QStringList paths = candidatePaths();
    for (const QString& path : paths) {
        if (QFile::exists(path)) {
            parseFile(path);
            break;
        }
    }
}

QString value(const QString& key, const QString& fallback)
{
    const QByteArray envName = key.toUtf8();
    if (qEnvironmentVariableIsSet(envName.constData())) {
        const QString env = qEnvironmentVariable(envName.constData());
        if (!env.trimmed().isEmpty()) {
            return env.trimmed();
        }
    }
    const auto it = g_values.constFind(key);
    if (it != g_values.constEnd() && !it.value().isEmpty()) {
        return it.value();
    }
    return fallback;
}

QString sourcePath()
{
    return g_source;
}

} // namespace ConfigFile
