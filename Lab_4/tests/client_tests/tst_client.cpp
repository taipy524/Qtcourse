#include <QtTest>

#include "chatclient.h"
#include "chatprotocol.h"
#include "chatroom.h"
#include "chatserver.h"

#include <QSignalSpy>

namespace {

class ServerFixture
{
public:
    ChatRoom room;
    ChatServer server{&room};
    quint16 port = 0;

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
};

QStringList lastUserList(const QSignalSpy &spy)
{
    if (spy.isEmpty())
        return QStringList();
    return spy.last().at(0).toStringList();
}

} // namespace

class ClientTest : public QObject
{
    Q_OBJECT

private slots:
    void loginAndMessaging();
    void duplicateNameRejected();
    void invalidNameRejected();
    void autoReconnectAfterServerDropsClients();
    void reconnectStateAfterServerStop();
};

void ClientTest::loginAndMessaging()
{
    ServerFixture fixture;
    QVERIFY(fixture.start());

    ChatClient alice;
    ChatClient bob;
    alice.setReconnectInterval(200);
    bob.setReconnectInterval(200);

    QSignalSpy aliceLogin(&alice, &ChatClient::loginSucceeded);
    QSignalSpy aliceUsers(&alice, &ChatClient::userListChanged);

    alice.connectToServer(QStringLiteral("127.0.0.1"), fixture.port, QStringLiteral("alice"));
    QVERIFY(aliceLogin.wait(5000));
    QCOMPARE(aliceLogin.count(), 1);
    QVERIFY(alice.isOnline());
    QCOMPARE(aliceLogin.first().at(0).toStringList(), QStringList{QStringLiteral("alice")});

    QSignalSpy bobLogin(&bob, &ChatClient::loginSucceeded);
    bob.connectToServer(QStringLiteral("127.0.0.1"), fixture.port, QStringLiteral("bob"));
    QVERIFY(bobLogin.wait(5000));
    QVERIFY(bob.isOnline());

    QTRY_VERIFY_WITH_TIMEOUT(
        lastUserList(aliceUsers) == QStringList({QStringLiteral("alice"), QStringLiteral("bob")}),
        4000);

    QSignalSpy aliceMessages(&alice, &ChatClient::messageReceived);
    QSignalSpy bobMessages(&bob, &ChatClient::messageReceived);

    alice.sendMessage(QStringLiteral("大家好"));
    QVERIFY(bobMessages.wait(4000));
    QCOMPARE(bobMessages.first().at(0).toString(), QStringLiteral("alice"));
    QCOMPARE(bobMessages.first().at(1).toString(), QStringLiteral("大家好"));

    QTRY_VERIFY_WITH_TIMEOUT(aliceMessages.count() >= 1, 4000);
    QCOMPARE(aliceMessages.first().at(1).toString(), QStringLiteral("大家好"));

    QSignalSpy bobPrivate(&bob, &ChatClient::privateReceived);
    alice.sendPrivateMessage(QStringLiteral("bob"), QStringLiteral("悄悄话"));
    QVERIFY(bobPrivate.wait(4000));
    QCOMPARE(bobPrivate.first().at(0).toString(), QStringLiteral("alice"));
    QCOMPARE(bobPrivate.first().at(1).toString(), QStringLiteral("bob"));
    QCOMPARE(bobPrivate.first().at(2).toString(), QStringLiteral("悄悄话"));

    QCOMPARE(fixture.room.onlineCount(), 2);
    alice.disconnectFromServer(true);
    bob.disconnectFromServer(true);
}

void ClientTest::duplicateNameRejected()
{
    ServerFixture fixture;
    QVERIFY(fixture.start());

    ChatClient alice;
    alice.setReconnectInterval(200);
    QSignalSpy login(&alice, &ChatClient::loginSucceeded);
    alice.connectToServer(QStringLiteral("127.0.0.1"), fixture.port, QStringLiteral("alice"));
    QVERIFY(login.wait(5000));

    ChatClient duplicate;
    duplicate.setReconnectInterval(200);
    QSignalSpy failed(&duplicate, &ChatClient::loginFailed);
    duplicate.connectToServer(QStringLiteral("127.0.0.1"), fixture.port, QStringLiteral("alice"));

    QVERIFY(failed.wait(5000));
    QVERIFY(failed.first().at(0).toString().contains(QStringLiteral("已被占用")));
    QVERIFY(!duplicate.isOnline());

    duplicate.disconnectFromServer(true);
    alice.disconnectFromServer(true);
}

void ClientTest::invalidNameRejected()
{
    ServerFixture fixture;
    QVERIFY(fixture.start());

    ChatClient client;
    client.setReconnectInterval(200);
    QSignalSpy failed(&client, &ChatClient::loginFailed);
    client.connectToServer(QStringLiteral("127.0.0.1"), fixture.port, QStringLiteral("bad name"));

    QVERIFY(failed.wait(5000));
    QVERIFY(!failed.first().at(0).toString().isEmpty());
    QVERIFY(!client.isOnline());
    client.disconnectFromServer(true);
}

void ClientTest::autoReconnectAfterServerDropsClients()
{
    ServerFixture fixture;
    QVERIFY(fixture.start());

    ChatClient alice;
    alice.setReconnectInterval(200);
    QSignalSpy login(&alice, &ChatClient::loginSucceeded);
    alice.connectToServer(QStringLiteral("127.0.0.1"), fixture.port, QStringLiteral("alice"));
    QVERIFY(login.wait(5000));
    QCOMPARE(login.count(), 1);

    fixture.server.disconnectAllClients();

    // 客户端收到 shutdown/断开后自动重连，并自动重新登录
    QTRY_VERIFY_WITH_TIMEOUT(login.count() >= 2, 7000);
    QVERIFY(alice.isOnline());
    QCOMPARE(fixture.room.onlineCount(), 1);

    alice.disconnectFromServer(true);
}

void ClientTest::reconnectStateAfterServerStop()
{
    ServerFixture fixture;
    QVERIFY(fixture.start());

    ChatClient alice;
    alice.setReconnectInterval(200);
    QSignalSpy login(&alice, &ChatClient::loginSucceeded);
    alice.connectToServer(QStringLiteral("127.0.0.1"), fixture.port, QStringLiteral("alice"));
    QVERIFY(login.wait(5000));

    fixture.server.stop();

    QTRY_VERIFY_WITH_TIMEOUT(alice.state() == ChatClient::Reconnecting, 4000);
    QVERIFY(!alice.isOnline());
    QVERIFY(!fixture.server.isRunning());

    alice.disconnectFromServer(true);
    QCOMPARE(alice.state(), ChatClient::Disconnected);
}

QTEST_GUILESS_MAIN(ClientTest)

#include "tst_client.moc"
