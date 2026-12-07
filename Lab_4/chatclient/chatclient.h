#ifndef CHATCLIENT_H
#define CHATCLIENT_H

#include <QObject>
#include <QStringList>

#include "appconfig.h"
#include "chatprotocol.h"

class QTcpSocket;
class QTimer;

// ---------------------------------------------------------------------------
// 客户端连接管理：非阻塞 QTcpSocket，运行在 GUI 主线程。
//
// * 所有网络读写都通过信号槽异步完成，不会阻塞界面；
// * 登录成功后按固定间隔发送心跳，长时间收不到服务器数据则判定掉线；
// * 非用户主动断开时按固定间隔自动重连，并在重连成功后自动重新登录；
// * 登录被拒绝（重名、昵称非法、版本不一致）时停止重连。
// ---------------------------------------------------------------------------
class ChatClient : public QObject
{
    Q_OBJECT

public:
    enum State {
        Disconnected,
        Connecting,
        Online,
        Reconnecting
    };
    Q_ENUM(State)

    explicit ChatClient(QObject *parent = nullptr);
    ~ChatClient() override;

    void setReconnectInterval(int milliseconds) { m_reconnectInterval = milliseconds; }

    void connectToServer(const QString &host, quint16 port, const QString &name);
    void disconnectFromServer(bool graceful = true);

    void sendMessage(const QString &text);
    void sendPrivateMessage(const QString &target, const QString &text);

    State state() const { return m_state; }
    bool isOnline() const { return m_state == Online && m_loggedIn; }
    QString userName() const { return m_name; }

signals:
    void stateChanged(int state, const QString &text);
    void loginSucceeded(const QStringList &users);
    void loginFailed(const QString &reason);
    void userListChanged(const QStringList &users);
    void messageReceived(const QString &sender, const QString &text,
                         const QString &time, qint64 seq);
    void privateReceived(const QString &sender, const QString &target,
                         const QString &text, const QString &time, qint64 seq);
    void systemMessage(const QString &text, const QString &time);
    void serverError(const QString &code, const QString &text);
    void rttMeasured(qint64 milliseconds);

private slots:
    void onConnected();
    void onReadyRead();
    void onDisconnected();
    void onReconnectTimeout();
    void onHeartbeatTick();
    void onConnectTimeout();

private:
    void attemptConnect();
    void resetSocket();
    void handleConnectionLost(const QString &reason);
    void scheduleReconnect(const QString &reason);
    void handleFrame(const QJsonObject &frame);
    void sendFrame(const QJsonObject &frame);
    void setState(State state, const QString &text);

    QTcpSocket *m_socket = nullptr;
    QTimer *m_connectTimer = nullptr;
    QTimer *m_heartbeatTimer = nullptr;
    QTimer *m_reconnectTimer = nullptr;

    ChatProtocol::FrameReader m_reader;
    QString m_host;
    quint16 m_port = 0;
    QString m_name;

    State m_state = Disconnected;
    int m_reconnectInterval = ChatDefaults::kReconnectIntervalMs;
    int m_reconnectAttempt = 0;

    bool m_userClosing = false;
    bool m_autoReconnect = true;
    bool m_loggedIn = false;
    bool m_everLoggedIn = false;
    bool m_disconnectHandled = false;
    bool m_loginFailureReported = false;
    qint64 m_lastServerActivity = 0;
};

#endif // CHATCLIENT_H
