#ifndef OUTBOX_H
#define OUTBOX_H

#include <QByteArray>
#include <QMutex>
#include <QMutexLocker>

// ---------------------------------------------------------------------------
// 跨线程发送缓冲区。
//
// 服务器主线程（ChatRoom）只负责把待发送字节 post() 进来，
// 工作线程（SessionWorker）在自己的事件循环里定时 takePending() 取走并写入
// QTcpSocket。这样 socket 的写操作始终发生在创建它的线程里，主线程从不直接
// 触碰 QTcpSocket，也不需要跨线程调用工作对象。
//
// requestClose() 只表示“不再接收新数据”，已排队的字节仍会被工作线程发完；
// 工作线程通过 isDrained() 判断是否已经发完并可以退出。
// ---------------------------------------------------------------------------
class Outbox
{
public:
    Outbox() = default;

    void post(const QByteArray &data)
    {
        QMutexLocker locker(&m_mutex);
        if (m_closing)
            return;
        m_buffer.append(data);
    }

    QByteArray takePending()
    {
        QMutexLocker locker(&m_mutex);
        QByteArray data;
        data.swap(m_buffer);
        return data;
    }

    void requestClose()
    {
        QMutexLocker locker(&m_mutex);
        m_closing = true;
    }

    bool isClosing() const
    {
        QMutexLocker locker(&m_mutex);
        return m_closing;
    }

    bool isDrained() const
    {
        QMutexLocker locker(&m_mutex);
        return m_closing && m_buffer.isEmpty();
    }

    int pendingBytes() const
    {
        QMutexLocker locker(&m_mutex);
        return m_buffer.size();
    }

private:
    mutable QMutex m_mutex;
    QByteArray m_buffer;
    bool m_closing = false;
};

#endif // OUTBOX_H
