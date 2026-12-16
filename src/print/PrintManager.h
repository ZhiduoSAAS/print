#pragma once

#include <QObject>
#include <QQueue>
#include <QString>
#include <QThread>

#include "print/CardConfig.h"

// 串行打印工作线程：维护任务队列，逐个渲染打印。
class PrintManager : public QObject {
    Q_OBJECT
public:
    explicit PrintManager(QObject* parent = nullptr);
    ~PrintManager();

    void start();
    void stop();
    void enqueue(const PrintJob& job);
    int pendingCount() const;

signals:
    void jobFinished(const QString& jobId, bool ok, const QString& message, const QString& printerName);
    void queueChanged(int pending);

private:
    class Worker;
    Worker* m_worker = nullptr;
    QThread m_thread;
};

class PrintManager::Worker : public QObject {
    Q_OBJECT
public slots:
    void enqueue(const PrintJob& job);

signals:
    void jobFinished(const QString& jobId, bool ok, const QString& message, const QString& printerName);
    void queueChanged(int pending);

private:
    QQueue<PrintJob> m_queue;
    bool m_busy = false;
};
