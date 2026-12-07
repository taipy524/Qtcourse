#ifndef CHATROOM_H
#define CHATROOM_H

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QSharedPointer>
#include <QStringList>

#include "outbox.h"

// ---------------------------------------------------------------------------
// 聊天室核心：用户表、消息路由与序号分配。
//
// ChatRoom 始终属于服务器主线程，所有槽都由 SessionWorker 通过队列连接投递
// 到主线程执行，因此 m_sessions / m_nameIndex / m_seq 不需要加锁。
// ---------------------------------------------------------------------------
class ChatRoom : public QObject
{
    Q_OBJECT

public:
    explicit ChatRoom(QObject *parent = nullptr);

    int addSession(const QString &peer, const QSharedPointer<Outbox> &outbox);
    void setSessionPeer(int sessionId, const QString &peer);
    void handleFrame(int sessionId, const QJsonObject &frame);
    void removeSession(int sessionId, const QString &reason);

    void shutdownAll();            // 服务器停止：通知所有客户端后关闭
    void disconnectAllClients();   // 只断开所有客户端，继续监听
    void clearAll();

    int onlineCount() const;
    int sessionCount() const { return m_sessions.size(); }
    qint64 messageCount() const { return m_messageCount; }
    QStringList onlineUsers() const;

signals:
    void logLine(const QString &text);
    void onlineUsersChanged(const QStringList &users);
    void statisticsChanged();

private:
    struct Session
    {
        int id = 0;
        QString name;
        QString peer;
        bool loggedIn = false;
        QSharedPointer<Outbox> outbox;
        QDateTime connectedAt;
        QString closeNote;   // 主动退出/登录被拒等原因，用于日志
    };

    void handleLogin(int sessionId, const QJsonObject &frame);
    void handleMessage(int sessionId, const QJsonObject &frame);
    void handlePrivate(int sessionId, const QJsonObject &frame);
    void handlePing(int sessionId, const QJsonObject &frame);

    void sendTo(int sessionId, const QJsonObject &frame);
    void sendError(int sessionId, const QString &code, const QString &text);
    void broadcast(const QJsonObject &frame);
    void broadcastUserList();
    void log(const QString &text);

    int findSessionByName(const QString &name) const;
    QString shortText(const QString &text) const;

    QHash<int, Session> m_sessions;
    QHash<QString, int> m_nameIndex;   // 昵称 caseFolded -> sessionId
    int m_nextSessionId = 1;
    qint64 m_seq = 0;
    qint64 m_messageCount = 0;
    bool m_shuttingDown = false;
};

#endif // CHATROOM_H
