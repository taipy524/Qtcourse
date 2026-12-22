#include <QtTest>

#include "message_framer.h"
#include "protocol.h"
#include "protocol_codec.h"
#include "time_utils.h"

using namespace smartpet;

class ProtocolTest : public QObject
{
    Q_OBJECT

private slots:
    void framerHandlesSplitAndCoalescedFrames();
    void framerRejectsOversizeWithoutNewline();
    void decodesValidDeviceTelemetry();
    void rejectsMalformedFrames_data();
    void rejectsMalformedFrames();
    void validatesCommands_data();
    void validatesCommands();
    void validatesAckSemantics();
    void snapshotRoundTrip();
    void thresholdValidation();
};

void ProtocolTest::framerHandlesSplitAndCoalescedFrames()
{
    MessageFramer framer;
    FrameBatch first = framer.append("{\"a\":1}\n{\"b\"");
    QCOMPARE(first.frames.size(), 1);
    QCOMPARE(first.frames.at(0), QByteArray("{\"a\":1}"));
    QVERIFY(first.errors.isEmpty());
    QVERIFY(framer.hasPartialFrame());

    FrameBatch second = framer.append(":2}\n{\"c\":3}\n");
    QCOMPARE(second.frames.size(), 2);
    QCOMPARE(second.frames.at(0), QByteArray("{\"b\":2}"));
    QCOMPARE(second.frames.at(1), QByteArray("{\"c\":3}"));
    QVERIFY(!framer.hasPartialFrame());

    FrameBatch emptyLines = framer.append("\n\r\n");
    QVERIFY(emptyLines.frames.isEmpty());
    QVERIFY(emptyLines.errors.isEmpty());
}

void ProtocolTest::framerRejectsOversizeWithoutNewline()
{
    MessageFramer framer;
    QByteArray huge(MessageFramer::MaxFrameBytes + 10, 'x');
    FrameBatch batch = framer.append(huge);
    QVERIFY(batch.frames.isEmpty());
    QCOMPARE(batch.errors.size(), 1);
    QVERIFY(!framer.hasPartialFrame());

    FrameBatch tooLongLine = framer.append(huge + "\n");
    QVERIFY(tooLongLine.frames.isEmpty());
    QCOMPARE(tooLongLine.errors.size(), 1);
}

void ProtocolTest::decodesValidDeviceTelemetry()
{
    QJsonObject payload;
    payload.insert("temperature_c", 24.5);
    payload.insert("humidity_pct", 52.0);
    payload.insert("light_lux", 220.0);
    const QJsonObject root = makeDeviceMessage("sim-hub-001", "telemetry", 3, simulationSource(), payload);
    const DecodedMessage decoded = decodeObject(root, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));
    TelemetryData telemetry;
    QVERIFY(validateTelemetryPayload(decoded.payload, &telemetry));
    QCOMPARE(telemetry.temperatureC, 24.5);
    QCOMPARE(telemetry.humidityPct, 52.0);
    QCOMPARE(telemetry.lightLux, 220.0);
}

void ProtocolTest::rejectsMalformedFrames_data()
{
    QTest::addColumn<QByteArray>("frame");
    QTest::addColumn<QString>("expectedCode");

    QJsonObject telemetryPayload;
    telemetryPayload.insert("temperature_c", 25.0);
    telemetryPayload.insert("humidity_pct", 50.0);
    telemetryPayload.insert("light_lux", 200.0);
    const QJsonObject good = makeDeviceMessage("sim-hub-001", "telemetry", 1, simulationSource(), telemetryPayload);

    QTest::newRow("not json") << QByteArray("{broken") << QString("INVALID_JSON");
    QTest::newRow("array root") << QByteArray("[1,2,3]") << QString("NOT_OBJECT");

    QJsonObject badProtocol = good;
    badProtocol.insert("protocol", "smartpet/9.9");
    QTest::newRow("bad protocol") << QJsonDocument(badProtocol).toJson(QJsonDocument::Compact) << QString("UNSUPPORTED_PROTOCOL");

    QJsonObject missingId = good;
    missingId.remove("device_id");
    QTest::newRow("missing device id") << QJsonDocument(missingId).toJson(QJsonDocument::Compact) << QString("MISSING_FIELD");

    QJsonObject badSeq = good;
    badSeq.insert("seq", 0);
    QTest::newRow("seq zero") << QJsonDocument(badSeq).toJson(QJsonDocument::Compact) << QString("INVALID_FIELD");

    QJsonObject badSeqFraction = good;
    badSeqFraction.insert("seq", 1.5);
    QTest::newRow("seq fraction") << QJsonDocument(badSeqFraction).toJson(QJsonDocument::Compact) << QString("INVALID_FIELD");

    QJsonObject badSource = good;
    badSource.insert("source", "guess");
    QTest::newRow("bad source") << QJsonDocument(badSource).toJson(QJsonDocument::Compact) << QString("INVALID_FIELD");

    QJsonObject noTimezone = good;
    noTimezone.insert("timestamp", "2026-12-22T08:00:00.000");
    QTest::newRow("timestamp no zone") << QJsonDocument(noTimezone).toJson(QJsonDocument::Compact) << QString("INVALID_FIELD");

    QJsonObject badHumidity = telemetryPayload;
    badHumidity.insert("humidity_pct", 150.0);
    const QJsonObject badHumidityRoot = makeDeviceMessage("sim-hub-001", "telemetry", 2, simulationSource(), badHumidity);
    QTest::newRow("humidity out of range") << QJsonDocument(badHumidityRoot).toJson(QJsonDocument::Compact) << QString("INVALID_PAYLOAD");

    QJsonObject missingLight = telemetryPayload;
    missingLight.remove("light_lux");
    const QJsonObject missingLightRoot = makeDeviceMessage("sim-hub-001", "telemetry", 3, simulationSource(), missingLight);
    QTest::newRow("telemetry missing light") << QJsonDocument(missingLightRoot).toJson(QJsonDocument::Compact) << QString("INVALID_PAYLOAD");

    QJsonObject commandOnDeviceChannel = makeCommandMessage("sim-hub-001", "req-1", "set_light", QJsonObject{{"on", true}});
    QTest::newRow("command from device") << QJsonDocument(commandOnDeviceChannel).toJson(QJsonDocument::Compact) << QString("UNSUPPORTED_MESSAGE");
}

void ProtocolTest::rejectsMalformedFrames()
{
    QFETCH(QByteArray, frame);
    QFETCH(QString, expectedCode);
    const DecodedMessage decoded = decodeFrame(frame, true);
    QVERIFY(!decoded.ok);
    QCOMPARE(decoded.errorCode, expectedCode);
    QVERIFY(!decoded.error.isEmpty());
}

void ProtocolTest::validatesCommands_data()
{
    QTest::addColumn<QString>("command");
    QTest::addColumn<QJsonObject>("params");
    QTest::addColumn<bool>("valid");

    QTest::newRow("light on") << "set_light" << QJsonObject{{"on", true}} << true;
    QTest::newRow("light wrong type") << "set_light" << QJsonObject{{"on", "yes"}} << false;
    QTest::newRow("motor off") << "set_motor" << QJsonObject{{"on", false}} << true;
    QTest::newRow("mode auto") << "set_mode" << QJsonObject{{"mode", "auto"}} << true;
    QTest::newRow("mode invalid") << "set_mode" << QJsonObject{{"mode", "turbo"}} << false;
    QTest::newRow("feed ok") << "feed" << QJsonObject{{"weight_g", 30.0}} << true;
    QTest::newRow("feed zero") << "feed" << QJsonObject{{"weight_g", 0.0}} << false;
    QTest::newRow("feed negative") << "feed" << QJsonObject{{"weight_g", -5.0}} << false;
    QTest::newRow("refill ok") << "refill" << QJsonObject{{"amount_g", 100.0}} << true;
    QTest::newRow("unknown command") << "self_destruct" << QJsonObject{} << false;
    QTest::newRow("thresholds ok") << "set_thresholds"
                                   << QJsonObject{{"thresholds", Thresholds().toJson()}} << true;
    Thresholds bad = Thresholds();
    bad.lightOffAboveLux = bad.lightOnBelowLux;
    QTest::newRow("thresholds no gap") << "set_thresholds"
                                       << QJsonObject{{"thresholds", bad.toJson()}} << false;
}

void ProtocolTest::validatesCommands()
{
    QFETCH(QString, command);
    QFETCH(QJsonObject, params);
    QFETCH(bool, valid);
    const QJsonObject message = makeCommandMessage("sim-hub-001", "req-test", command, params);
    const DecodedMessage decoded = decodeObject(message, false);
    QCOMPARE(decoded.ok, valid);
    if (!valid)
        QVERIFY(!decoded.error.isEmpty());
}

void ProtocolTest::validatesAckSemantics()
{
    DeviceSnapshot snapshot;
    snapshot.mode = "manual";
    snapshot.hasFeeder = true;
    snapshot.feederCapacityG = 500.0;
    snapshot.feederStockG = 320.0;

    AckData ack;
    ack.command = "feed";
    ack.success = true;
    ack.status = "completed";
    ack.result = QJsonObject{{"dispensed_g", 30.0}, {"remaining_g", 320.0}};
    ack.state = snapshot;

    QJsonObject payload = ack.result;
    payload = QJsonObject{{"command", ack.command}, {"success", ack.success}, {"status", ack.status},
                          {"error_code", ""}, {"error_message", ""}, {"result", ack.result}, {"state", snapshot.toJson()}};
    QVERIFY(validateAckPayload(payload));

    QJsonObject successWithError = payload;
    successWithError.insert("status", "failed");
    successWithError.insert("error_code", "X");
    QVERIFY(!validateAckPayload(successWithError));

    QJsonObject failedWithoutCode = payload;
    failedWithoutCode.insert("success", false);
    failedWithoutCode.insert("status", "failed");
    QVERIFY(!validateAckPayload(failedWithoutCode));

    failedWithoutCode.insert("error_code", "STOCK_INSUFFICIENT");
    QVERIFY(validateAckPayload(failedWithoutCode));
}

void ProtocolTest::snapshotRoundTrip()
{
    DeviceSnapshot snapshot;
    snapshot.mode = "auto";
    snapshot.lightOn = true;
    snapshot.motorOn = true;
    snapshot.thresholds.tempHighC = 29.0;
    snapshot.hasFeeder = true;
    snapshot.feederCapacityG = 500.0;
    snapshot.feederStockG = 123.5;

    DeviceSnapshot parsed;
    QString error;
    QVERIFY2(DeviceSnapshot::fromJson(snapshot.toJson(), &parsed, &error), qPrintable(error));
    QCOMPARE(parsed.mode, snapshot.mode);
    QCOMPARE(parsed.lightOn, snapshot.lightOn);
    QCOMPARE(parsed.motorOn, snapshot.motorOn);
    QCOMPARE(parsed.feederStockG, snapshot.feederStockG);
    QCOMPARE(parsed.thresholds.tempHighC, snapshot.thresholds.tempHighC);

    QJsonObject bad = snapshot.toJson();
    bad.insert("mode", "turbo");
    QVERIFY(!DeviceSnapshot::fromJson(bad, nullptr, &error));
}

void ProtocolTest::thresholdValidation()
{
    QString error;
    QVERIFY2(Thresholds::validate(Thresholds(), &error), qPrintable(error));

    Thresholds bad = Thresholds();
    bad.tempLowC = 40.0;
    QVERIFY(!Thresholds::validate(bad, &error));
    bad = Thresholds();
    bad.humidityHysteresisPct = 60.0;
    QVERIFY(!Thresholds::validate(bad, &error));
    bad = Thresholds();
    bad.lightOnBelowLux = 500.0;
    QVERIFY(!Thresholds::validate(bad, &error));
}

QTEST_APPLESS_MAIN(ProtocolTest)
#include "tst_protocol.moc"
