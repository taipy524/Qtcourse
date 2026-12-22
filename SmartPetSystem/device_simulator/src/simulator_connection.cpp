#include "simulator_connection.h"

#include "simulator_engine.h"

#include <QJsonDocument>
#include <QJsonObject>

namespace smartpet {

SimulatorConnection::SimulatorConnection(SimulatorEngine *engine, QObject *parent)
    : QObject(parent)
    , m_engine(engine)
    , m_socket(new QTcpSocket(this))
    , m_reconnectTimer(new QTimer(this))
{
    m_reconnectTimer->setSingleShot(true);
    connect(m_socket, &QTcpSocket::connected, this, &SimulatorConnection::onConnected);
    connect(m_socket, &QTcpSocket::disconnected, this, &SimulatorConnection::onDisconnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &SimulatorConnection::onReadyRead);
    connect(m_socket, &QTcpSocket::errorOccurred, this, &SimulatorConnection::onError);
    connect(m_reconnectTimer, &QTimer::timeout, this, &SimulatorConnection::tryReconnect);
    connect(m_engine, &SimulatorEngine::outboundMessage, this, &SimulatorConnection::sendJson);
}

void SimulatorConnection::setEndpoint(const QString &host, quint16 port)
{
    m_host = host.trimmed().isEmpty() ? QStringLiteral("127.0.0.1") : host.trimmed();
    m_port = port;
}

bool SimulatorConnection::isConnected() const
{
    return m_socket->state() == QAbstractSocket::ConnectedState;
}

void SimulatorConnection::setStatusText(const QString &text)
{
    if (m_statusText == text)
        return;
    m_statusText = text;
    emit stateChanged(isConnected(), m_statusText);
}

void SimulatorConnection::setOnline(bool online)
{
    if (m_wantOnline == online)
        return;
    m_wantOnline = online;
    m_reconnectTimer->stop();
    if (online) {
        m_retryDelayMs = 500;
        emit logLine(QStringLiteral("SYS"), QStringLiteral("用户请求上线，连接 %1:%2").arg(m_host).arg(m_port), false);
        attemptConnect();
    } else {
        emit logLine(QStringLiteral("SYS"), QStringLiteral("用户请求下线，断开 TCP 连接"), false);
        if (m_socket->state() != QAbstractSocket::UnconnectedState)
            m_socket->abort();
        m_framer.clear();
        m_engine->onTransportDisconnected();
        setStatusText(QStringLiteral("已下线"));
        emit stateChanged(false, m_statusText);
    }
}

void SimulatorConnection::attemptConnect()
{
    if (!m_wantOnline)
        return;
    if (m_socket->state() == QAbstractSocket::ConnectedState
        || m_socket->state() == QAbstractSocket::ConnectingState)
        return;
    setStatusText(QStringLiteral("正在连接 %1:%2 ...").arg(m_host).arg(m_port));
    m_framer.clear();
    m_socket->abort();
    m_socket->connectToHost(m_host, m_port);
}

void SimulatorConnection::scheduleReconnect()
{
    if (!m_wantOnline || m_reconnectTimer->isActive())
        return;
    const int delay = m_retryDelayMs;
    m_retryDelayMs = qMin(m_retryDelayMs * 2, 5000);
    setStatusText(QStringLiteral("连接断开，%1 ms 后自动重连").arg(delay));
    m_reconnectTimer->start(delay);
}

void SimulatorConnection::tryReconnect()
{
    if (!m_wantOnline)
        return;
    emit logLine(QStringLiteral("SYS"), QStringLiteral("尝试自动重连 %1:%2").arg(m_host).arg(m_port), false);
    attemptConnect();
}

void SimulatorConnection::onConnected()
{
    m_reconnectTimer->stop();
    m_retryDelayMs = 500;
    m_framer.clear();
    setStatusText(QStringLiteral("已连接 %1:%2").arg(m_host).arg(m_port));
    emit logLine(QStringLiteral("SYS"), QStringLiteral("TCP 连接成功 %1:%2").arg(m_host).arg(m_port), false);
    m_engine->onTransportConnected();
    emit stateChanged(true, m_statusText);
}

void SimulatorConnection::onDisconnected()
{
    m_framer.clear();
    m_engine->onTransportDisconnected();
    emit logLine(QStringLiteral("SYS"), QStringLiteral("与 Qt 服务端的连接已断开"), true);
    if (m_wantOnline)
        scheduleReconnect();
    else
        setStatusText(QStringLiteral("已下线"));
    emit stateChanged(false, m_statusText);
}

void SimulatorConnection::onError(QAbstractSocket::SocketError socketError)
{
    const QString message = m_socket->errorString();
    emit logLine(QStringLiteral("SYS"), QStringLiteral("TCP 错误(%1): %2").arg(static_cast<int>(socketError)).arg(message), true);
    if (m_wantOnline && m_socket->state() != QAbstractSocket::ConnectedState) {
        m_engine->onTransportDisconnected();
        scheduleReconnect();
    }
}

void SimulatorConnection::onReadyRead()
{
    const QByteArray chunk = m_socket->readAll();
    const FrameBatch batch = m_framer.append(chunk);
    for (const QString &error : batch.errors)
        emit logLine(QStringLiteral("RX"), QStringLiteral("分帧错误: %1").arg(error), true);
    for (const QByteArray &frame : batch.frames)
        m_engine->handleIncomingFrame(frame);
}

void SimulatorConnection::sendJson(const QJsonObject &message)
{
    if (!isConnected()) {
        emit logLine(QStringLiteral("TX"), QStringLiteral("TCP 未连接，丢弃待发送报文"), true);
        return;
    }
    const QByteArray payload = QJsonDocument(message).toJson(QJsonDocument::Compact);
    m_socket->write(MessageFramer::encodeFrame(payload));
}

void SimulatorConnection::sendRawLine(const QByteArray &line)
{
    if (!isConnected()) {
        emit logLine(QStringLiteral("TX"), QStringLiteral("TCP 未连接，无法发送注错报文"), true);
        return;
    }
    QByteArray data = line;
    if (!data.endsWith('\n'))
        data.append('\n');
    m_socket->write(data);
    emit logLine(QStringLiteral("TX"), QStringLiteral("[故障注入原始报文] %1").arg(QString::fromUtf8(data.trimmed())), true);
}

} // namespace smartpet
