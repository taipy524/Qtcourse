#include <QtTest>
#include <QJsonArray>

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
    void decodesValidGpsMessage();
    void validatesGpsHelloRole();
    void legacyUptimeTimestampRemainsAccepted();
    void rejectsMalformedFrames_data();
    void rejectsMalformedFrames();
    void rejectsInvalidGpsPayloads_data();
    void rejectsInvalidGpsPayloads();
    void validatesGpsBoundaryAndNonFinitePayloads();
    void gpsUnsynchronizedTimeRules();
    void gpsTimestampEnvelopeValidation();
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

void ProtocolTest::decodesValidGpsMessage()
{
    QJsonObject payload;
    payload.insert("valid", true);
    payload.insert("status", "fixed");
    payload.insert("latitude", 22.543096);
    payload.insert("longitude", 114.057865);
    const QJsonObject root = makeDeviceMessage("bearpi-gps-001", "gps", 1, hardwareSource(), payload,
                                               QString(), "2026-12-27T12:35:19.500Z");
    const DecodedMessage decoded = decodeObject(root, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));

    GpsData gps;
    QString error;
    QVERIFY2(validateGpsPayload(decoded.payload, &gps, &error), qPrintable(error));
    QCOMPARE(gps.valid, true);
    QCOMPARE(gps.status, QStringLiteral("fixed"));
    QCOMPARE(gps.latitude, 22.543096);
    QCOMPARE(gps.longitude, 114.057865);
    QVERIFY(!gps.hasAltitudeM);
    QVERIFY(!gps.hasSatellites);

    // GPS must not be parsed through the environmental telemetry validator.
    TelemetryData telemetry;
    QString telemetryError;
    QVERIFY(!validateTelemetryPayload(decoded.payload, &telemetry, &telemetryError));

    // (0,0) is a legal coordinate when the device explicitly reports fixed.
    QJsonObject zero; 
    zero.insert("valid", true);
    zero.insert("status", "fixed");
    zero.insert("latitude", 0.0);
    zero.insert("longitude", 0.0);
    const QJsonObject zeroRoot = makeDeviceMessage("bearpi-gps-001", "gps", 2, hardwareSource(), zero,
                                                   QString(), "2026-12-27T12:35:20.000Z");
    const DecodedMessage zeroDecoded = decodeObject(zeroRoot, true);
    QVERIFY2(zeroDecoded.ok, qPrintable(zeroDecoded.error));
    QVERIFY2(validateGpsPayload(zeroDecoded.payload, &gps, &error), qPrintable(error));
    QCOMPARE(gps.valid, true);
    QCOMPARE(gps.status, QStringLiteral("fixed"));
    QCOMPARE(gps.latitude, 0.0);
    QCOMPARE(gps.longitude, 0.0);

    // Invalid fixes omit coordinates (or use JSON null) and keep state.
    for (const QString &status : { QStringLiteral("searching"), QStringLiteral("no_fix"),
                                   QStringLiteral("unavailable") }) {
        QJsonObject noFix;
        noFix.insert("valid", false);
        noFix.insert("status", status);
        noFix.insert("latitude", QJsonValue());
        noFix.insert("longitude", QJsonValue());
        const QJsonObject noFixRoot = makeDeviceMessage("bearpi-gps-001", "gps", 3, hardwareSource(), noFix,
                                                        QString(), "2026-12-27T12:35:21.000Z");
        const DecodedMessage noFixDecoded = decodeObject(noFixRoot, true);
        QVERIFY2(noFixDecoded.ok, qPrintable(noFixDecoded.error));
        QVERIFY2(validateGpsPayload(noFixDecoded.payload, &gps, &error), qPrintable(error));
        QCOMPARE(gps.valid, false);
        QCOMPARE(gps.status, status);
        QVERIFY(!gps.hasAltitudeM);
        QVERIFY(!gps.hasSatellites);
    }

    QJsonObject optional;
    optional.insert("valid", true);
    optional.insert("status", "fixed");
    optional.insert("latitude", -33.868723);
    optional.insert("longitude", -70.652057);
    optional.insert("altitude_m", 12.5);
    optional.insert("satellites", 8);
    QVERIFY2(validateGpsPayload(optional, &gps, &error), qPrintable(error));
    QVERIFY(gps.hasAltitudeM);
    QCOMPARE(gps.altitudeM, 12.5);
    QVERIFY(gps.hasSatellites);
    QCOMPARE(gps.satellites, 8);
}

void ProtocolTest::validatesGpsHelloRole()
{
    DeviceSnapshot snapshot;
    QJsonObject payload;
    payload.insert("device_name", "SmartPet GPS BearPi");
    payload.insert("role", "gps_tracker");
    payload.insert("model", "BearPi-HM Nano 2 + E53-ST1 (L80-R)");
    payload.insert("firmware_version", "0.1.0-gps");
    payload.insert("heartbeat_interval_ms", 2000);
    payload.insert("capabilities", QJsonArray{ "heartbeat", "gps" });
    payload.insert("state", snapshot.toJson());

    QString error;
    QVERIFY2(validateHelloPayload(payload, &error), qPrintable(error));
    const QJsonObject root = makeDeviceMessage("bearpi-gps-001", "hello", 1, hardwareSource(), payload,
                                               QString(), "2026-12-27T12:35:19.500Z");
    const DecodedMessage decoded = decodeObject(root, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));

    QJsonObject unknownRole = payload;
    unknownRole.insert("role", "gps_unknown");
    QVERIFY(!validateHelloPayload(unknownRole, &error));
    QVERIFY(!error.isEmpty());
}

void ProtocolTest::legacyUptimeTimestampRemainsAccepted()
{
    // Existing environment firmware has no RTC/NTP and still emits this legacy
    // ISO-8601 form; protocol compatibility must keep accepting it.
    QJsonObject telemetry;
    telemetry.insert("temperature_c", 24.5);
    telemetry.insert("humidity_pct", 52.0);
    telemetry.insert("light_lux", 220.0);
    const QJsonObject root = makeDeviceMessage("sim-hub-001", "telemetry", 3, simulationSource(), telemetry,
                                               QString(), "1970-01-01T00:00:03.000Z");
    const DecodedMessage decoded = decodeObject(root, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));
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

void ProtocolTest::rejectsInvalidGpsPayloads_data()
{
    QTest::addColumn<QJsonObject>("payload");
    QTest::addColumn<QString>("expectedCode");

    QJsonObject good;
    good.insert("valid", true);
    good.insert("status", "fixed");
    good.insert("latitude", 22.5);
    good.insert("longitude", 114.0);
    const auto withValue = [&good](const QString &key, const QJsonValue &value) {
        QJsonObject object = good;
        object.insert(key, value);
        return object;
    };
    const auto withoutKey = [&good](const QString &key) {
        QJsonObject object = good;
        object.remove(key);
        return object;
    };

    QTest::newRow("missing valid") << withoutKey("valid") << QString("INVALID_PAYLOAD");
    QTest::newRow("valid wrong type") << withValue("valid", "true") << QString("INVALID_PAYLOAD");
    QTest::newRow("missing status") << withoutKey("status") << QString("INVALID_PAYLOAD");
    QTest::newRow("unknown status") << withValue("status", "acquired") << QString("INVALID_PAYLOAD");
    QTest::newRow("valid true searching") << withValue("status", "searching") << QString("INVALID_PAYLOAD");
    QTest::newRow("valid false fixed") << QJsonObject{ { "valid", false }, { "status", "fixed" } }
                                        << QString("INVALID_PAYLOAD");
    QTest::newRow("valid false unknown") << QJsonObject{ { "valid", false }, { "status", "waiting" } }
                                          << QString("INVALID_PAYLOAD");
    QTest::newRow("missing latitude") << withoutKey("latitude") << QString("INVALID_PAYLOAD");
    QTest::newRow("missing longitude") << withoutKey("longitude") << QString("INVALID_PAYLOAD");
    QTest::newRow("latitude above 90") << withValue("latitude", 90.1) << QString("INVALID_PAYLOAD");
    QTest::newRow("latitude below -90") << withValue("latitude", -90.1) << QString("INVALID_PAYLOAD");
    QTest::newRow("longitude above 180") << withValue("longitude", 180.1) << QString("INVALID_PAYLOAD");
    QTest::newRow("longitude below -180") << withValue("longitude", -180.1) << QString("INVALID_PAYLOAD");
    QTest::newRow("latitude string") << withValue("latitude", "22.5") << QString("INVALID_PAYLOAD");
    QTest::newRow("longitude null") << withValue("longitude", QJsonValue()) << QString("INVALID_PAYLOAD");
    QTest::newRow("invalid with numeric latitude")
        << QJsonObject{ { "valid", false }, { "status", "searching" }, { "latitude", 22.5 } }
        << QString("INVALID_PAYLOAD");
    QTest::newRow("invalid with numeric longitude")
        << QJsonObject{ { "valid", false }, { "status", "no_fix" }, { "longitude", 114.0 } }
        << QString("INVALID_PAYLOAD");
    QTest::newRow("invalid with altitude")
        << QJsonObject{ { "valid", false }, { "status", "searching" }, { "altitude_m", 12.5 } }
        << QString("INVALID_PAYLOAD");
    QTest::newRow("invalid with satellites")
        << QJsonObject{ { "valid", false }, { "status", "unavailable" }, { "satellites", 0 } }
        << QString("INVALID_PAYLOAD");
    QTest::newRow("altitude string") << withValue("altitude_m", "12.5") << QString("INVALID_PAYLOAD");
    QTest::newRow("satellites negative") << withValue("satellites", -1) << QString("INVALID_PAYLOAD");
    QTest::newRow("satellites fraction") << withValue("satellites", 1.5) << QString("INVALID_PAYLOAD");
    QTest::newRow("satellites string") << withValue("satellites", "8") << QString("INVALID_PAYLOAD");
    QTest::newRow("satellites too large") << withValue("satellites", 1025) << QString("INVALID_PAYLOAD");
}

void ProtocolTest::rejectsInvalidGpsPayloads()
{
    QFETCH(QJsonObject, payload);
    QFETCH(QString, expectedCode);
    const QJsonObject root = makeDeviceMessage("bearpi-gps-001", "gps", 1, hardwareSource(), payload,
                                               QString(), "2026-12-27T12:35:19.500Z");
    const DecodedMessage decoded = decodeObject(root, true);
    QVERIFY2(!decoded.ok, "invalid GPS payload was accepted");
    QCOMPARE(decoded.errorCode, expectedCode);
    QVERIFY(!decoded.error.isEmpty());
}

void ProtocolTest::validatesGpsBoundaryAndNonFinitePayloads()
{
    GpsData gps;
    QString error;
    const auto expectValid = [&gps, &error](double latitude, double longitude) {
        QJsonObject payload;
        payload.insert("valid", true);
        payload.insert("status", "fixed");
        payload.insert("latitude", latitude);
        payload.insert("longitude", longitude);
        const QJsonObject root = makeDeviceMessage("bearpi-gps-001", "gps", 1, hardwareSource(), payload,
                                                   QString(), "2026-12-27T12:35:19.500Z");
        const DecodedMessage decoded = decodeObject(root, true);
        QVERIFY2(decoded.ok, qPrintable(decoded.error));
        QVERIFY2(validateGpsPayload(decoded.payload, &gps, &error), qPrintable(error));
        QCOMPARE(gps.valid, true);
        QCOMPARE(gps.status, QStringLiteral("fixed"));
        QCOMPARE(gps.latitude, latitude);
        QCOMPARE(gps.longitude, longitude);
    };
    expectValid(0.0, 0.0);
    expectValid(90.0, 180.0);
    expectValid(-90.0, -180.0);
    expectValid(90.0, -180.0);
    expectValid(-90.0, 180.0);
    expectValid(89.999999, 179.999999);
    expectValid(-89.999999, -179.999999);

    // Non-finite values cannot be represented as valid JSON numbers, but direct API callers
    // must still be rejected safely by both validateGpsPayload and decodeObject.
    const QVector<double> nonFinite = { qQNaN(), qInf(), -qInf() };
    for (double badValue : nonFinite) {
        QJsonObject payload;
        payload.insert("valid", true);
        payload.insert("status", "fixed");
        payload.insert("latitude", badValue);
        payload.insert("longitude", 114.0);
        error.clear();
        QVERIFY(!validateGpsPayload(payload, &gps, &error));
        QVERIFY(!error.isEmpty());
        const QJsonObject root = makeDeviceMessage("bearpi-gps-001", "gps", 2, hardwareSource(), payload,
                                                   QString(), "2026-12-27T12:35:20.000Z");
        const DecodedMessage decoded = decodeObject(root, true);
        QVERIFY(!decoded.ok);
        QCOMPARE(decoded.errorCode, QStringLiteral("INVALID_PAYLOAD"));

        payload.insert("latitude", 22.5);
        payload.insert("longitude", badValue);
        error.clear();
        QVERIFY(!validateGpsPayload(payload, &gps, &error));
        QVERIFY(!error.isEmpty());
    }

    // Raw JSON with non-standard NaN/Infinity tokens must be rejected without crash.
    const QList<QByteArray> rawBadNumbers = {
        QByteArrayLiteral("NaN"), QByteArrayLiteral("Infinity"), QByteArrayLiteral("-Infinity")
    };
    for (const QByteArray &token : rawBadNumbers) {
        const QByteArray frame = QByteArrayLiteral(
            "{\"protocol\":\"smartpet/1.0\",\"device_id\":\"bearpi-gps-001\",\"msg_type\":\"gps\","
            "\"seq\":3,\"timestamp\":\"2026-12-27T12:35:21.000Z\",\"source\":\"hardware\","
            "\"payload\":{\"valid\":true,\"status\":\"fixed\",\"latitude\":")
            + token
            + QByteArrayLiteral(",\"longitude\":114.0}}");
        const DecodedMessage decoded = decodeFrame(frame, true);
        QVERIFY(!decoded.ok);
        QVERIFY2(decoded.errorCode == QStringLiteral("INVALID_JSON")
                     || decoded.errorCode == QStringLiteral("INVALID_PAYLOAD"),
                 qPrintable(decoded.errorCode));
    }
}

void ProtocolTest::gpsUnsynchronizedTimeRules()
{
    DeviceSnapshot snapshot;
    QJsonObject gpsHelloPayload;
    gpsHelloPayload.insert("device_name", "SmartPet GPS BearPi");
    gpsHelloPayload.insert("role", "gps_tracker");
    gpsHelloPayload.insert("model", "BearPi-HM Nano 2 + E53-ST1 (L80-R)");
    gpsHelloPayload.insert("firmware_version", "0.1.0-gps");
    gpsHelloPayload.insert("heartbeat_interval_ms", 2000);
    gpsHelloPayload.insert("capabilities", QJsonArray{ "heartbeat", "gps" });
    gpsHelloPayload.insert("state", snapshot.toJson());

    auto unsyncedRoot = [](const QString &msgType, const QJsonObject &payload, qint64 seq = 1) {
        QJsonObject root;
        root.insert("protocol", protocolVersion());
        root.insert("device_id", "bearpi-gps-001");
        root.insert("msg_type", msgType);
        root.insert("seq", seq);
        root.insert("timestamp", QJsonValue());
        root.insert("time_synced", false);
        root.insert("source", hardwareSource());
        root.insert("payload", payload);
        return root;
    };

    // Initial GPS hello may announce no UTC yet.
    DecodedMessage decoded = decodeObject(unsyncedRoot("hello", gpsHelloPayload), true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));
    QCOMPARE(decoded.timeSynced, false);
    QCOMPARE(decoded.payload.value("role").toString(), QStringLiteral("gps_tracker"));

    // Environment devices keep the original rule: null/unsynced timestamp is rejected.
    QJsonObject envHelloPayload = gpsHelloPayload;
    envHelloPayload.insert("role", "environment_hub");
    decoded = decodeObject(unsyncedRoot("hello", envHelloPayload), true);
    QVERIFY(!decoded.ok);
    QCOMPARE(decoded.errorCode, QStringLiteral("INVALID_FIELD"));

    // A heartbeat/gps with null timestamp requires an already registered gps_tracker session.
    QJsonObject heartbeatPayload;
    heartbeatPayload.insert("uptime_ms", 123);
    decoded = decodeObject(unsyncedRoot("heartbeat", heartbeatPayload, 2), true);
    QVERIFY(!decoded.ok);
    QCOMPARE(decoded.errorCode, QStringLiteral("INVALID_FIELD"));
    decoded = decodeObject(unsyncedRoot("heartbeat", heartbeatPayload, 2), true, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));
    QCOMPARE(decoded.timeSynced, false);

    QJsonObject searchingPayload;
    searchingPayload.insert("valid", false);
    searchingPayload.insert("status", "searching");
    decoded = decodeObject(unsyncedRoot("gps", searchingPayload, 3), true);
    QVERIFY(!decoded.ok);
    QCOMPARE(decoded.errorCode, QStringLiteral("INVALID_FIELD"));
    decoded = decodeObject(unsyncedRoot("gps", searchingPayload, 3), true, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));
    QCOMPARE(decoded.timeSynced, false);
    const QByteArray searchingFrame = QJsonDocument(unsyncedRoot("gps", searchingPayload, 3)).toJson(QJsonDocument::Compact);
    decoded = decodeFrame(searchingFrame, true, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));
    decoded = decodeFrame(searchingFrame, true, false);
    QVERIFY(!decoded.ok);

    // No valid coordinates may be sent before UTC sync.
    QJsonObject fixedPayload;
    fixedPayload.insert("valid", true);
    fixedPayload.insert("status", "fixed");
    fixedPayload.insert("latitude", 22.5);
    fixedPayload.insert("longitude", 114.0);
    decoded = decodeObject(unsyncedRoot("gps", fixedPayload, 4), true, true);
    QVERIFY(!decoded.ok);
    QCOMPARE(decoded.errorCode, QStringLiteral("INVALID_PAYLOAD"));

    // Only hello/heartbeat/gps may use the unsynchronized envelope; time_synced must be explicit false.
    decoded = decodeObject(unsyncedRoot("event", QJsonObject{{"event", "x"}}, 5), true, true);
    QVERIFY(!decoded.ok);
    QCOMPARE(decoded.errorCode, QStringLiteral("INVALID_FIELD"));

    QJsonObject missingMarker = unsyncedRoot("hello", gpsHelloPayload);
    missingMarker.remove("time_synced");
    decoded = decodeObject(missingMarker, true);
    QVERIFY(!decoded.ok);
    QCOMPARE(decoded.errorCode, QStringLiteral("INVALID_FIELD"));

    QJsonObject trueMarker = unsyncedRoot("hello", gpsHelloPayload);
    trueMarker.insert("time_synced", true);
    decoded = decodeObject(trueMarker, true);
    QVERIFY(!decoded.ok);
    QCOMPARE(decoded.errorCode, QStringLiteral("INVALID_FIELD"));

    QJsonObject wrongTypeMarker = unsyncedRoot("hello", gpsHelloPayload);
    wrongTypeMarker.insert("time_synced", "false");
    decoded = decodeObject(wrongTypeMarker, true);
    QVERIFY(!decoded.ok);
    QCOMPARE(decoded.errorCode, QStringLiteral("INVALID_FIELD"));

    // Real timestamp paired with time_synced=false is contradictory and rejected.
    QJsonObject contradiction;
    contradiction.insert("protocol", protocolVersion());
    contradiction.insert("device_id", "bearpi-gps-001");
    contradiction.insert("msg_type", "gps");
    contradiction.insert("seq", 6);
    contradiction.insert("timestamp", "2026-12-27T12:35:19.500Z");
    contradiction.insert("time_synced", false);
    contradiction.insert("source", hardwareSource());
    contradiction.insert("payload", fixedPayload);
    decoded = decodeObject(contradiction, true, true);
    QVERIFY(!decoded.ok);
    QCOMPARE(decoded.errorCode, QStringLiteral("INVALID_FIELD"));

    // Once RMC A UTC is available, GPS messages use a real timestamp (+ optional time_synced=true).
    QJsonObject synced;
    synced.insert("protocol", protocolVersion());
    synced.insert("device_id", "bearpi-gps-001");
    synced.insert("msg_type", "gps");
    synced.insert("seq", 7);
    synced.insert("timestamp", "2026-12-27T12:35:19.500Z");
    synced.insert("time_synced", true);
    synced.insert("source", hardwareSource());
    synced.insert("payload", fixedPayload);
    decoded = decodeObject(synced, true, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));
    QCOMPARE(decoded.timeSynced, true);

    // Legacy environment messages without time_synced keep original validation (existing tests cover
    // valid ISO timestamps); null timestamp remains rejected for environment heartbeat sessions.
    QJsonObject envHeartbeat = unsyncedRoot("heartbeat", QJsonObject{{"uptime_ms", 1}}, 2);
    envHeartbeat.insert("device_id", "bearpi-hm-nano2-001");
    decoded = decodeObject(envHeartbeat, true, false);
    QVERIFY(!decoded.ok);
    QCOMPARE(decoded.errorCode, QStringLiteral("INVALID_FIELD"));
}

void ProtocolTest::gpsTimestampEnvelopeValidation()
{
    QJsonObject payload;
    payload.insert("valid", false);
    payload.insert("status", "searching");
    const QJsonObject good = makeDeviceMessage("bearpi-gps-001", "gps", 1, hardwareSource(), payload,
                                               QString(), "2026-12-27T12:35:19.500Z");
    QVERIFY(decodeObject(good, true).ok);

    QJsonObject missing = good;
    missing.remove("timestamp");
    QCOMPARE(decodeObject(missing, true).errorCode, QString("INVALID_FIELD"));

    QJsonObject noTimezone = good;
    noTimezone.insert("timestamp", "2026-12-27T12:35:19.500");
    QCOMPARE(decodeObject(noTimezone, true).errorCode, QString("INVALID_FIELD"));

    QJsonObject numericTimestamp = good;
    numericTimestamp.insert("timestamp", 1798374919);
    QCOMPARE(decodeObject(numericTimestamp, true).errorCode, QString("INVALID_FIELD"));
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
