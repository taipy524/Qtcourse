#include "chatroom.h"
#include "chatprotocol.h"
#include "appconfig.h"

#include <QJsonDocument>
#include <QList>
#include <algorithm>

ChatRoom::ChatRoom(QObject *parent)
    : QObject(parent)
{
}

int ChatRoom::addSession(const QString &peer, const QSharedPointer<Outbox> &outbox)
{
    Session session;
    session.id = m_nextSessionId++;
    session.peer = peer;
    session.outbox = outbox;
    session.connectedAt = QDateTime::currentDateTime();
    m_sessions.insert(session.id, session);

    log(QStringLiteral("[连接] #%1 建立 TCP 连接，等待登录").arg(session.id));
    emit statisticsChanged();
    return session.id;
}

void ChatRoom::setSessionPeer(int sessionId, const QString &peer)
{
    const auto it = m_sessions.find(sessionId);
    if (it == m_sessions.end())
        return;
    it.value().peer = peer;
}

void ChatRoom::handleFrame(int sessionId, const QJsonObject &frame)
{
    if (!m_sessions.contains(sessionId))
        return;

    const Session &session = m_sessions[sessionId];
    const QString type = ChatProtocol::typeOf(frame);

    log(QStringLiteral("[RX] #%1 %2 %3")
            .arg(QString::number(sessionId),
                 session.loggedIn ? session.name : QStringLiteral("未登录"),
                 shortText(QString::fromUtf8(QJsonDocument(frame).toJson(QJsonDocument::Compact)))));

    if (type == QLatin1String("login"))
        handleLogin(sessionId, frame);
    else if (type == QLatin1String("message"))
        handleMessage(sessionId, frame);
    else if (type == QLatin1String("private"))
        handlePrivate(sessionId, frame);
    else if (type == QLatin1String("ping"))
        handlePing(sessionId, frame);
    else if (type == QLatin1String("leave")) {
        m_sessions[sessionId].closeNote = QStringLiteral("客户端主动退出");
        m_sessions[sessionId].outbox->requestClose();
    } else
        sendError(sessionId, QStringLiteral("unknown_type"),
                  QStringLiteral("未知的报文类型：%1").arg(type));
}

void ChatRoom::handleLogin(int sessionId, const QJsonObject &frame)
{
    Session &session = m_sessions[sessionId];

    if (session.loggedIn) {
        sendError(sessionId, QStringLiteral("already_logged_in"), QStringLiteral("当前连接已经登录"));
        return;
    }

    if (ChatProtocol::intField(frame, QStringLiteral("version"), -1) != ChatProtocol::kVersion) {
        sendError(sessionId, QStringLiteral("version_mismatch"),
                  QStringLiteral("协议版本不一致，请使用同一版本的客户端"));
        log(QStringLiteral("[拒绝] #%1 协议版本不一致").arg(sessionId));
        session.closeNote = QStringLiteral("协议版本不一致，服务器关闭连接");
        session.outbox->requestClose();
        return;
    }

    const QString name = ChatProtocol::normalizedName(
        ChatProtocol::stringField(frame, QStringLiteral("name")));
    QString error;
    if (!ChatProtocol::isValidName(name, &error)) {
        sendError(sessionId, QStringLiteral("bad_name"), error);
        log(QStringLiteral("[拒绝] #%1 昵称非法：%2").arg(QString::number(sessionId), error));
        session.closeNote = QStringLiteral("昵称非法，服务器关闭连接");
        session.outbox->requestClose();
        return;
    }

    const QString key = name.toCaseFolded();
    if (m_nameIndex.contains(key)) {
        sendError(sessionId, QStringLiteral("name_taken"),
                  QStringLiteral("昵称 %1 已被占用，请换一个").arg(name));
        log(QStringLiteral("[拒绝] #%1 昵称 %2 已被占用").arg(QString::number(sessionId), name));
        session.closeNote = QStringLiteral("昵称已被占用，服务器关闭连接");
        session.outbox->requestClose();
        return;
    }

    session.name = name;
    session.loggedIn = true;
    m_nameIndex.insert(key, sessionId);

    sendTo(sessionId, ChatProtocol::makeLoginOk(name, onlineUsers(), ChatProtocol::timeString()));

    const QString notice = QStringLiteral("%1 加入聊天室").arg(name);
    broadcast(ChatProtocol::makeSystem(notice, ChatProtocol::timeString(), ++m_seq));
    broadcastUserList();

    log(QStringLiteral("[登录] %1（%2）登录成功，当前在线 %3 人")
            .arg(name, session.peer)
            .arg(onlineCount()));
    emit onlineUsersChanged(onlineUsers());
    emit statisticsChanged();
}

void ChatRoom::handleMessage(int sessionId, const QJsonObject &frame)
{
    Session &session = m_sessions[sessionId];
    if (!session.loggedIn) {
        sendError(sessionId, QStringLiteral("not_logged_in"), QStringLiteral("请先登录再发送消息"));
        return;
    }

    const QString text = ChatProtocol::cleanText(
        ChatProtocol::stringField(frame, QStringLiteral("text"))).trimmed();
    QString error;
    if (!ChatProtocol::isValidText(text, &error)) {
        sendError(sessionId, QStringLiteral("bad_text"), error);
        return;
    }

    const qint64 seq = ++m_seq;
    const QJsonObject message = ChatProtocol::makeBroadcastMessage(
        session.name, text, ChatProtocol::timeString(), seq);
    broadcast(message);
    ++m_messageCount;

    log(QStringLiteral("[广播] %1：%2（#%3）→ %4 人")
            .arg(session.name, shortText(text), QString::number(seq))
            .arg(onlineCount()));
    emit statisticsChanged();
}

void ChatRoom::handlePrivate(int sessionId, const QJsonObject &frame)
{
    Session &session = m_sessions[sessionId];
    if (!session.loggedIn) {
        sendError(sessionId, QStringLiteral("not_logged_in"), QStringLiteral("请先登录再发送消息"));
        return;
    }

    const QString targetName = ChatProtocol::normalizedName(
        ChatProtocol::stringField(frame, QStringLiteral("target")));
    const int targetId = findSessionByName(targetName);
    if (targetId < 0 || !m_sessions[targetId].loggedIn) {
        sendError(sessionId, QStringLiteral("user_offline"),
                  QStringLiteral("用户 %1 不在线").arg(targetName));
        return;
    }
    if (targetId == sessionId) {
        sendError(sessionId, QStringLiteral("self_private"), QStringLiteral("不能给自己发私聊消息"));
        return;
    }

    const QString text = ChatProtocol::cleanText(
        ChatProtocol::stringField(frame, QStringLiteral("text"))).trimmed();
    QString error;
    if (!ChatProtocol::isValidText(text, &error)) {
        sendError(sessionId, QStringLiteral("bad_text"), error);
        return;
    }

    const qint64 seq = ++m_seq;
    const QJsonObject message = ChatProtocol::makePrivateMessage(
        session.name, m_sessions[targetId].name, text, ChatProtocol::timeString(), seq);
    sendTo(sessionId, message);
    sendTo(targetId, message);
    ++m_messageCount;

    log(QStringLiteral("[私聊] %1 → %2：%3（#%4）")
            .arg(session.name, m_sessions[targetId].name, shortText(text), QString::number(seq)));
    emit statisticsChanged();
}

void ChatRoom::handlePing(int sessionId, const QJsonObject &frame)
{
    sendTo(sessionId, ChatProtocol::makePong(
                         static_cast<qint64>(frame.value(QStringLiteral("t")).toDouble(0))));
}

void ChatRoom::removeSession(int sessionId, const QString &reason)
{
    if (!m_sessions.contains(sessionId))
        return;

    const Session session = m_sessions.take(sessionId);
    const QString closeReason = session.closeNote.isEmpty() ? reason : session.closeNote;

    if (session.loggedIn) {
        m_nameIndex.remove(session.name.toCaseFolded());

        if (!m_shuttingDown) {
            const QString notice = QStringLiteral("%1 离开聊天室").arg(session.name);
            broadcast(ChatProtocol::makeSystem(notice, ChatProtocol::timeString(), ++m_seq));
            broadcastUserList();
        }

        log(QStringLiteral("[退出] %1（%2）：%3，当前在线 %4 人")
                .arg(session.name, session.peer, closeReason)
                .arg(onlineCount()));
        emit onlineUsersChanged(onlineUsers());
    } else {
        log(QStringLiteral("[关闭] #%1 %2：%3")
                .arg(QString::number(sessionId), session.peer, closeReason));
    }

    emit statisticsChanged();
}

void ChatRoom::shutdownAll()
{
    m_shuttingDown = true;

    if (m_sessions.isEmpty())
        return;

    const QJsonObject notice = ChatProtocol::makeShutdown(
        QStringLiteral("服务器正在停止，连接即将断开"));
    const QByteArray payload = ChatProtocol::encodeFrame(notice);

    for (Session &session : m_sessions) {
        session.outbox->post(payload);
        session.outbox->requestClose();
    }

    log(QStringLiteral("[系统] 服务器停止，已通知 %1 个连接断开").arg(m_sessions.size()));
}

void ChatRoom::disconnectAllClients()
{
    if (m_sessions.isEmpty())
        return;

    const QJsonObject notice = ChatProtocol::makeShutdown(
        QStringLiteral("服务器已断开所有客户端，请重新连接"));
    const QByteArray payload = ChatProtocol::encodeFrame(notice);

    for (Session &session : m_sessions) {
        session.outbox->post(payload);
        session.outbox->requestClose();
    }

    log(QStringLiteral("[系统] 已主动断开 %1 个客户端，监听保持运行").arg(m_sessions.size()));
}

void ChatRoom::clearAll()
{
    m_sessions.clear();
    m_nameIndex.clear();
    m_shuttingDown = false;
    emit onlineUsersChanged(QStringList());
    emit statisticsChanged();
}

int ChatRoom::onlineCount() const
{
    int count = 0;
    for (const Session &session : m_sessions) {
        if (session.loggedIn)
            ++count;
    }
    return count;
}

QStringList ChatRoom::onlineUsers() const
{
    QStringList users;
    for (const Session &session : m_sessions) {
        if (session.loggedIn)
            users.append(session.name);
    }
    users.sort(Qt::CaseInsensitive);
    return users;
}

void ChatRoom::sendTo(int sessionId, const QJsonObject &frame)
{
    const auto it = m_sessions.constFind(sessionId);
    if (it == m_sessions.constEnd())
        return;
    if (it.value().outbox->post(ChatProtocol::encodeFrame(frame)))
        return;
    if (!it.value().outbox->isClosing()) {
        log(QStringLiteral("[警告] #%1 发送队列积压，主动断开该客户端").arg(sessionId));
        it.value().outbox->requestClose();
    }
}

void ChatRoom::sendError(int sessionId, const QString &code, const QString &text)
{
    sendTo(sessionId, ChatProtocol::makeError(code, text));
    log(QStringLiteral("[错误] #%1 %2：%3").arg(QString::number(sessionId), code, text));
}

void ChatRoom::broadcast(const QJsonObject &frame)
{
    const QByteArray payload = ChatProtocol::encodeFrame(frame);
    for (const Session &session : m_sessions) {
        if (!session.loggedIn)
            continue;
        if (session.outbox->post(payload))
            continue;
        if (!session.outbox->isClosing()) {
            log(QStringLiteral("[警告] %1 的发送队列积压，主动断开该客户端").arg(session.name));
            session.outbox->requestClose();
        }
    }
}

void ChatRoom::broadcastUserList()
{
    const QJsonObject frame = ChatProtocol::makeUserList(onlineUsers());
    broadcast(frame);
    emit onlineUsersChanged(onlineUsers());
}

void ChatRoom::log(const QString &text)
{
    emit logLine(text);
}

int ChatRoom::findSessionByName(const QString &name) const
{
    const int id = m_nameIndex.value(name.toCaseFolded(), -1);
    if (id < 0 || !m_sessions.contains(id))
        return -1;
    return id;
}

QString ChatRoom::shortText(const QString &text) const
{
    QString oneLine = text;
    oneLine.replace(QLatin1Char('\n'), QLatin1Char(' '));
    oneLine.replace(QLatin1Char('\t'), QLatin1Char(' '));
    if (oneLine.size() > 80)
        oneLine = oneLine.left(77) + QStringLiteral("...");
    return oneLine;
}
