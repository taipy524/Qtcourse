#ifndef SESSIONWORKER_H
#define SESSIONWORKER_H

#include <QJsonObject>
#include <QObject>
#include <QSharedPointer>
#include <QString>

#include "chatprotocol.h"
#include "outbox.h"

class QEventLoop;
class QTcpSocket;
class QTimer;

// ---------------------------------------------------------------------------
// 单个客户端连接的工作对象，运行在 QThreadPool 的工作线程中。
//
// 线程归属：
//   * SessionWorker 以及它创建的 QTcpSocket / QTimer 都属于工作线程；
//   * run() 在工作线程里启动一个 QEventLoop，socket 的读写全部在该线程完成；
//   * 收到的报文通过队列信号发回主线程的 ChatRoom；
//   * 待发送数据由主线程写入线程安全的 Outbox，工作线程定时取出写 socket。
// ---------------------------------------------------------------------------
class SessionWorker : public QObject
{
    Q_OBJECT

public:
    SessionWorker(int sessionId, qintptr socketDescriptor,
                  const QSharedPointer<Outbox> &outbox, QObject *parent = nullptr);

    void run();

signals:
    void frameReceived(int sessionId, const QJsonObject &frame);
    void peerIdentified(int sessionId, const QString &peer);
    void sessionClosed(int sessionId, const QString &reason);

private slots:
    void onReadyRead();
    void onDisconnected();
    void flushOutbox();
    void checkIdle();

private:
    void finish(const QString &reason);
    void writeDirect(const QJsonObject &frame);

    int m_sessionId;
    qintptr m_socketDescriptor;
    QSharedPointer<Outbox> m_outbox;
    QTcpSocket *m_socket = nullptr;
    QEventLoop *m_loop = nullptr;
    QTimer *m_flushTimer = nullptr;
    QTimer *m_idleTimer = nullptr;
    ChatProtocol::FrameReader m_reader;
    QString m_reason;
    qint64 m_lastActivity = 0;
    int m_violations = 0;
};

#endif // SESSIONWORKER_H
