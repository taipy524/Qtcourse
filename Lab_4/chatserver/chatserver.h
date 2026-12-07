#ifndef CHATSERVER_H
#define CHATSERVER_H

#include <QTcpServer>
#include <QThreadPool>
#include <QString>

class ChatRoom;

// ---------------------------------------------------------------------------
// 线程池服务器：
//   * QTcpServer 属于主线程，只负责 accept；
//   * 重写 incomingConnection 直接拿到 socket 描述符，不创建临时 QTcpSocket，
//     因此不存在“描述符随临时对象析构被关闭”或对象跨线程的问题；
//   * 每个连接封装成 ConnectionTask 交给 QThreadPool；
//   * 线程池满时立即回复 busy 错误并断开，不会把新连接无限排队。
// ---------------------------------------------------------------------------
class ChatServer : public QTcpServer
{
    Q_OBJECT

public:
    explicit ChatServer(ChatRoom *room, QObject *parent = nullptr);
    ~ChatServer() override;

    bool start(quint16 port, int poolSize, QString *error = nullptr);
    void stop();
    void disconnectAllClients();

    bool isRunning() const { return isListening(); }
    quint16 port() const { return serverPort(); }
    int activeThreadCount() const { return m_pool->activeThreadCount(); }
    int maxThreadCount() const { return m_pool->maxThreadCount(); }

signals:
    void logLine(const QString &text);

protected:
    void incomingConnection(qintptr socketDescriptor) override;

private:
    void rejectBusy(qintptr socketDescriptor, const QString &peer);

    ChatRoom *m_room;
    QThreadPool *m_pool;
};

#endif // CHATSERVER_H
