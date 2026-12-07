#include <QtTest>

#include "appconfig.h"
#include "chatprotocol.h"

#include <QJsonArray>
#include <QJsonDocument>

class ProtocolTest : public QObject
{
    Q_OBJECT

private slots:
    void encodeDecodeRoundTrip();
    void decodeRejectsInvalidFrames();
    void frameReaderHandlesSplitAndMultipleFrames();
    void frameReaderDetectsOversize();
    void nameValidation();
    void textValidation();
    void cleanTextRemovesControlCharacters();
    void buildersContainExpectedFields();
    void usersFieldIgnoresNonStrings();
};

void ProtocolTest::encodeDecodeRoundTrip()
{
    const QJsonObject original = ChatProtocol::makeBroadcastMessage(
        QStringLiteral("雷语"), QStringLiteral("你好，世界 🙂"), QStringLiteral("12:00:01"), 42);

    const QByteArray encoded = ChatProtocol::encodeFrame(original);
    QVERIFY(encoded.endsWith('\n'));
    QCOMPARE(encoded.count("\n"), 1);

    QJsonObject decoded;
    QString error;
    QVERIFY2(ChatProtocol::decodeFrame(encoded.trimmed(), &decoded, &error), qPrintable(error));

    QCOMPARE(ChatProtocol::typeOf(decoded), QStringLiteral("message"));
    QCOMPARE(ChatProtocol::stringField(decoded, QStringLiteral("sender")), QStringLiteral("雷语"));
    QCOMPARE(ChatProtocol::stringField(decoded, QStringLiteral("text")), QStringLiteral("你好，世界 🙂"));
    QCOMPARE(ChatProtocol::seqOf(decoded), qint64(42));
    QCOMPARE(ChatProtocol::stringField(decoded, QStringLiteral("time")), QStringLiteral("12:00:01"));
}

void ProtocolTest::decodeRejectsInvalidFrames()
{
    QJsonObject frame;
    QString error;

    QVERIFY(!ChatProtocol::decodeFrame("{not json", &frame, &error));
    QVERIFY(!error.isEmpty());

    error.clear();
    QVERIFY(!ChatProtocol::decodeFrame("[1,2,3]", &frame, &error));
    QVERIFY(error.contains(QStringLiteral("对象")));

    error.clear();
    QVERIFY(!ChatProtocol::decodeFrame("{\"text\":\"hi\"}", &frame, &error));
    QVERIFY(error.contains(QStringLiteral("type")));

    QVERIFY(ChatProtocol::decodeFrame("{\"type\":\"ping\",\"t\":1}", &frame, &error));
    QCOMPARE(ChatProtocol::typeOf(frame), QStringLiteral("ping"));
}

void ProtocolTest::frameReaderHandlesSplitAndMultipleFrames()
{
    ChatProtocol::FrameReader reader;
    QList<QByteArray> lines;

    reader.append("{\"type\":\"pi", &lines, nullptr);
    QCOMPARE(lines.size(), 0);
    QVERIFY(reader.bufferedBytes() > 0);

    reader.append("ng\"}\n{\"type\":\"leave\"}\r\n", &lines, nullptr);
    QCOMPARE(lines.size(), 2);
    QCOMPARE(lines.at(0), QByteArray("{\"type\":\"ping\"}"));
    QCOMPARE(lines.at(1), QByteArray("{\"type\":\"leave\"}"));

    lines.clear();
    reader.append("\n\n", &lines, nullptr);
    QCOMPARE(lines.size(), 0);
}

void ProtocolTest::frameReaderDetectsOversize()
{
    ChatProtocol::FrameReader reader;
    QList<QByteArray> lines;
    bool overflow = false;

    reader.append(QByteArray(ChatDefaults::kMaxFrameBytes + 1, 'x'), &lines, &overflow);
    QVERIFY(overflow);
    QCOMPARE(lines.size(), 0);
    QCOMPARE(reader.bufferedBytes(), 0);
}

void ProtocolTest::nameValidation()
{
    QString error;

    QVERIFY(ChatProtocol::isValidName(QStringLiteral("雷语"), &error));
    QVERIFY(ChatProtocol::isValidName(QStringLiteral("wliu_01"), &error));
    QVERIFY(ChatProtocol::isValidName(QStringLiteral("user-2"), &error));

    QVERIFY(!ChatProtocol::isValidName(QString(), &error));
    QVERIFY(!error.isEmpty());

    QVERIFY(!ChatProtocol::isValidName(QStringLiteral("a b"), &error));
    QVERIFY(!ChatProtocol::isValidName(QStringLiteral("名字\n换行"), &error));
    QVERIFY(!ChatProtocol::isValidName(QString(20, QLatin1Char('a')), &error));

    QCOMPARE(ChatProtocol::normalizedName(QStringLiteral("  wliu  ")), QStringLiteral("wliu"));
}

void ProtocolTest::textValidation()
{
    QString error;

    QVERIFY(ChatProtocol::isValidText(QStringLiteral("你好"), &error));
    QVERIFY(ChatProtocol::isValidText(QString(ChatDefaults::kMaxTextLength, QLatin1Char('a')), &error));
    QVERIFY(ChatProtocol::isValidText(QStringLiteral("第一行\n第二行"), &error));

    QVERIFY(!ChatProtocol::isValidText(QString(), &error));
    QVERIFY(!ChatProtocol::isValidText(QStringLiteral("   "), &error));
    QVERIFY(!ChatProtocol::isValidText(
        QString(ChatDefaults::kMaxTextLength + 1, QLatin1Char('a')), &error));
    QVERIFY(!ChatProtocol::isValidText(QStringLiteral("bad\u0001char"), &error));
}

void ProtocolTest::cleanTextRemovesControlCharacters()
{
    const QString cleaned = ChatProtocol::cleanText(
        QStringLiteral("a\rb\u0001c\td\ne\u007F"));
    QCOMPARE(cleaned, QStringLiteral("abc\td\ne"));
}

void ProtocolTest::buildersContainExpectedFields()
{
    const QJsonObject login = ChatProtocol::makeLogin(QStringLiteral("wliu"));
    QCOMPARE(ChatProtocol::typeOf(login), QStringLiteral("login"));
    QCOMPARE(ChatProtocol::intField(login, QStringLiteral("version")), ChatProtocol::kVersion);

    const QJsonObject loginOk = ChatProtocol::makeLoginOk(
        QStringLiteral("wliu"), QStringList{QStringLiteral("wliu"), QStringLiteral("wliu1")},
        QStringLiteral("12:00:00"));
    QCOMPARE(ChatProtocol::usersOf(loginOk).size(), 2);

    const QJsonObject error = ChatProtocol::makeError(
        QStringLiteral("name_taken"), QStringLiteral("昵称已被占用"));
    QCOMPARE(ChatProtocol::stringField(error, QStringLiteral("code")), QStringLiteral("name_taken"));

    const QJsonObject pong = ChatProtocol::makePong(123456789);
    QCOMPARE(static_cast<qint64>(pong.value(QStringLiteral("t")).toDouble()), qint64(123456789));

    QCOMPARE(ChatProtocol::typeOf(ChatProtocol::makeLeave()), QStringLiteral("leave"));
    QCOMPARE(ChatProtocol::typeOf(ChatProtocol::makeShutdown(QStringLiteral("bye"))),
             QStringLiteral("shutdown"));
}

void ProtocolTest::usersFieldIgnoresNonStrings()
{
    QJsonObject frame;
    frame.insert(QStringLiteral("type"), QStringLiteral("userlist"));
    frame.insert(QStringLiteral("users"),
                 QJsonArray{QStringLiteral("a"), 1, true, QStringLiteral("b")});
    QCOMPARE(ChatProtocol::usersOf(frame), QStringList({QStringLiteral("a"), QStringLiteral("b")}));
}

QTEST_GUILESS_MAIN(ProtocolTest)

#include "tst_protocol.moc"
