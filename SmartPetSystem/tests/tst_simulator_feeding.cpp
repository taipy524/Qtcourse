#include <QtTest>

#include "protocol.h"
#include "protocol_codec.h"
#include "simulator_engine.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

using namespace smartpet;

class SimulatorFeedingTest : public QObject
{
    Q_OBJECT
private slots:
    void feederHelloAndNoEnvironmentTraffic();
    void feedRefillValidationDedupAndRoleIsolation();
    void feederAutoRefillRule();
    void feederStatePersistence();
};

namespace {

SimulatorConfig feederConfig()
{
    SimulatorConfig config;
    config.role = QStringLiteral("feeder");
    config.deviceId = QStringLiteral("sim-feeder-unit-001");
    config.deviceName = QStringLiteral("Unit Feeder Simulator");
    config.model = QStringLiteral("Virtual Smart Feeder");
    config.firmwareVersion = QStringLiteral("1.0.0-sim-feeder");
    config.source = QStringLiteral("simulation");
    config.capacityG = 500.0;
    config.initialStockG = 100.0;
    config.heartbeatIntervalMs = 60;
    config.telemetryIntervalMs = 40;
    config.feederAutoThresholdG = 100.0;
    config.feederAutoAddG = 100.0;
    config.feederAutoCheckIntervalMs = 30;
    config.persistState = false;
    return config;
}

QJsonObject command(const SimulatorConfig &config, const QString &requestId, const QString &name,
                    const QJsonObject &params)
{
    return makeCommandMessage(config.deviceId, requestId, name, params);
}

const QJsonObject *findMessage(const QVector<QJsonObject> &outbound, const QString &msgType)
{
    for (int i = outbound.size() - 1; i >= 0; --i) {
        if (outbound.at(i).value(QStringLiteral("msg_type")).toString() == msgType)
            return &outbound.at(i);
    }
    return nullptr;
}

} // namespace

void SimulatorFeedingTest::feederHelloAndNoEnvironmentTraffic()
{
    const SimulatorConfig config = feederConfig();
    SimulatorEngine engine(config);
    QVERIFY(engine.isFeederMode());
    QVERIFY(!engine.isGpsMode());

    QVector<QJsonObject> outbound;
    connect(&engine, &SimulatorEngine::outboundMessage, this,
            [&outbound](const QJsonObject &message) { outbound.append(message); });

    engine.onTransportConnected();
    QVERIFY(!outbound.isEmpty());
    const DecodedMessage hello = decodeObject(outbound.first(), true);
    QVERIFY2(hello.ok, qPrintable(hello.error));
    QCOMPARE(hello.root.value(QStringLiteral("msg_type")).toString(), QStringLiteral("hello"));
    QCOMPARE(hello.root.value(QStringLiteral("seq")).toInt(), 1);
    QCOMPARE(hello.root.value(QStringLiteral("source")).toString(), QStringLiteral("simulation"));
    QCOMPARE(hello.payload.value(QStringLiteral("role")).toString(), QStringLiteral("feeder"));
    const QJsonArray caps = hello.payload.value(QStringLiteral("capabilities")).toArray();
    QVERIFY(caps.contains(QStringLiteral("heartbeat")));
    QVERIFY(caps.contains(QStringLiteral("feeder")));
    QVERIFY(!caps.contains(QStringLiteral("telemetry")));
    QVERIFY(!caps.contains(QStringLiteral("light")));
    QVERIFY(!caps.contains(QStringLiteral("motor")));
    const QJsonObject feeder = hello.payload.value(QStringLiteral("state")).toObject()
                                   .value(QStringLiteral("feeder")).toObject();
    QCOMPARE(feeder.value(QStringLiteral("present")).toBool(), true);
    QCOMPARE(feeder.value(QStringLiteral("capacity_g")).toDouble(), 500.0);
    QCOMPARE(feeder.value(QStringLiteral("stock_g")).toDouble(), 100.0);

    outbound.clear();
    engine.sendTelemetryNow();
    QVERIFY(outbound.isEmpty());

    // Periodic traffic is heartbeat only; no telemetry/gps messages are generated in feeder mode.
    QTest::qWait(350);
    QVERIFY2(outbound.size() >= 2, qPrintable(QStringLiteral("outbound=") + QString::number(outbound.size())));
    int lastSeq = 1;
    for (const QJsonObject &message : outbound) {
        const DecodedMessage decoded = decodeObject(message, true);
        QVERIFY2(decoded.ok, qPrintable(decoded.error));
        QCOMPARE(message.value(QStringLiteral("msg_type")).toString(), QStringLiteral("heartbeat"));
        QCOMPARE(message.value(QStringLiteral("source")).toString(), QStringLiteral("simulation"));
        const int seq = message.value(QStringLiteral("seq")).toInt();
        QVERIFY(seq > lastSeq);
        lastSeq = seq;
    }

    engine.onTransportDisconnected();
    outbound.clear();
    QTest::qWait(100);
    QVERIFY(outbound.isEmpty());
}

void SimulatorFeedingTest::feedRefillValidationDedupAndRoleIsolation()
{
    const SimulatorConfig config = feederConfig();
    SimulatorEngine engine(config);

    QVector<QJsonObject> outbound;
    connect(&engine, &SimulatorEngine::outboundMessage, this,
            [&outbound](const QJsonObject &message) { outbound.append(message); });

    engine.onTransportConnected();
    outbound.clear();

    // Successful feed: 100 - 30 = 70 g.
    const QJsonObject feed30 = command(config, QStringLiteral("req-feed-1"), QStringLiteral("feed"),
                                       QJsonObject{{QStringLiteral("weight_g"), 30.0}});
    engine.handleIncomingFrame(QJsonDocument(feed30).toJson(QJsonDocument::Compact));
    const QJsonObject *ack = findMessage(outbound, QStringLiteral("ack"));
    QVERIFY(ack != nullptr);
    DecodedMessage decoded = decodeObject(*ack, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));
    QVERIFY(decoded.payload.value(QStringLiteral("success")).toBool());
    QCOMPARE(decoded.payload.value(QStringLiteral("status")).toString(), QStringLiteral("completed"));
    QCOMPARE(decoded.payload.value(QStringLiteral("result")).toObject().value(QStringLiteral("dispensed_g")).toDouble(), 30.0);
    QCOMPARE(decoded.payload.value(QStringLiteral("result")).toObject().value(QStringLiteral("remaining_g")).toDouble(), 70.0);
    QCOMPARE(decoded.payload.value(QStringLiteral("state")).toObject().value(QStringLiteral("feeder")).toObject()
                 .value(QStringLiteral("stock_g")).toDouble(), 70.0);
    QCOMPARE(engine.stockG(), 70.0);
    QCOMPARE(engine.feedCount(), 1);
    QCOMPARE(engine.totalDispensedG(), 30.0);
    QVERIFY(findMessage(outbound, QStringLiteral("status")) != nullptr);

    // Same request_id must replay the ACK without deducting stock again.
    outbound.clear();
    engine.handleIncomingFrame(QJsonDocument(feed30).toJson(QJsonDocument::Compact));
    ack = findMessage(outbound, QStringLiteral("ack"));
    QVERIFY(ack != nullptr);
    decoded = decodeObject(*ack, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));
    QCOMPARE(decoded.payload.value(QStringLiteral("result")).toObject().value(QStringLiteral("remaining_g")).toDouble(), 70.0);
    QCOMPARE(engine.stockG(), 70.0);
    QCOMPARE(engine.feedCount(), 1);
    QCOMPARE(engine.totalDispensedG(), 30.0);

    // Insufficient stock rejected, state unchanged.
    outbound.clear();
    const QJsonObject feed100 = command(config, QStringLiteral("req-feed-2"), QStringLiteral("feed"),
                                        QJsonObject{{QStringLiteral("weight_g"), 100.0}});
    engine.handleIncomingFrame(QJsonDocument(feed100).toJson(QJsonDocument::Compact));
    ack = findMessage(outbound, QStringLiteral("ack"));
    QVERIFY(ack != nullptr);
    decoded = decodeObject(*ack, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));
    QVERIFY(!decoded.payload.value(QStringLiteral("success")).toBool());
    QCOMPARE(decoded.payload.value(QStringLiteral("error_code")).toString(), QStringLiteral("STOCK_INSUFFICIENT"));
    QCOMPARE(engine.stockG(), 70.0);

    // Single feed exceeding capacity rejected.
    outbound.clear();
    const QJsonObject feed600 = command(config, QStringLiteral("req-feed-3"), QStringLiteral("feed"),
                                        QJsonObject{{QStringLiteral("weight_g"), 600.0}});
    engine.handleIncomingFrame(QJsonDocument(feed600).toJson(QJsonDocument::Compact));
    ack = findMessage(outbound, QStringLiteral("ack"));
    QVERIFY(ack != nullptr);
    decoded = decodeObject(*ack, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));
    QCOMPARE(decoded.payload.value(QStringLiteral("error_code")).toString(), QStringLiteral("WEIGHT_EXCEEDS_CAPACITY"));
    QCOMPARE(engine.stockG(), 70.0);

    // Refill success and capacity-exceeded rejection.
    outbound.clear();
    const QJsonObject refill100 = command(config, QStringLiteral("req-refill-1"), QStringLiteral("refill"),
                                          QJsonObject{{QStringLiteral("amount_g"), 100.0}});
    engine.handleIncomingFrame(QJsonDocument(refill100).toJson(QJsonDocument::Compact));
    ack = findMessage(outbound, QStringLiteral("ack"));
    QVERIFY(ack != nullptr);
    decoded = decodeObject(*ack, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));
    QVERIFY(decoded.payload.value(QStringLiteral("success")).toBool());
    QCOMPARE(decoded.payload.value(QStringLiteral("result")).toObject().value(QStringLiteral("added_g")).toDouble(), 100.0);
    QCOMPARE(decoded.payload.value(QStringLiteral("result")).toObject().value(QStringLiteral("remaining_g")).toDouble(), 170.0);
    QCOMPARE(engine.stockG(), 170.0);

    outbound.clear();
    const QJsonObject refill400 = command(config, QStringLiteral("req-refill-2"), QStringLiteral("refill"),
                                          QJsonObject{{QStringLiteral("amount_g"), 400.0}});
    engine.handleIncomingFrame(QJsonDocument(refill400).toJson(QJsonDocument::Compact));
    ack = findMessage(outbound, QStringLiteral("ack"));
    QVERIFY(ack != nullptr);
    decoded = decodeObject(*ack, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));
    QVERIFY(!decoded.payload.value(QStringLiteral("success")).toBool());
    QCOMPARE(decoded.payload.value(QStringLiteral("error_code")).toString(), QStringLiteral("CAPACITY_EXCEEDED"));
    QCOMPARE(engine.stockG(), 170.0);

    // Dedicated feeder rejects environment commands and keeps its state.
    outbound.clear();
    const QJsonObject modeCmd = command(config, QStringLiteral("req-mode-1"), QStringLiteral("set_mode"),
                                        QJsonObject{{QStringLiteral("mode"), QStringLiteral("manual")}});
    engine.handleIncomingFrame(QJsonDocument(modeCmd).toJson(QJsonDocument::Compact));
    ack = findMessage(outbound, QStringLiteral("ack"));
    QVERIFY(ack != nullptr);
    decoded = decodeObject(*ack, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));
    QVERIFY(!decoded.payload.value(QStringLiteral("success")).toBool());
    QCOMPARE(decoded.payload.value(QStringLiteral("error_code")).toString(), QStringLiteral("UNKNOWN_COMMAND"));
    QCOMPARE(decoded.payload.value(QStringLiteral("state")).toObject().value(QStringLiteral("mode")).toString(),
             QStringLiteral("auto"));

    // Local stock adjustment and reset.
    engine.setStockG(80.0);
    QCOMPARE(engine.stockG(), 80.0);
    outbound.clear();
    const QJsonObject feed80 = command(config, QStringLiteral("req-feed-4"), QStringLiteral("feed"),
                                       QJsonObject{{QStringLiteral("weight_g"), 80.0}});
    engine.handleIncomingFrame(QJsonDocument(feed80).toJson(QJsonDocument::Compact));
    QCOMPARE(engine.stockG(), 0.0);
    QCOMPARE(engine.feedCount(), 2);
    QCOMPARE(engine.totalDispensedG(), 110.0);

    engine.resetState();
    QCOMPARE(engine.stockG(), config.initialStockG);
    QCOMPARE(engine.capacityG(), config.capacityG);
    QCOMPARE(engine.feedCount(), 0);
    QCOMPARE(engine.totalDispensedG(), 0.0);

    engine.onTransportDisconnected();
}

void SimulatorFeedingTest::feederAutoRefillRule()
{
    SimulatorConfig config = feederConfig();
    SimulatorEngine engine(config);
    QVector<QJsonObject> outbound;
    connect(&engine, &SimulatorEngine::outboundMessage, this,
            [&outbound](const QJsonObject &message) { outbound.append(message); });
    engine.onTransportConnected();
    outbound.clear();

    // Enable auto refill: stock 100 < threshold 150, so it refills by 100 g to 200 g.
    const QJsonObject enable = command(config, QStringLiteral("req-auto-1"), QStringLiteral("set_feeder_auto"),
                                       QJsonObject{{QStringLiteral("enabled"), true},
                                                   {QStringLiteral("threshold_g"), 150.0},
                                                   {QStringLiteral("add_g"), 100.0}});
    engine.handleIncomingFrame(QJsonDocument(enable).toJson(QJsonDocument::Compact));
    const QJsonObject *ack = findMessage(outbound, QStringLiteral("ack"));
    QVERIFY(ack != nullptr);
    DecodedMessage decoded = decodeObject(*ack, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));
    QVERIFY(decoded.payload.value(QStringLiteral("success")).toBool());
    QCOMPARE(decoded.payload.value(QStringLiteral("result")).toObject().value(QStringLiteral("auto_mode")).toBool(), true);
    QCOMPARE(decoded.payload.value(QStringLiteral("result")).toObject().value(QStringLiteral("threshold_g")).toDouble(), 150.0);
    QCOMPARE(decoded.payload.value(QStringLiteral("result")).toObject().value(QStringLiteral("add_g")).toDouble(), 100.0);
    QVERIFY(engine.feederAutoMode());
    QCOMPARE(engine.feederAutoThresholdG(), 150.0);
    QCOMPARE(engine.feederAutoAddG(), 100.0);
    QTRY_COMPARE_WITH_TIMEOUT(engine.stockG(), 200.0, 500);
    QCOMPARE(engine.autoRefillCount(), 1);
    QTest::qWait(80);
    QCOMPARE(engine.stockG(), 200.0); // above threshold: no repeated refill loop

    // Feeding 80 g brings stock to 120 g (< 150), so auto refill restores +100 g.
    outbound.clear();
    const QJsonObject feed = command(config, QStringLiteral("req-auto-feed-1"), QStringLiteral("feed"),
                                     QJsonObject{{QStringLiteral("weight_g"), 80.0}});
    engine.handleIncomingFrame(QJsonDocument(feed).toJson(QJsonDocument::Compact));
    QTRY_COMPARE_WITH_TIMEOUT(engine.stockG(), 220.0, 500);
    QCOMPARE(engine.autoRefillCount(), 2);
    QTest::qWait(80);
    QCOMPARE(engine.stockG(), 220.0);

    // Disable auto mode: setting stock below threshold must not refill.
    outbound.clear();
    const QJsonObject disable = command(config, QStringLiteral("req-auto-2"), QStringLiteral("set_feeder_auto"),
                                        QJsonObject{{QStringLiteral("enabled"), false},
                                                    {QStringLiteral("threshold_g"), 150.0},
                                                    {QStringLiteral("add_g"), 100.0}});
    engine.handleIncomingFrame(QJsonDocument(disable).toJson(QJsonDocument::Compact));
    ack = findMessage(outbound, QStringLiteral("ack"));
    QVERIFY(ack != nullptr);
    decoded = decodeObject(*ack, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));
    QVERIFY(decoded.payload.value(QStringLiteral("success")).toBool());
    QVERIFY(!engine.feederAutoMode());
    const int refillsBefore = engine.autoRefillCount();
    engine.setStockG(50.0);
    QTest::qWait(90);
    QCOMPARE(engine.stockG(), 50.0);
    QCOMPARE(engine.autoRefillCount(), refillsBefore);

    // Capacity cap: 450 g with threshold 490 / add 100 only adds the remaining 50 g to capacity 500.
    engine.setStockG(450.0);
    outbound.clear();
    const QJsonObject capEnable = command(config, QStringLiteral("req-auto-3"), QStringLiteral("set_feeder_auto"),
                                          QJsonObject{{QStringLiteral("enabled"), true},
                                                      {QStringLiteral("threshold_g"), 490.0},
                                                      {QStringLiteral("add_g"), 100.0}});
    engine.handleIncomingFrame(QJsonDocument(capEnable).toJson(QJsonDocument::Compact));
    QTRY_COMPARE_WITH_TIMEOUT(engine.stockG(), 500.0, 500);
    QCOMPARE(engine.autoRefillCount(), refillsBefore + 1);
    QTest::qWait(80);
    QCOMPARE(engine.stockG(), 500.0);

    // Rule larger than capacity is rejected and does not alter current rule.
    outbound.clear();
    const QJsonObject tooLarge = command(config, QStringLiteral("req-auto-4"), QStringLiteral("set_feeder_auto"),
                                         QJsonObject{{QStringLiteral("enabled"), true},
                                                     {QStringLiteral("threshold_g"), 600.0},
                                                     {QStringLiteral("add_g"), 100.0}});
    engine.handleIncomingFrame(QJsonDocument(tooLarge).toJson(QJsonDocument::Compact));
    ack = findMessage(outbound, QStringLiteral("ack"));
    QVERIFY(ack != nullptr);
    decoded = decodeObject(*ack, true);
    QVERIFY2(decoded.ok, qPrintable(decoded.error));
    QVERIFY(!decoded.payload.value(QStringLiteral("success")).toBool());
    QCOMPARE(decoded.payload.value(QStringLiteral("error_code")).toString(), QStringLiteral("INVALID_PARAMS"));
    QCOMPARE(engine.feederAutoThresholdG(), 490.0);

    engine.resetState();
    QVERIFY(!engine.feederAutoMode());
    QCOMPARE(engine.stockG(), config.initialStockG);
    QCOMPARE(engine.autoRefillCount(), 0);
    engine.onTransportDisconnected();
}

void SimulatorFeedingTest::feederStatePersistence()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    SimulatorConfig config = feederConfig();
    config.persistState = true;
    config.stateFilePath = dir.filePath(QStringLiteral("feeder_state.json"));

    {
        SimulatorEngine first(config);
        QVector<QJsonObject> outbound;
        connect(&first, &SimulatorEngine::outboundMessage, this,
                [&outbound](const QJsonObject &message) { outbound.append(message); });
        first.onTransportConnected();
        const QJsonObject feed = command(config, QStringLiteral("req-persist-1"), QStringLiteral("feed"),
                                         QJsonObject{{QStringLiteral("weight_g"), 25.0}});
        first.handleIncomingFrame(QJsonDocument(feed).toJson(QJsonDocument::Compact));
        QCOMPARE(first.stockG(), 75.0);
        const QJsonObject autoRule = command(config, QStringLiteral("req-persist-auto"), QStringLiteral("set_feeder_auto"),
                                             QJsonObject{{QStringLiteral("enabled"), true},
                                                         {QStringLiteral("threshold_g"), 120.0},
                                                         {QStringLiteral("add_g"), 60.0}});
        first.handleIncomingFrame(QJsonDocument(autoRule).toJson(QJsonDocument::Compact));
        first.onTransportDisconnected();
    }

    SimulatorEngine second(config);
    QCOMPARE(second.capacityG(), 500.0);
    QCOMPARE(second.feederAutoMode(), true);
    QCOMPARE(second.feederAutoThresholdG(), 120.0);
    QCOMPARE(second.feederAutoAddG(), 60.0);
}

QTEST_GUILESS_MAIN(SimulatorFeedingTest)
#include "tst_simulator_feeding.moc"
