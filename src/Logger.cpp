#include "Logger.h"

#include <cstdio>

#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QTextStream>

namespace {

QMutex g_mutex;
QString g_dir;
QFile g_file;

QString levelName(QtMsgType type)
{
    switch (type) {
    case QtDebugMsg:    return QStringLiteral("DEBUG");
    case QtInfoMsg:     return QStringLiteral("INFO");
    case QtWarningMsg:  return QStringLiteral("WARN");
    case QtCriticalMsg: return QStringLiteral("ERROR");
    case QtFatalMsg:    return QStringLiteral("FATAL");
    }
    return QStringLiteral("INFO");
}

void ensureFile()
{
    const QString date = QDate::currentDate().toString(QStringLiteral("yyyyMMdd"));
    static QString currentDate;
    if (currentDate == date && g_file.isOpen()) {
        return;
    }
    g_file.close();
    currentDate = date;
    QDir().mkpath(g_dir);
    g_file.setFileName(g_dir + QStringLiteral("/app_") + date + QStringLiteral(".log"));
    g_file.open(QIODevice::Append | QIODevice::Text);
}

void messageHandler(QtMsgType type, const QMessageLogContext&, const QString& msg)
{
    QMutexLocker locker(&g_mutex);
    const QString ts =
        QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"));
    const QString line =
        QStringLiteral("[%1][%2] %3\n").arg(ts, levelName(type), msg);

    ensureFile();
    if (g_file.isOpen()) {
        g_file.write(line.toUtf8());
        g_file.flush();
    }
    // 同时输出到 stderr（GUI 程序不可见，但便于附加控制台调试）
    std::fprintf(stderr, "%s", line.toUtf8().constData());
}

} // namespace

void Logger::init(const QString& dir)
{
    g_dir = dir;
    qInstallMessageHandler(messageHandler);
}

QString Logger::logDir()
{
    return g_dir;
}
