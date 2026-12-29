#include <QtTest>

#include "message_framer.h"
#include "protocol.h"
#include "protocol_codec.h"
#include "simulator_engine.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using namespace smartpet;

class SimulatorGpsTest : public QObject
{
    Q_OBJECT
private slots:
    void defaultEnvironmentModeUnchanged();
    void gpsModeMessagesAndPeriodicUpdates();
    void gpsStatusesBoundariesAndCommandRejection();
};

void SimulatorGpsTest::defaultEnvironmentModeUnchanged()
{
    SimulatorConfig config;
    config.telemetryIntervalMs = 45;
    config.heartbeatIntervalMs = 55;
    config.persistState = false;
    SimulatorEngine engine(config);
    QVERIFY(!engine.isGpsMode());

    QVector<QJsonObject> outbound;
    connect(&engine, &SimulatorEngine::outboundMessage, this,
            [&outbound](const QJsonObject &message) { outbound.append(message); });

    engine.onTransportConnected();
    QVERIFY(!outbound.isEmpty());
    DecodedMessage hello = decodeObject(outbound.first(), true);
    QVERIFY2(hello.ok, qPrintable(hello.error));
    QCOMPARE(hello.root.value("msg_type").toString(), QStringLiteral("hello"));
    QCOMPARE(hello.root.value("device_id").toString(), QStringLiteral("sim-hub-001"));
    QCOMPARE(hello.root.value("source").toString(), QStringLiteral("simulation"));
    QCOMPARE(hello.payload.value("role").toString(), QStringLiteral("all_in_one"));
    const QJsonArray capabilities = hello.payload.value("capabilities").toArray();
    QVERIFY(capabilities.contains(QStringLiteral("telemetry")));
    QVERIFY(capabilities.contains(QStringLiteral("feeder")));
    QVERIFY(hello.payload.value("state").toObject().value("feeder").toObject().value("present").toBool());

    outbound.clear();
    engine.sendTelemetryNow();
    QVERIFY(!outbound.isEmpty());
    const DecodedMessage telemetry = decodeObject(outbound.last(), true);
    QVERIFY2(telemetry.ok, qPrintable(telemetry.error));
    QCOMPARE(telemetry.root.value("msg_type").toString(), QStringLiteral("telemetry"));
    QCOMPARE(telemetry.root.value("source").toString(), QStringLiteral("simulation"));

    // GPS helpers are no-ops in the legacy environment mode and periodic traffic contains no gps message.
    const int countBeforeGpsCall = outbound.size();
    engine.sendGpsNow();
    QCOMPARE(outbound.size(), countBeforeGpsCall);

    QTest::qWait(360);
    QVERIFY(outbound.size() >= countBeforeGpsCall + 2);
    bool sawTelemetry = false;
    bool sawHeartbeat = false;
    bool sawGps = false;
    for (const QJsonObject &message : outbound) {
        const QString type = message.value("msg_type").toString();
        QCOMPARE(message.value("source").toString(), QStringLiteral("simulation"));
        const DecodedMessage decoded = decodeObject(message, true);
        QVERIFY2(decoded.ok, qPrintable(decoded.error));
        if (type == "telemetry")
            sawTelemetry = true;
        else if (type == "heartbeat")
            sawHeartbeat = true;
        else if (type == "gps")
            sawGps = true;
    }
    QVERIFY(sawTelemetry);
    QVERIFY(sawHeartbeat);
    QVERIFY(!sawGps);

    engine.onTransportDisconnected();
    outbound.clear();
    QTest::qWait(120);
    QVERIFY(outbound.isEmpty());
}

void SimulatorGpsTest::gpsModeMessagesAndPeriodicUpdates()
{
    SimulatorConfig config;
    config.deviceId = QStringLiteral("sim-gps-unit-001");
    config.deviceName = QStringLiteral("Unit GPS Simulator");
    config.role = QStringLiteral("gps_tracker");
    config.model = QStringLiteral("Virtual GPS Tracker");
    config.firmwareVersion = QStringLiteral("0.1.0-sim-gps");
    config.source = QStringLiteral("simulation");
    config.heartbeatIntervalMs = 60;
    config.gpsIntervalMs = 45;
    config.gpsStatus = QStringLiteral("searching");
    config.gpsLatitude = 22.543096;
    config.gpsLongitude = 114.057865;
    config.gpsAutoUpdate = false;
    config.gpsStepLatitude = 0.00003;
    config.gpsStepLongitude = 0.00004;
    config.persistState = false;
    SimulatorEngine engine(config);
    QVERIFY(engine.isGpsMode());
    QCOMPARE(engine.gpsFixStatus(), QStringLiteral("searching"));

    QVector<QJsonObject> outbound;
    connect(&engine, &SimulatorEngine::outboundMessage, this,
            [&outbound](const QJsonObject &message) { outbound.append(message); });

    engine.onTransportConnected();
    QVERIFY(outbound.size() >= 2);
    DecodedMessage hello = decodeObject(outbound.at(0), true);
    QVERIFY2(hello.ok, qPrintable(hello.error));
    QCOMPARE(hello.root.value("msg_type").toString(), QStringLiteral("hello"));
    QCOMPARE(hello.root.value("seq").toInt(), 1);
    QCOMPARE(hello.root.value("source").toString(), QStringLiteral("simulation"));
    QCOMPARE(hello.payload.value("role").toString(), QStringLiteral("gps_tracker"));
    const QJsonArray caps = hello.payload.value("capabilities").toArray();
    QCOMPARE(caps.size(), 2);
    QVERIFY(caps.contains(QStringLiteral("heartbeat")));
    QVERIFY(caps.contains(QStringLiteral("gps")));
    QVERIFY(!caps.contains(QStringLiteral("telemetry")));
    const QJsonObject feeder = hello.payload.value("state").toObject().value("feeder").toObject();
    QCOMPARE(feeder.value("present").toBool(), false);
    QCOMPARE(feeder.value("capacity_g").toDouble(), 0.0);
    QCOMPARE(feeder.value("stock_g").toDouble(), 0.0);
    QCOMPARE(hello.payload.value("state").toObject().value("mode").toString(), QStringLiteral("manual"));

    const QJsonObject initialGps = outbound.at(1);
    const DecodedMessage initialDecoded = decodeObject(initialGps, true);
    QVERIFY2(initialDecoded.ok, qPrintable(initialDecoded.error));
    QCOMPARE(initialGps.value("msg_type").toString(), QStringLiteral("gps"));
    QCOMPARE(initialGps.value("seq").toInt(), 2);
    QCOMPARE(initialGps.value("source").toString(), QStringLiteral("simulation"));
    GpsData gps;
    QString error;
    QVERIFY2(validateGpsPayload(initialDecoded.payload, &gps, &error), qPrintable(error));
    QVERIFY(!gps.valid);
    QCOMPARE(gps.status, QStringLiteral("searching"));
    QVERIFY(!initialDecoded.payload.contains("latitude"));
    QVERIFY(!initialDecoded.payload.contains("longitude"));

    // Fixed position manual update.
    engine.setGpsFixStatus(QStringLiteral("fixed"));
    engine.setGpsPosition(22.543096, 114.057865);
    outbound.clear();
    engine.sendGpsNow();
    QVERIFY(!outbound.isEmpty());
    const QJsonObject fixedMsg = outbound.last();
    const DecodedMessage fixedDecoded = decodeObject(fixedMsg, true);
    QVERIFY2(fixedDecoded.ok, qPrintable(fixedDecoded.error));
    QVERIFY2(validateGpsPayload(fixedDecoded.payload, &gps, &error), qPrintable(error));
    QVERIFY(gps.valid);
    QCOMPARE(gps.status, QStringLiteral("fixed"));
    QCOMPARE(gps.latitude, 22.543096);
    QCOMPARE(gps.longitude, 114.057865);
    QCOMPARE(fixedMsg.value("source").toString(), QStringLiteral("simulation"));

    // No environment telemetry or status may be emitted in GPS mode.
    const int sizeBeforeNoopTelemetry = outbound.size();
    engine.sendTelemetryNow();
    QCOMPARE(outbound.size(), sizeBeforeNoopTelemetry);

    // Continuous updates: auto-move coordinates and report periodically.
    const double startLat = engine.gpsLatitude();
    const double startLon = engine.gpsLongitude();
    engine.setGpsAutoUpdate(true);
    outbound.clear();
    QTest::qWait(180);
    QVERIFY(engine.gpsLatitude() > startLat);
    QVERIFY(engine.gpsLongitude() > startLon);
    int gpsCount = 0;
    bool sawHeartbeat = false;
    for (const QJsonObject &message : outbound) {
        const DecodedMessage decoded = decodeObject(message, true);
        QVERIFY2(decoded.ok, qPrintable(decoded.error));
        QCOMPARE(message.value("source").toString(), QStringLiteral("simulation"));
        const QString type = message.value("msg_type").toString();
        QVERIFY2(type == "gps" || type == "heartbeat", qPrintable(type));
        if (type == "gps") {
            ++gpsCount;
            QVERIFY2(validateGpsPayload(decoded.payload, &gps, &error), qPrintable(error));
            QVERIFY(gps.valid);
            QCOMPARE(gps.status, QStringLiteral("fixed"));
        } else if (type == "heartbeat") {
            sawHeartbeat = true;
        }
    }
    QVERIFY2(gpsCount >= 2, qPrintable(QString("gpsCount=%1").arg(gpsCount)));
    QVERIFY(sawHeartbeat);

    // Disconnect stops timers; reconnect starts a fresh session (seq resets to 1) and resumes GPS.
    engine.onTransportDisconnected();
    outbound.clear();
    QTest::qWait(130);
    QVERIFY(outbound.isEmpty());

    engine.onTransportConnected();
    QVERIFY(outbound.size() >= 2);
    const DecodedMessage reconnectHello = decodeObject(outbound.at(0), true);
    QVERIFY2(reconnectHello.ok, qPrintable(reconnectHello.error));
    QCOMPARE(reconnectHello.root.value("msg_type").toString(), QStringLiteral("hello"));
    QCOMPARE(reconnectHello.root.value("seq").toInt(), 1);
    const DecodedMessage reconnectGps = decodeObject(outbound.at(1), true);
    QVERIFY2(reconnectGps.ok, qPrintable(reconnectGps.error));
    QCOMPARE(outbound.at(1).value("msg_type").toString(), QStringLiteral("gps"));
    QCOMPARE(outbound.at(1).value("seq").toInt(), 2);
    QCOMPARE(outbound.at(1).value("source").toString(), QStringLiteral("simulation"));
    engine.onTransportDisconnected();
}

void SimulatorGpsTest::gpsStatusesBoundariesAndCommandRejection()
{
    SimulatorConfig config;
    config.deviceId = QStringLiteral("sim-gps-unit-002");
    config.role = QStringLiteral("gps_tracker");
    config.source = QStringLiteral("simulation");
    config.heartbeatIntervalMs = 10000;
    config.gpsIntervalMs = 10000;
    config.gpsStatus = QStringLiteral("searching");
    config.gpsLatitude = 22.543096;
    config.gpsLongitude = 114.057865;
    config.gpsAutoUpdate = false;
    config.persistState = false;
    SimulatorEngine engine(config);

    QVector<QJsonObject> outbound;
    connect(&engine, &SimulatorEngine::outboundMessage, this,
            [&outbound](const QJsonObject &message) { outbound.append(message); });
    engine.onTransportConnected();
    outbound.clear();

    GpsData gps;
    QString error;
    for (const QString &status : { QStringLiteral("searching"), QStringLiteral("no_fix"),
                                   QStringLiteral("unavailable") }) {
        engine.setGpsFixStatus(status);
        engine.sendGpsNow();
        QVERIFY(!outbound.isEmpty());
        const QJsonObject message = outbound.last();
        const DecodedMessage decoded = decodeObject(message, true);
        QVERIFY2(decoded.ok, qPrintable(decoded.error));
        QVERIFY2(validateGpsPayload(decoded.payload, &gps, &error), qPrintable(error));
        QVERIFY(!gps.valid);
        QCOMPARE(gps.status, status);
        QCOMPARE(message.value("source").toString(), QStringLiteral("simulation"));
        QVERIFY(!decoded.payload.contains("latitude"));
        QVERIFY(!decoded.payload.contains("longitude"));
    }

    // Invalid status input is ignored; state stays unchanged.
    engine.setGpsFixStatus(QStringLiteral("fixed"));
    engine.setGpsFixStatus(QStringLiteral("acquired"));
    QCOMPARE(engine.gpsFixStatus(), QStringLiteral("fixed"));

    const QVector<QPair<double, double>> boundaryPoints = {
        { 0.0, 0.0 }, { 90.0, 180.0 }, { -90.0, -180.0 }, { 90.0, -180.0 }, { -90.0, 180.0 }
    };
    for (const auto &point : boundaryPoints) {
        engine.setGpsPosition(point.first, point.second);
        engine.sendGpsNow();
        const QJsonObject message = outbound.last();
        const DecodedMessage decoded = decodeObject(message, true);
        QVERIFY2(decoded.ok, qPrintable(decoded.error));
        QVERIFY2(validateGpsPayload(decoded.payload, &gps, &error), qPrintable(error));
        QVERIFY(gps.valid);
        QCOMPARE(gps.status, QStringLiteral("fixed"));
        QCOMPARE(gps.latitude, point.first);
        QCOMPARE(gps.longitude, point.second);
        QCOMPARE(message.value("source").toString(), QStringLiteral("simulation"));
    }

    // Non-finite positions are ignored by the simulator; finite out-of-range values can still be
    // injected to verify the receiver rejects them without crashing.
    const double latBefore = engine.gpsLatitude();
    engine.setGpsPosition(qQNaN(), 114.0);
    engine.setGpsPosition(qInf(), 114.0);
    QCOMPARE(engine.gpsLatitude(), latBefore);
    engine.setGpsPosition(95.0, 114.0);
    engine.sendGpsNow();
    const DecodedMessage outOfRange = decodeObject(outbound.last(), true);
    QVERIFY(!outOfRange.ok);
    QCOMPARE(outOfRange.errorCode, QStringLiteral("INVALID_PAYLOAD"));

    // GPS simulator rejects control commands without changing its placeholder state.
    const QJsonObject command = makeCommandMessage(config.deviceId, QStringLiteral("req-gps-cmd"),
                                                   QStringLiteral("set_light"), QJsonObject{{QStringLiteral("on"), true}});
    outbound.clear();
    engine.handleIncomingFrame(QJsonDocument(command).toJson(QJsonDocument::Compact));
    QVERIFY(!outbound.isEmpty());
    const QJsonObject ack = outbound.last();
    const DecodedMessage decodedAck = decodeObject(ack, true);
    QVERIFY2(decodedAck.ok, qPrintable(decodedAck.error));
    QCOMPARE(ack.value("msg_type").toString(), QStringLiteral("ack"));
    QCOMPARE(ack.value("source").toString(), QStringLiteral("simulation"));
    QVERIFY(!decodedAck.payload.value("success").toBool());
    QCOMPARE(decodedAck.payload.value("status").toString(), QStringLiteral("rejected"));
    QCOMPARE(decodedAck.payload.value("error_code").toString(), QStringLiteral("UNSUPPORTED_ROLE"));
    QCOMPARE(decodedAck.payload.value("state").toObject().value("light_on").toBool(), false);
    QCOMPARE(decodedAck.payload.value("state").toObject().value("feeder").toObject().value("present").toBool(), false);

    engine.resetState();
    QCOMPARE(engine.gpsFixStatus(), QStringLiteral("searching"));
    QCOMPARE(engine.gpsLatitude(), config.gpsLatitude);
    QCOMPARE(engine.gpsLongitude(), config.gpsLongitude);

    engine.onTransportDisconnected();
}

QTEST_GUILESS_MAIN(SimulatorGpsTest)
#include "tst_simulator_gps.moc"
