#include "sessionworker.h"
#include "appconfig.h"

#include <QAbstractSocket>
#include <QDateTime>
#include <QEventLoop>
#include <QHostAddress>
#include <QJsonDocument>
#include <QList>
#include <QTcpSocket>
#include <QTimer>

SessionWorker::SessionWorker(int sessionId, qintptr socketDescriptor,
                             const QSharedPointer<Outbox> &outbox, QObject *parent)
    : QObject(parent)
    , m_sessionId(sessionId)
    , m_socketDescriptor(socketDescriptor)
    , m_outbox(outbox)
{
}

void SessionWorker::run()
{
    m_socket = new QTcpSocket(this);
    if (!m_socket->setSocketDescriptor(m_socketDescriptor)) {
        m_reason = QStringLiteral("套接字初始化失败：%1").arg(m_socket->errorString());
        m_outbox->requestClose();
        emit sessionClosed(m_sessionId, m_reason);
        return;
    }

    m_socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    emit peerIdentified(m_sessionId,
                        QStringLiteral("%1:%2")
                            .arg(m_socket->peerAddress().toString())
                            .arg(m_socket->peerPort()));

    connect(m_socket, &QTcpSocket::readyRead, this, &SessionWorker::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, &SessionWorker::onDisconnected);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    connect(m_socket, &QAbstractSocket::errorOccurred, this,
            [this](QAbstractSocket::SocketError error) {
                if (error == QAbstractSocket::RemoteHostClosedError)
                    return; // 等待 disconnected 统一处理
                finish(QStringLiteral("网络错误：%1").arg(m_socket->errorString()));
            });
#else
    connect(m_socket,
            QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
            this,
            [this](QAbstractSocket::SocketError error) {
                if (error == QAbstractSocket::RemoteHostClosedError)
                    return;
                finish(QStringLiteral("网络错误：%1").arg(m_socket->errorString()));
            });
#endif

    m_flushTimer = new QTimer(this);
    m_flushTimer->setInterval(15);
    connect(m_flushTimer, &QTimer::timeout, this, &SessionWorker::flushOutbox);

    m_idleTimer = new QTimer(this);
    m_idleTimer->setInterval(5000);
    connect(m_idleTimer, &QTimer::timeout, this, &SessionWorker::checkIdle);

    m_lastActivity = QDateTime::currentMSecsSinceEpoch();

    QEventLoop loop;
    m_loop = &loop;
    m_flushTimer->start();
    m_idleTimer->start();
    loop.exec();
    m_loop = nullptr;

    // 收尾：把队列里剩余的字节尽量发完，再关闭连接
    m_outbox->requestClose();
    const QByteArray remaining = m_outbox->takePending();
    if (!remaining.isEmpty() && m_socket->state() == QAbstractSocket::ConnectedState) {
        m_socket->write(remaining);
        m_socket->flush();
    }
    if (m_socket->state() == QAbstractSocket::ConnectedState) {
        m_socket->waitForBytesWritten(300);
        m_socket->disconnectFromHost();
        if (m_socket->state() != QAbstractSocket::UnconnectedState)
            m_socket->waitForDisconnected(300);
    }

    emit sessionClosed(m_sessionId,
                       m_reason.isEmpty() ? QStringLiteral("连接已关闭") : m_reason);
}

void SessionWorker::onReadyRead()
{
    m_lastActivity = QDateTime::currentMSecsSinceEpoch();

    QList<QByteArray> lines;
    bool overflow = false;
    m_reader.append(m_socket->readAll(), &lines, &overflow);

    if (overflow) {
        writeDirect(ChatProtocol::makeError(
            QStringLiteral("frame_too_large"),
            QStringLiteral("数据帧超过 %1 字节限制").arg(ChatDefaults::kMaxFrameBytes)));
        finish(QStringLiteral("收到超长数据帧"));
        return;
    }

    for (const QByteArray &line : lines) {
        QJsonObject frame;
        QString error;
        if (!ChatProtocol::decodeFrame(line, &frame, &error)) {
            writeDirect(ChatProtocol::makeError(QStringLiteral("bad_json"), error));
            if (++m_violations >= ChatDefaults::kMaxProtocolViolation) {
                finish(QStringLiteral("非法报文次数过多"));
                return;
            }
            continue;
        }

        emit frameReceived(m_sessionId, frame);
    }
}

void SessionWorker::onDisconnected()
{
    finish(QStringLiteral("客户端断开连接"));
}

void SessionWorker::flushOutbox()
{
    const QByteArray pending = m_outbox->takePending();
    if (!pending.isEmpty() && m_socket->state() == QAbstractSocket::ConnectedState) {
        m_socket->write(pending);
        m_socket->flush();
    }

    if (m_outbox->isDrained())
        finish(QStringLiteral("正常关闭"));
}

void SessionWorker::checkIdle()
{
    if (m_outbox->isClosing()) {
        finish(QStringLiteral("服务器要求关闭连接"));
        return;
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - m_lastActivity > ChatDefaults::kIdleTimeoutMs) {
        writeDirect(ChatProtocol::makeError(
            QStringLiteral("idle_timeout"),
            QStringLiteral("长时间未收到心跳或消息，服务器断开连接")));
        finish(QStringLiteral("心跳超时"));
    }
}

void SessionWorker::finish(const QString &reason)
{
    if (m_reason.isEmpty())
        m_reason = reason;
    if (m_loop)
        m_loop->quit();
}

void SessionWorker::writeDirect(const QJsonObject &frame)
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState)
        return;
    m_socket->write(ChatProtocol::encodeFrame(frame));
    m_socket->flush();
}
