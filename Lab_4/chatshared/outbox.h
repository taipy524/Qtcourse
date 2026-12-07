#ifndef OUTBOX_H
#define OUTBOX_H

#include <QByteArray>
#include <QMutex>
#include <QMutexLocker>
#include <QSemaphore>

// ---------------------------------------------------------------------------
// 跨线程发送缓冲区。
//
// 服务器主线程（ChatRoom）只负责把待发送字节 post() 进来，
// 工作线程（SessionWorker）在自己的事件循环里定时 takePending() 取走并写入
// QTcpSocket。这样 socket 的写操作始终发生在创建它的线程里，主线程从不直接
// 触碰 QTcpSocket，也不需要跨线程调用工作对象。
//
// 同步方式：
//   * QMutex 保护字节缓冲区；
//   * QSemaphore 作为“可写槽位”计数器做背压：最多允许 MaxFrames 条报文排队，
//     队列积压（客户端长期不读）时 post() 返回 false，由服务器主动断开该客户端。
//
// requestClose() 只表示“不再接收新数据”，已排队的字节仍会被工作线程发完；
// 工作线程通过 isDrained() 判断是否已经发完并可以退出。
// ---------------------------------------------------------------------------
class Outbox
{
public:
    static const int kMaxPendingFrames = 512;

    Outbox() = default;

    bool post(const QByteArray &data)
    {
        // 先占用一个槽位，队列积压时立即失败，不阻塞主线程
        if (!m_slots.tryAcquire(1))
            return false;

        QMutexLocker locker(&m_mutex);
        if (m_closing) {
            locker.unlock();
            m_slots.release(1);
            return false;
        }
        m_buffer.append(data);
        ++m_pendingFrames;
        return true;
    }

    QByteArray takePending()
    {
        int frames = 0;
        QByteArray data;
        {
            QMutexLocker locker(&m_mutex);
            data.swap(m_buffer);
            frames = m_pendingFrames;
            m_pendingFrames = 0;
        }
        if (frames > 0)
            m_slots.release(frames);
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
    int m_pendingFrames = 0;
    QSemaphore m_slots{kMaxPendingFrames};
    bool m_closing = false;
};

#endif // OUTBOX_H
