#include "print/PrintManager.h"

#include <QMetaObject>

#include "print/CardRenderer.h"
#include "print/HtmlRenderer.h"

PrintManager::PrintManager(QObject* parent) : QObject(parent)
{
    m_worker = new Worker();
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(m_worker, &Worker::jobFinished, this, &PrintManager::jobFinished);
    connect(m_worker, &Worker::queueChanged, this, &PrintManager::queueChanged);
}

PrintManager::~PrintManager()
{
    stop();
}

void PrintManager::start()
{
    m_thread.start();
}

void PrintManager::stop()
{
    m_thread.quit();
    m_thread.wait();
}

void PrintManager::enqueue(const PrintJob& job)
{
    QMetaObject::invokeMethod(m_worker, "enqueue", Qt::QueuedConnection, Q_ARG(PrintJob, job));
}

int PrintManager::pendingCount() const
{
    return 0; // 由 Worker 通过 queueChanged 通知实际值
}

void PrintManager::Worker::enqueue(const PrintJob& job)
{
    m_queue.enqueue(job);
    emit queueChanged(m_queue.size());
    if (m_busy) {
        return; // 正在打印，稍后由当前循环消费
    }

    m_busy = true;
    while (!m_queue.isEmpty()) {
        const PrintJob current = m_queue.dequeue();
        emit queueChanged(m_queue.size());

        const auto result = current.html.isEmpty() ? CardRenderer::print(current)
                                                   : HtmlRenderer::print(current);
        emit jobFinished(current.jobId, result.first, result.second, current.printerName);
    }
    m_busy = false;
}
