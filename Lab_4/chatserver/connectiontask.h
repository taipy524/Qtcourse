#ifndef CONNECTIONTASK_H
#define CONNECTIONTASK_H

#include <QRunnable>
#include <QSharedPointer>
#include <qglobal.h>

#include "outbox.h"

class ChatRoom;

// ---------------------------------------------------------------------------
// 线程池任务：只负责在工作线程里创建并运行 SessionWorker。
// 任务本身不是 QObject，run() 返回后由 QThreadPool 自动回收。
// ---------------------------------------------------------------------------
class ConnectionTask : public QRunnable
{
public:
    ConnectionTask(int sessionId, qintptr socketDescriptor,
                   const QSharedPointer<Outbox> &outbox, ChatRoom *room);

    void run() override;

private:
    int m_sessionId;
    qintptr m_socketDescriptor;
    QSharedPointer<Outbox> m_outbox;
    ChatRoom *m_room;
};

#endif // CONNECTIONTASK_H
