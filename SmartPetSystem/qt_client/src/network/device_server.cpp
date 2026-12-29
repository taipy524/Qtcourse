#include "device_server.h"

#include "protocol_codec.h"

#include <QHostAddress>

namespace smartpet {

DeviceServer::DeviceServer(QObject *parent)
    : QObject(parent)
    , m_server(new QTcpServer(this))
{
    connect(m_server, &QTcpServer::newConnection, this, &DeviceServer::onNewConnection);
}

DeviceServer::~DeviceServer()
{
    stop();
}

bool DeviceServer::listen(const QString &host, quint16 port, QString *error)
{
    if (m_server->isListening())
        return true;
    QHostAddress address(host.trimmed());
    if (address.isNull()) {
        if (host.trimmed() == QStringLiteral("localhost"))
            address = QHostAddress::LocalHost;
    }
    if (address.isNull()) {
        if (error)
            *error = QStringLiteral("无效的监听地址: %1").arg(host);
        return false;
    }
    if (!m_server->listen(address, port)) {
        if (error)
            *error = QStringLiteral("监听 %1:%2 失败: %3").arg(address.toString()).arg(port).arg(m_server->errorString());
        return false;
    }
    m_host = address.toString();
    m_port = m_server->serverPort();
    emit listeningChanged(true, QStringLiteral("%1:%2").arg(m_host).arg(m_port));
    return true;
}

void DeviceServer::stop()
{
    const QList<quint64> ids = m_sessions.keys();
    for (quint64 id : ids)
        closeConnection(id);
    if (m_server->isListening()) {
        m_server->close();
        emit listeningChanged(false, QString());
    }
}

bool DeviceServer::isListening() const
{
    return m_server->isListening();
}

quint16 DeviceServer::port() const
{
    return m_server->isListening() ? m_server->serverPort() : m_port;
}

QString DeviceServer::peerFor(quint64 connId) const
{
    Session *s = session(connId);
    return s ? s->peer : QString();
}

DeviceServer::Session *DeviceServer::session(quint64 connId) const
{
    const auto it = m_sessions.constFind(connId);
    return it == m_sessions.constEnd() ? nullptr : it.value();
}

void DeviceServer::onNewConnection()
{
    while (QTcpSocket *socket = m_server->nextPendingConnection()) {
        auto *s = new Session;
        s->id = m_nextId++;
        s->socket = socket;
        s->peer = QStringLiteral("%1:%2").arg(socket->peerAddress().toString()).arg(socket->peerPort());
        const quint64 id = s->id;
        m_sessions.insert(id, s);
        connect(socket, &QTcpSocket::readyRead, this, [this, id]() { onReadyRead(id); });
        connect(socket, &QTcpSocket::disconnected, this, [this, id]() { onDisconnected(id); });
        emit connectionOpened(id, s->peer);
    }
}

void DeviceServer::onReadyRead(quint64 connId)
{
    Session *s = session(connId);
    if (!s)
        return;
    const QByteArray chunk = s->socket->readAll();
    const FrameBatch batch = s->framer.append(chunk);
    const QString peer = s->peer;
    for (const QString &framingError : batch.errors)
        emit frameRejected(connId, peer, QByteArray(), QStringLiteral("FRAME_ERROR"), framingError);

    for (const QByteArray &frame : batch.frames) {
        if (!m_sessions.contains(connId))
            break;
        const DecodedMessage decoded = decodeFrame(frame, true, s->gpsTrackerSession);
        if (!decoded.ok) {
            emit frameRejected(connId, peer, frame.left(4096), decoded.errorCode, decoded.error);
            continue;
        }
        if (decoded.root.value(QStringLiteral("msg_type")).toString() == QStringLiteral("hello")
            && decoded.payload.value(QStringLiteral("role")).toString() == QStringLiteral("gps_tracker")) {
            s->gpsTrackerSession = true;
        }
        emit messageReceived(connId, peer, decoded.root, frame);
    }
}

void DeviceServer::onDisconnected(quint64 connId)
{
    Session *s = m_sessions.take(connId);
    if (!s)
        return;
    if (s->socket) {
        s->socket->disconnect(this);
        s->socket->deleteLater();
    }
    delete s;
    emit connectionClosed(connId);
}

void DeviceServer::closeConnection(quint64 connId)
{
    Session *s = m_sessions.take(connId);
    if (!s)
        return;
    if (s->socket) {
        s->socket->disconnect(this);
        s->socket->abort();
        s->socket->deleteLater();
    }
    delete s;
    emit connectionClosed(connId);
}

bool DeviceServer::sendJson(quint64 connId, const QJsonObject &message)
{
    return sendRaw(connId, encodeJsonLine(message));
}

bool DeviceServer::sendRaw(quint64 connId, const QByteArray &data)
{
    Session *s = session(connId);
    if (!s || !s->socket || s->socket->state() != QAbstractSocket::ConnectedState)
        return false;
    const qint64 written = s->socket->write(data);
    return written == data.size();
}

} // namespace smartpet
