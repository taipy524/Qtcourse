#include "chatserver.h"
#include "chatroom.h"
#include "chatprotocol.h"
#include "connectiontask.h"
#include "outbox.h"
#include "appconfig.h"

#include <QHostAddress>
#include <QJsonObject>
#include <QTcpSocket>
#include <QThreadPool>

ChatServer::ChatServer(ChatRoom *room, QObject *parent)
    : QTcpServer(parent)
    , m_room(room)
    , m_pool(new QThreadPool(this))
{
    // 队列信号里携带 QJsonObject，必须先注册元类型
    qRegisterMetaType<QJsonObject>("QJsonObject");

    m_pool->setMaxThreadCount(ChatDefaults::kDefaultPoolSize);
    m_pool->setExpiryTimeout(-1); // 常驻工作线程，避免频繁创建销毁
    connect(m_room, &ChatRoom::logLine, this, &ChatServer::logLine);
}

ChatServer::~ChatServer()
{
    if (isListening())
        stop();
}

bool ChatServer::start(quint16 port, int poolSize, QString *error)
{
    if (isListening())
        return true;

    m_pool->setMaxThreadCount(qBound(1, poolSize, ChatDefaults::kMaxPoolSize));

    if (!listen(QHostAddress::Any, port)) {
        if (error)
            *error = QStringLiteral("无法监听端口 %1：%2").arg(port).arg(errorString());
        return false;
    }

    emit logLine(QStringLiteral("[启动] 监听 0.0.0.0:%1，线程池上限 %2")
                     .arg(serverPort())
                     .arg(m_pool->maxThreadCount()));
    return true;
}

void ChatServer::stop()
{
    if (!isListening() && m_room->sessionCount() == 0)
        return;

    const quint16 stoppedPort = serverPort();
    close();
    emit logLine(QStringLiteral("[停止] 已停止监听端口 %1").arg(stoppedPort));

    m_room->shutdownAll();

    const bool done = m_pool->waitForDone(3000);
    m_room->clearAll();

    if (done)
        emit logLine(QStringLiteral("[停止] 所有工作线程已退出"));
    else
        emit logLine(QStringLiteral("[警告] 仍有工作线程未在 3 秒内退出"));
}

void ChatServer::disconnectAllClients()
{
    m_room->disconnectAllClients();
    const bool done = m_pool->waitForDone(3000);
    m_room->clearAll();

    emit logLine(done ? QStringLiteral("[系统] 所有客户端连接已断开")
                      : QStringLiteral("[警告] 部分连接未在 3 秒内断开"));
}

void ChatServer::incomingConnection(qintptr socketDescriptor)
{
    // QTcpServer 在 Qt 5 中不提供 peerAddress()/peerPort()，
    // 对端地址由工作线程在接管 socket 后通过 peerIdentified 信号回传。
    const QString peer = QStringLiteral("地址识别中");

    const QSharedPointer<Outbox> outbox = QSharedPointer<Outbox>::create();
    const int sessionId = m_room->addSession(peer, outbox);

    auto *task = new ConnectionTask(sessionId, socketDescriptor, outbox, m_room);
    if (!m_pool->tryStart(task)) {
        delete task;
        m_room->removeSession(sessionId, QStringLiteral("线程池已满，服务器繁忙"));
        rejectBusy(socketDescriptor, peer);
        emit logLine(QStringLiteral("[拒绝] 线程池已满（%1/%2），拒绝来自 %3 的连接")
                         .arg(m_pool->activeThreadCount())
                         .arg(m_pool->maxThreadCount())
                         .arg(peer));
        return;
    }

    emit logLine(QStringLiteral("[线程] 连接 #%1 已交给工作线程（活跃 %2/%3）")
                     .arg(sessionId)
                     .arg(m_pool->activeThreadCount())
                     .arg(m_pool->maxThreadCount()));
}

void ChatServer::rejectBusy(qintptr socketDescriptor, const QString &peer)
{
    QTcpSocket socket;
    if (!socket.setSocketDescriptor(socketDescriptor)) {
        emit logLine(QStringLiteral("[拒绝] 无法接管 %1 的套接字：%2")
                         .arg(peer, socket.errorString()));
        return;
    }

    socket.write(ChatProtocol::encodeFrame(ChatProtocol::makeError(
        QStringLiteral("busy"), QStringLiteral("服务器繁忙：线程池已满，请稍后重试"))));
    socket.flush();
    socket.waitForBytesWritten(300);
    socket.disconnectFromHost();
    if (socket.state() != QAbstractSocket::UnconnectedState)
        socket.waitForDisconnected(300);
}
