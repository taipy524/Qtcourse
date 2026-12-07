#include "chatclient.h"

#include <QAbstractSocket>
#include <QDateTime>
#include <QJsonObject>
#include <QTcpSocket>
#include <QTimer>

ChatClient::ChatClient(QObject *parent)
    : QObject(parent)
{
    qRegisterMetaType<QJsonObject>("QJsonObject");
    qRegisterMetaType<ChatClient::State>("ChatClient::State");

    m_connectTimer = new QTimer(this);
    m_connectTimer->setSingleShot(true);
    m_connectTimer->setInterval(ChatDefaults::kConnectTimeoutMs);
    connect(m_connectTimer, &QTimer::timeout, this, &ChatClient::onConnectTimeout);

    m_heartbeatTimer = new QTimer(this);
    m_heartbeatTimer->setInterval(ChatDefaults::kHeartbeatIntervalMs);
    connect(m_heartbeatTimer, &QTimer::timeout, this, &ChatClient::onHeartbeatTick);

    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);
    connect(m_reconnectTimer, &QTimer::timeout, this, &ChatClient::onReconnectTimeout);
}

ChatClient::~ChatClient()
{
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
    }
}

void ChatClient::connectToServer(const QString &host, quint16 port, const QString &name)
{
    m_host = host.trimmed();
    m_port = port;
    m_name = ChatProtocol::normalizedName(name);

    m_userClosing = false;
    m_autoReconnect = true;
    m_loggedIn = false;
    m_everLoggedIn = false;
    m_disconnectHandled = false;
    m_loginFailureReported = false;
    m_reconnectAttempt = 0;

    m_reconnectTimer->stop();
    m_heartbeatTimer->stop();
    m_connectTimer->stop();

    if (m_host.isEmpty() || m_port == 0) {
        emit loginFailed(QStringLiteral("服务器地址或端口无效"));
        return;
    }

    resetSocket();
    setState(Connecting, QStringLiteral("正在连接 %1:%2 ...").arg(m_host).arg(m_port));
    attemptConnect();
}

void ChatClient::disconnectFromServer(bool graceful)
{
    m_userClosing = true;
    m_autoReconnect = false;
    m_reconnectTimer->stop();
    m_connectTimer->stop();
    m_heartbeatTimer->stop();

    if (m_socket) {
        m_socket->disconnect(this);
        if (graceful && m_loggedIn && m_socket->state() == QAbstractSocket::ConnectedState) {
            m_socket->write(ChatProtocol::encodeFrame(ChatProtocol::makeLeave()));
            m_socket->flush();
            m_socket->waitForBytesWritten(200);
        }
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }

    m_loggedIn = false;
    m_reader.reset();
    setState(Disconnected, QStringLiteral("已断开连接"));
}

void ChatClient::sendMessage(const QString &text)
{
    if (!isOnline()) {
        emit serverError(QStringLiteral("not_connected"), QStringLiteral("尚未连接到服务器"));
        return;
    }

    const QString content = ChatProtocol::cleanText(text).trimmed();
    QString error;
    if (!ChatProtocol::isValidText(content, &error)) {
        emit serverError(QStringLiteral("bad_text"), error);
        return;
    }

    sendFrame(ChatProtocol::makeMessageRequest(content));
}

void ChatClient::sendPrivateMessage(const QString &target, const QString &text)
{
    if (!isOnline()) {
        emit serverError(QStringLiteral("not_connected"), QStringLiteral("尚未连接到服务器"));
        return;
    }

    const QString to = ChatProtocol::normalizedName(target);
    if (to.isEmpty()) {
        emit serverError(QStringLiteral("empty_target"), QStringLiteral("请先选择私聊对象"));
        return;
    }

    const QString content = ChatProtocol::cleanText(text).trimmed();
    QString error;
    if (!ChatProtocol::isValidText(content, &error)) {
        emit serverError(QStringLiteral("bad_text"), error);
        return;
    }

    sendFrame(ChatProtocol::makePrivateRequest(to, content));
}

void ChatClient::attemptConnect()
{
    resetSocket();
    m_disconnectHandled = false;

    m_socket = new QTcpSocket(this);
    connect(m_socket, &QTcpSocket::connected, this, &ChatClient::onConnected);
    connect(m_socket, &QTcpSocket::readyRead, this, &ChatClient::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, &ChatClient::onDisconnected);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    connect(m_socket, &QAbstractSocket::errorOccurred, this,
            [this](QAbstractSocket::SocketError error) {
                if (m_userClosing || m_disconnectHandled || !m_socket)
                    return;
                if (error == QAbstractSocket::RemoteHostClosedError)
                    return; // 由 disconnected 统一处理
                if (m_socket->state() == QAbstractSocket::UnconnectedState)
                    handleConnectionLost(m_socket->errorString());
            });
#else
    connect(m_socket,
            QOverload<QAbstractSocket::SocketError>::of(&QAbstractSocket::error),
            this,
            [this](QAbstractSocket::SocketError error) {
                if (m_userClosing || m_disconnectHandled || !m_socket)
                    return;
                if (error == QAbstractSocket::RemoteHostClosedError)
                    return;
                if (m_socket->state() == QAbstractSocket::UnconnectedState)
                    handleConnectionLost(m_socket->errorString());
            });
#endif

    m_socket->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    m_socket->connectToHost(m_host, m_port);
    m_connectTimer->start();
}

void ChatClient::onConnected()
{
    m_connectTimer->stop();
    m_disconnectHandled = false;
    m_lastServerActivity = QDateTime::currentMSecsSinceEpoch();

    setState(m_everLoggedIn ? Reconnecting : Connecting,
             QStringLiteral("已连接，正在登录..."));
    sendFrame(ChatProtocol::makeLogin(m_name));
}

void ChatClient::onReadyRead()
{
    if (!m_socket)
        return;

    m_lastServerActivity = QDateTime::currentMSecsSinceEpoch();

    QList<QByteArray> lines;
    bool overflow = false;
    m_reader.append(m_socket->readAll(), &lines, &overflow);

    if (overflow) {
        emit serverError(QStringLiteral("frame_too_large"),
                         QStringLiteral("收到的数据帧超过大小限制"));
        m_socket->abort();
        return;
    }

    for (const QByteArray &line : lines) {
        QJsonObject frame;
        QString error;
        if (!ChatProtocol::decodeFrame(line, &frame, &error)) {
            emit serverError(QStringLiteral("bad_frame"), error);
            continue;
        }
        handleFrame(frame);
    }
}

void ChatClient::onDisconnected()
{
    handleConnectionLost(QStringLiteral("与服务器的连接已断开"));
}

void ChatClient::handleConnectionLost(const QString &reason)
{
    if (m_userClosing || m_disconnectHandled)
        return;
    m_disconnectHandled = true;

    m_connectTimer->stop();
    m_heartbeatTimer->stop();
    m_loggedIn = false;
    resetSocket();

    if (m_loginFailureReported) {
        setState(Disconnected, QStringLiteral("登录失败"));
        return;
    }

    if (!m_everLoggedIn) {
        m_autoReconnect = false;
        setState(Disconnected, QStringLiteral("连接失败"));
        emit loginFailed(reason);
        return;
    }

    if (m_autoReconnect) {
        scheduleReconnect(reason);
    } else {
        setState(Disconnected, QStringLiteral("连接已断开"));
    }
}

void ChatClient::scheduleReconnect(const QString &reason)
{
    if (m_userClosing || !m_autoReconnect)
        return;

    ++m_reconnectAttempt;
    const double seconds = m_reconnectInterval / 1000.0;
    setState(Reconnecting,
             QStringLiteral("%1，%2 秒后重连（第 %3 次）")
                 .arg(reason)
                 .arg(seconds, 0, 'f', 1)
                 .arg(m_reconnectAttempt));
    m_reconnectTimer->start(m_reconnectInterval);
}

void ChatClient::onReconnectTimeout()
{
    if (m_userClosing || !m_autoReconnect)
        return;
    setState(Reconnecting, QStringLiteral("正在重新连接（第 %1 次）...").arg(m_reconnectAttempt));
    attemptConnect();
}

void ChatClient::onConnectTimeout()
{
    if (m_userClosing)
        return;

    resetSocket();

    if (m_everLoggedIn && m_autoReconnect) {
        scheduleReconnect(QStringLiteral("连接服务器超时"));
    } else {
        m_autoReconnect = false;
        setState(Disconnected, QStringLiteral("连接超时"));
        emit loginFailed(QStringLiteral("连接服务器超时，请检查地址与端口"));
    }
}

void ChatClient::onHeartbeatTick()
{
    if (!m_loggedIn || !m_socket)
        return;

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - m_lastServerActivity > ChatDefaults::kIdleTimeoutMs) {
        emit serverError(QStringLiteral("heartbeat_timeout"),
                         QStringLiteral("服务器长时间无响应，正在尝试重连"));
        if (m_socket)
            m_socket->abort();
        // abort 在某些平台上不一定同步触发 disconnected，这里兜底
        handleConnectionLost(QStringLiteral("服务器长时间无响应"));
        return;
    }

    sendFrame(ChatProtocol::makePing(now));
}

void ChatClient::handleFrame(const QJsonObject &frame)
{
    const QString type = ChatProtocol::typeOf(frame);

    if (type == QLatin1String("login_ok")) {
        m_loggedIn = true;
        m_everLoggedIn = true;
        m_disconnectHandled = false;
        m_loginFailureReported = false;
        m_reconnectAttempt = 0;
        m_heartbeatTimer->start();
        setState(Online, QStringLiteral("已连接"));
        emit loginSucceeded(ChatProtocol::usersOf(frame));
    } else if (type == QLatin1String("userlist")) {
        emit userListChanged(ChatProtocol::usersOf(frame));
    } else if (type == QLatin1String("message")) {
        emit messageReceived(ChatProtocol::stringField(frame, QStringLiteral("sender")),
                             ChatProtocol::stringField(frame, QStringLiteral("text")),
                             ChatProtocol::stringField(frame, QStringLiteral("time")),
                             ChatProtocol::seqOf(frame));
    } else if (type == QLatin1String("private")) {
        emit privateReceived(ChatProtocol::stringField(frame, QStringLiteral("sender")),
                             ChatProtocol::stringField(frame, QStringLiteral("target")),
                             ChatProtocol::stringField(frame, QStringLiteral("text")),
                             ChatProtocol::stringField(frame, QStringLiteral("time")),
                             ChatProtocol::seqOf(frame));
    } else if (type == QLatin1String("system")) {
        emit systemMessage(ChatProtocol::stringField(frame, QStringLiteral("text")),
                           ChatProtocol::stringField(frame, QStringLiteral("time")));
    } else if (type == QLatin1String("error")) {
        const QString code = ChatProtocol::stringField(frame, QStringLiteral("code"));
        const QString text = ChatProtocol::stringField(frame, QStringLiteral("text"));
        if (!m_loggedIn) {
            m_loginFailureReported = true;
            m_autoReconnect = false;
            m_connectTimer->stop();
            setState(Disconnected, QStringLiteral("登录失败"));
            emit loginFailed(text);
            if (m_socket)
                m_socket->disconnectFromHost();
        } else {
            emit serverError(code, text);
        }
    } else if (type == QLatin1String("pong")) {
        const qint64 sent = static_cast<qint64>(
            frame.value(QStringLiteral("t")).toDouble(0));
        if (sent > 0)
            emit rttMeasured(QDateTime::currentMSecsSinceEpoch() - sent);
    } else if (type == QLatin1String("shutdown")) {
        emit systemMessage(ChatProtocol::stringField(frame, QStringLiteral("text")),
                           ChatProtocol::timeString());
    }
}

void ChatClient::sendFrame(const QJsonObject &frame)
{
    if (!m_socket || m_socket->state() != QAbstractSocket::ConnectedState)
        return;
    m_socket->write(ChatProtocol::encodeFrame(frame));
    m_socket->flush();
}

void ChatClient::setState(State state, const QString &text)
{
    m_state = state;
    emit stateChanged(static_cast<int>(state), text);
}

void ChatClient::resetSocket()
{
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    m_reader.reset();
}
