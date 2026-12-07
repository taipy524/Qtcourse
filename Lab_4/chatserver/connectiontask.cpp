#include "connectiontask.h"
#include "chatroom.h"
#include "sessionworker.h"

#include <QObject>

ConnectionTask::ConnectionTask(int sessionId, qintptr socketDescriptor,
                               const QSharedPointer<Outbox> &outbox, ChatRoom *room)
    : m_sessionId(sessionId)
    , m_socketDescriptor(socketDescriptor)
    , m_outbox(outbox)
    , m_room(room)
{
}

void ConnectionTask::run()
{
    SessionWorker worker(m_sessionId, m_socketDescriptor, m_outbox);

    // worker 在工作线程中 emit，接收者是主线程的 ChatRoom，因此自动走队列连接。
    QObject::connect(&worker, &SessionWorker::frameReceived,
                     m_room, &ChatRoom::handleFrame, Qt::QueuedConnection);
    QObject::connect(&worker, &SessionWorker::peerIdentified,
                     m_room, &ChatRoom::setSessionPeer, Qt::QueuedConnection);
    QObject::connect(&worker, &SessionWorker::sessionClosed,
                     m_room, &ChatRoom::removeSession, Qt::QueuedConnection);

    worker.run();
}
