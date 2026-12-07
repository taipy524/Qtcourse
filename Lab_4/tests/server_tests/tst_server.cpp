#include <QtTest>

#include "appconfig.h"
#include "chatprotocol.h"
#include "chatroom.h"
#include "chatserver.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QHostAddress>
#include <QJsonObject>
#include <QSet>
#include <QTcpSocket>
#include <QThread>

#include <functional>
#include <limits>

namespace {

void pumpEvents(int budgetMs = 5)
{
    QCoreApplication::processEvents(QEventLoop::AllEvents, budgetMs);
    QThread::msleep(1);
}

// 测试用裸协议客户端：直接使用 QTcpSocket + 与生产代码相同的 FrameReader。
class TestClient
{
public:
    TestClient()
        : socket(new QTcpSocket)
    {
        QObject::connect(socket, &QTcpSocket::readyRead, [this]() {
            bool overflow = false;
            QList<QByteArray> lines;
            reader.append(socket->readAll(), &lines, &overflow);
            for (const QByteArray &line : lines) {
                QJsonObject frame;
                if (ChatProtocol::decodeFrame(line, &frame))
                    frames.append(frame);
            }
        });
    }

    ~TestClient()
    {
        socket->disconnect();
        socket->abort();
        delete socket;
    }

    bool connectTo(quint16 port, int timeoutMs = 3000)
    {
        socket->connectToHost(QHostAddress::LocalHost, port);
        QElapsedTimer timer;
        timer.start();
        while (socket->state() != QAbstractSocket::ConnectedState
               && timer.elapsed() < timeoutMs) {
            pumpEvents();
        }
        return socket->state() == QAbstractSocket::ConnectedState;
    }

    bool waitForDisconnected(int timeoutMs = 3000)
    {
        QElapsedTimer timer;
        timer.start();
        while (socket->state() != QAbstractSocket::UnconnectedState
               && timer.elapsed() < timeoutMs) {
            pumpEvents();
        }
        return socket->state() == QAbstractSocket::UnconnectedState;
    }

    void send(const QJsonObject &frame)
    {
        socket->write(ChatProtocol::encodeFrame(frame));
        socket->flush();
    }

    void sendRaw(const QByteArray &data)
    {
        socket->write(data);
        socket->flush();
    }

    void pump(int milliseconds = 5)
    {
        pumpEvents(milliseconds);
    }

    QJsonObject takeFrameWhere(const QString &type,
                               const std::function<bool(const QJsonObject &)> &predicate,
                               int timeoutMs = 3000)
    {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < timeoutMs) {
            for (int i = 0; i < frames.size(); ++i) {
                const QJsonObject &frame = frames.at(i);
                if (ChatProtocol::typeOf(frame) == type && predicate(frame))
                    return frames.takeAt(i);
            }
            pumpEvents();
        }
        return QJsonObject();
    }

    QJsonObject takeFrame(const QString &type, int timeoutMs = 3000)
    {
        const QList<QJsonObject> result = takeFrames(type, 1, timeoutMs);
        return result.isEmpty() ? QJsonObject() : result.first();
    }

    QList<QJsonObject> takeFrames(const QString &type, int count, int timeoutMs = 3000)
    {
        QList<QJsonObject> result;
        QElapsedTimer timer;
        timer.start();

        while (result.size() < count) {
            for (int i = 0; i < frames.size() && result.size() < count;) {
                if (ChatProtocol::typeOf(frames.at(i)) == type)
                    result.append(frames.takeAt(i));
                else
                    ++i;
            }
            if (result.size() >= count)
                break;
            if (timer.elapsed() >= timeoutMs)
                break;
            pumpEvents();
        }
        return result;
    }

    int countFrames(const QString &type) const
    {
        int count = 0;
        for (const QJsonObject &frame : frames) {
            if (ChatProtocol::typeOf(frame) == type)
                ++count;
        }
        return count;
    }

    QStringList lastUserList() const
    {
        for (int i = frames.size() - 1; i >= 0; --i) {
            if (ChatProtocol::typeOf(frames.at(i)) == QLatin1String("userlist"))
                return ChatProtocol::usersOf(frames.at(i));
        }
        return QStringList();
    }

    QTcpSocket *socket;
    ChatProtocol::FrameReader reader;
    QList<QJsonObject> frames;
};

class ServerFixture
{
public:
    ChatRoom room;
    ChatServer server{&room};
    QStringList logs;
    quint16 port = 0;

    ServerFixture()
    {
        // ChatServer 会把 ChatRoom 的日志转发到自己的 logLine，
        // 这里只订阅一处，避免同一条日志被记录两次。
        QObject::connect(&server, &ChatServer::logLine, [this](const QString &line) {
            logs.append(line);
        });
    }

    ~ServerFixture()
    {
        server.stop();
    }

    bool start(int poolSize = 8)
    {
        QString error;
        if (!server.start(0, poolSize, &error)) {
            qWarning("server start failed: %s", qPrintable(error));
            return false;
        }
        port = server.port();
        return true;
    }

    bool waitFor(const std::function<bool()> &predicate, int timeoutMs = 3000)
    {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < timeoutMs) {
            if (predicate())
                return true;
            pumpEvents();
        }
        return predicate();
    }

    QString logText() const { return logs.join(QLatin1Char('\n')); }
};

bool login(TestClient &client, const QString &name)
{
    client.send(ChatProtocol::makeLogin(name));
    return !client.takeFrame(QStringLiteral("login_ok"), 3000).isEmpty();
}

} // namespace

class ServerTest : public QObject
{
    Q_OBJECT

private slots:
    void loginAndUserListConsistency();
    void broadcastOrderAndNoDuplicates();
    void privateMessageOnlyForSenderAndTarget();
    void privateMessageToOfflineUserIsRejected();
    void abruptDisconnectUpdatesUserList();
    void rapidMessagesAreNotLostOrDuplicated();
    void invalidFramesAndDuplicateName();
    void threadPoolSaturationIsRejected();
    void pingPong();
    void serverStopNotifiesClients();
};

void ServerTest::loginAndUserListConsistency()
{
    ServerFixture fixture;
    QVERIFY(fixture.start());

    TestClient alice;
    TestClient bob;
    TestClient carol;
    TestClient dave;

    QVERIFY(alice.connectTo(fixture.port));
    QVERIFY(bob.connectTo(fixture.port));
    QVERIFY(carol.connectTo(fixture.port));
    QVERIFY(dave.connectTo(fixture.port));

    QVERIFY(login(alice, QStringLiteral("alice")));
    QVERIFY(login(bob, QStringLiteral("bob")));
    QVERIFY(login(carol, QStringLiteral("carol")));
    QVERIFY(login(dave, QStringLiteral("dave")));

    const QStringList expected{QStringLiteral("alice"), QStringLiteral("bob"),
                               QStringLiteral("carol"), QStringLiteral("dave")};

    QVERIFY(fixture.waitFor([&]() {
        return alice.lastUserList() == expected && bob.lastUserList() == expected
               && carol.lastUserList() == expected && dave.lastUserList() == expected;
    }, 4000));

    QCOMPARE(fixture.room.onlineCount(), 4);
    QCOMPARE(fixture.room.onlineUsers(), expected);
    QVERIFY(fixture.logText().contains(QStringLiteral("[登录] dave")));
}

void ServerTest::broadcastOrderAndNoDuplicates()
{
    ServerFixture fixture;
    QVERIFY(fixture.start());

    TestClient alice;
    TestClient bob;
    TestClient carol;
    QVERIFY(alice.connectTo(fixture.port));
    QVERIFY(bob.connectTo(fixture.port));
    QVERIFY(carol.connectTo(fixture.port));
    QVERIFY(login(alice, QStringLiteral("alice")));
    QVERIFY(login(bob, QStringLiteral("bob")));
    QVERIFY(login(carol, QStringLiteral("carol")));

    QVERIFY(fixture.waitFor([&]() {
        return alice.lastUserList().size() == 3 && bob.lastUserList().size() == 3
               && carol.lastUserList().size() == 3;
    }));

    for (int i = 0; i < 5; ++i) {
        alice.send(ChatProtocol::makeMessageRequest(QStringLiteral("消息 %1").arg(i)));
    }

    QList<QJsonObject> aliceFrames = alice.takeFrames(QStringLiteral("message"), 5, 5000);
    QList<QJsonObject> bobFrames = bob.takeFrames(QStringLiteral("message"), 5, 5000);
    QList<QJsonObject> carolFrames = carol.takeFrames(QStringLiteral("message"), 5, 5000);

    QCOMPARE(aliceFrames.size(), 5);
    QCOMPARE(bobFrames.size(), 5);
    QCOMPARE(carolFrames.size(), 5);

    // 等待一小段时间，确认没有额外的重复广播
    alice.pump(300);
    bob.pump(300);
    carol.pump(300);
    QCOMPARE(alice.countFrames(QStringLiteral("message")), 0);
    QCOMPARE(bob.countFrames(QStringLiteral("message")), 0);

    QSet<qint64> seqs;
    for (int i = 0; i < 5; ++i) {
        const QString expectedText = QStringLiteral("消息 %1").arg(i);
        QCOMPARE(ChatProtocol::stringField(aliceFrames.at(i), QStringLiteral("text")), expectedText);
        QCOMPARE(ChatProtocol::stringField(bobFrames.at(i), QStringLiteral("text")), expectedText);
        QCOMPARE(ChatProtocol::stringField(carolFrames.at(i), QStringLiteral("text")), expectedText);
        QCOMPARE(ChatProtocol::stringField(aliceFrames.at(i), QStringLiteral("sender")),
                 QStringLiteral("alice"));

        const qint64 seq = ChatProtocol::seqOf(aliceFrames.at(i));
        QVERIFY(!seqs.contains(seq));
        seqs.insert(seq);
        QCOMPARE(ChatProtocol::seqOf(bobFrames.at(i)), seq);
        QCOMPARE(ChatProtocol::seqOf(carolFrames.at(i)), seq);
    }

    QCOMPARE(fixture.room.messageCount(), qint64(5));
    QCOMPARE(fixture.logText().count(QStringLiteral("[广播]")), 5);
}

void ServerTest::privateMessageOnlyForSenderAndTarget()
{
    ServerFixture fixture;
    QVERIFY(fixture.start());

    TestClient alice;
    TestClient bob;
    TestClient carol;
    QVERIFY(alice.connectTo(fixture.port));
    QVERIFY(bob.connectTo(fixture.port));
    QVERIFY(carol.connectTo(fixture.port));
    QVERIFY(login(alice, QStringLiteral("alice")));
    QVERIFY(login(bob, QStringLiteral("bob")));
    QVERIFY(login(carol, QStringLiteral("carol")));

    alice.send(ChatProtocol::makePrivateRequest(QStringLiteral("carol"), QStringLiteral("悄悄话")));

    const QJsonObject alicePrivate = alice.takeFrame(QStringLiteral("private"), 3000);
    const QJsonObject carolPrivate = carol.takeFrame(QStringLiteral("private"), 3000);
    QVERIFY(!alicePrivate.isEmpty());
    QVERIFY(!carolPrivate.isEmpty());

    QCOMPARE(ChatProtocol::stringField(alicePrivate, QStringLiteral("sender")), QStringLiteral("alice"));
    QCOMPARE(ChatProtocol::stringField(alicePrivate, QStringLiteral("target")), QStringLiteral("carol"));
    QCOMPARE(ChatProtocol::stringField(alicePrivate, QStringLiteral("text")), QStringLiteral("悄悄话"));
    QCOMPARE(ChatProtocol::seqOf(alicePrivate), ChatProtocol::seqOf(carolPrivate));

    QVERIFY(bob.takeFrames(QStringLiteral("private"), 1, 700).isEmpty());
    QCOMPARE(bob.countFrames(QStringLiteral("message")), 0);
    QCOMPARE(alice.countFrames(QStringLiteral("message")), 0);
    QCOMPARE(carol.countFrames(QStringLiteral("message")), 0);
    QVERIFY(fixture.logText().contains(QStringLiteral("[私聊] alice → carol")));
}

void ServerTest::privateMessageToOfflineUserIsRejected()
{
    ServerFixture fixture;
    QVERIFY(fixture.start());

    TestClient alice;
    QVERIFY(alice.connectTo(fixture.port));
    QVERIFY(login(alice, QStringLiteral("alice")));

    alice.send(ChatProtocol::makePrivateRequest(QStringLiteral("nobody"), QStringLiteral("hi")));
    const QJsonObject error = alice.takeFrame(QStringLiteral("error"), 3000);
    QVERIFY(!error.isEmpty());
    QCOMPARE(ChatProtocol::stringField(error, QStringLiteral("code")), QStringLiteral("user_offline"));

    alice.send(ChatProtocol::makePrivateRequest(QStringLiteral("alice"), QStringLiteral("hi")));
    const QJsonObject selfError = alice.takeFrame(QStringLiteral("error"), 3000);
    QVERIFY(!selfError.isEmpty());
    QCOMPARE(ChatProtocol::stringField(selfError, QStringLiteral("code")), QStringLiteral("self_private"));
}

void ServerTest::abruptDisconnectUpdatesUserList()
{
    ServerFixture fixture;
    QVERIFY(fixture.start());

    TestClient alice;
    TestClient bob;
    TestClient carol;
    QVERIFY(alice.connectTo(fixture.port));
    QVERIFY(bob.connectTo(fixture.port));
    QVERIFY(carol.connectTo(fixture.port));
    QVERIFY(login(alice, QStringLiteral("alice")));
    QVERIFY(login(bob, QStringLiteral("bob")));
    QVERIFY(login(carol, QStringLiteral("carol")));

    QVERIFY(fixture.waitFor([&]() { return fixture.room.onlineCount() == 3; }));

    bob.socket->abort(); // 模拟客户端进程崩溃，没有 leave 报文

    QVERIFY(fixture.waitFor([&]() {
        return fixture.room.onlineCount() == 2
               && alice.lastUserList() == QStringList({QStringLiteral("alice"), QStringLiteral("carol")})
               && carol.lastUserList() == QStringList({QStringLiteral("alice"), QStringLiteral("carol")});
    }, 4000));

    const QJsonObject leaveNotice = alice.takeFrameWhere(
        QStringLiteral("system"),
        [](const QJsonObject &frame) {
            return ChatProtocol::stringField(frame, QStringLiteral("text"))
                .contains(QStringLiteral("bob 离开聊天室"));
        },
        3000);
    QVERIFY(!leaveNotice.isEmpty());

    QVERIFY(fixture.logText().contains(QStringLiteral("[退出] bob")));
}

void ServerTest::rapidMessagesAreNotLostOrDuplicated()
{
    ServerFixture fixture;
    QVERIFY(fixture.start());

    TestClient alice;
    TestClient bob;
    TestClient carol;
    QVERIFY(alice.connectTo(fixture.port));
    QVERIFY(bob.connectTo(fixture.port));
    QVERIFY(carol.connectTo(fixture.port));
    QVERIFY(login(alice, QStringLiteral("alice")));
    QVERIFY(login(bob, QStringLiteral("bob")));
    QVERIFY(login(carol, QStringLiteral("carol")));

    QVERIFY(fixture.waitFor([&]() {
        return alice.lastUserList().size() == 3 && bob.lastUserList().size() == 3;
    }));

    const int perClient = 50;
    for (int i = 0; i < perClient; ++i) {
        alice.send(ChatProtocol::makeMessageRequest(QStringLiteral("a-%1").arg(i)));
        bob.send(ChatProtocol::makeMessageRequest(QStringLiteral("b-%1").arg(i)));
        carol.send(ChatProtocol::makeMessageRequest(QStringLiteral("c-%1").arg(i)));
    }

    const int total = perClient * 3;
    const QList<QJsonObject> aliceFrames = alice.takeFrames(QStringLiteral("message"), total, 15000);
    const QList<QJsonObject> bobFrames = bob.takeFrames(QStringLiteral("message"), total, 15000);
    const QList<QJsonObject> carolFrames = carol.takeFrames(QStringLiteral("message"), total, 15000);

    QCOMPARE(aliceFrames.size(), total);
    QCOMPARE(bobFrames.size(), total);
    QCOMPARE(carolFrames.size(), total);

    QSet<qint64> seqs;
    qint64 minSeq = std::numeric_limits<qint64>::max();
    qint64 maxSeq = 0;
    for (const QJsonObject &frame : aliceFrames) {
        const qint64 seq = ChatProtocol::seqOf(frame);
        QVERIFY(!seqs.contains(seq));
        seqs.insert(seq);
        minSeq = qMin(minSeq, seq);
        maxSeq = qMax(maxSeq, seq);
    }
    QCOMPARE(seqs.size(), total);
    QCOMPARE(maxSeq - minSeq + 1, static_cast<qint64>(total));

    QCOMPARE(fixture.room.messageCount(), static_cast<qint64>(total));
    QCOMPARE(fixture.room.onlineCount(), 3);
    QCOMPARE(fixture.logText().count(QStringLiteral("[广播]")), total);
}

void ServerTest::invalidFramesAndDuplicateName()
{
    ServerFixture fixture;
    QVERIFY(fixture.start());

    TestClient invalid;
    QVERIFY(invalid.connectTo(fixture.port));
    invalid.sendRaw("{not json}\n");
    const QJsonObject error = invalid.takeFrame(QStringLiteral("error"), 3000);
    QVERIFY(!error.isEmpty());
    QCOMPARE(ChatProtocol::stringField(error, QStringLiteral("code")), QStringLiteral("bad_json"));

    // 连续非法报文达到阈值后服务器主动断开，但进程必须保持运行
    invalid.sendRaw("bad-1\nbad-2\nbad-3\n");
    QVERIFY(invalid.waitForDisconnected(4000));

    TestClient alice;
    TestClient duplicate;
    QVERIFY(alice.connectTo(fixture.port));
    QVERIFY(login(alice, QStringLiteral("alice")));

    QVERIFY(duplicate.connectTo(fixture.port));
    duplicate.send(ChatProtocol::makeLogin(QStringLiteral("ALICE")));
    const QJsonObject taken = duplicate.takeFrame(QStringLiteral("error"), 3000);
    QVERIFY(!taken.isEmpty());
    QCOMPARE(ChatProtocol::stringField(taken, QStringLiteral("code")), QStringLiteral("name_taken"));
    QVERIFY(duplicate.waitForDisconnected(4000));

    QCOMPARE(fixture.room.onlineCount(), 1);
    QVERIFY(fixture.server.isRunning());
}

void ServerTest::threadPoolSaturationIsRejected()
{
    ServerFixture fixture;
    QVERIFY(fixture.start(2)); // 只有 2 个工作线程

    TestClient first;
    TestClient second;
    QVERIFY(first.connectTo(fixture.port));
    QVERIFY(second.connectTo(fixture.port));
    QVERIFY(login(first, QStringLiteral("first")));
    QVERIFY(login(second, QStringLiteral("second")));

    TestClient third;
    // 服务器可能完成握手后立刻回 busy 并关闭，客户端连接状态存在时间极短，
    // 因此不要求 connectTo 返回 true，直接等待 busy 错误帧。
    third.connectTo(fixture.port);
    const QJsonObject error = third.takeFrame(QStringLiteral("error"), 3000);
    QVERIFY(!error.isEmpty());
    QCOMPARE(ChatProtocol::stringField(error, QStringLiteral("code")), QStringLiteral("busy"));
    QVERIFY(third.waitForDisconnected(4000));

    QCOMPARE(fixture.room.onlineCount(), 2);
    QVERIFY(fixture.logText().contains(QStringLiteral("[拒绝] 线程池已满")));
}

void ServerTest::pingPong()
{
    ServerFixture fixture;
    QVERIFY(fixture.start());

    TestClient alice;
    QVERIFY(alice.connectTo(fixture.port));
    QVERIFY(login(alice, QStringLiteral("alice")));

    alice.send(ChatProtocol::makePing(987654321));
    const QJsonObject pong = alice.takeFrame(QStringLiteral("pong"), 3000);
    QVERIFY(!pong.isEmpty());
    QCOMPARE(static_cast<qint64>(pong.value(QStringLiteral("t")).toDouble()), qint64(987654321));
}

void ServerTest::serverStopNotifiesClients()
{
    ServerFixture fixture;
    QVERIFY(fixture.start());

    TestClient alice;
    TestClient bob;
    QVERIFY(alice.connectTo(fixture.port));
    QVERIFY(bob.connectTo(fixture.port));
    QVERIFY(login(alice, QStringLiteral("alice")));
    QVERIFY(login(bob, QStringLiteral("bob")));

    fixture.server.stop();

    const QJsonObject shutdown = alice.takeFrame(QStringLiteral("shutdown"), 3000);
    QVERIFY(!shutdown.isEmpty());
    QCOMPARE(ChatProtocol::stringField(shutdown, QStringLiteral("text")),
             QStringLiteral("服务器正在停止，连接即将断开"));

    QVERIFY(alice.waitForDisconnected(4000));
    QVERIFY(bob.waitForDisconnected(4000));
    QVERIFY(!fixture.server.isRunning());
    QCOMPARE(fixture.room.onlineCount(), 0);
}

QTEST_GUILESS_MAIN(ServerTest)

#include "tst_server.moc"
