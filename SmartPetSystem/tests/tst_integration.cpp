#include <QtTest>

#include "alarm_repository.h"
#include "alarm_service.h"
#include "command_manager.h"
#include "control_service.h"
#include "database.h"
#include "device_repository.h"
#include "device_server.h"
#include "device_service.h"
#include "environment_repository.h"
#include "environment_service.h"
#include "feeding_repository.h"
#include "feeding_service.h"
#include "gps_repository.h"
#include "gps_service.h"
#include "pet_repository.h"
#include "pet_service.h"
#include "protocol.h"
#include "settings_repository.h"
#include "simulator_connection.h"
#include "simulator_engine.h"
#include "time_utils.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSqlQuery>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <functional>
#include <memory>

using namespace smartpet;

class IntegrationTest : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();

    void handshakeTelemetryAndControl();
    void autoPolicyOverTcp();
    void feedingStockFailureAndRefill();
    void scheduledFeedingOncePerDay();
    void timeoutOfflineAndReconnect();
    void malformedAndAbnormalData();
    void gpsDeviceIsolationPersistenceAndReconnect();
    void gpsSimulatorEndToEndWithEnvironment();
    void gpsUnsynchronizedColdStartThenSync();
    void dedicatedFeederSimulatorSelectsAndFeeds();

private:
    bool waitForResult(const QString &requestId, CommandResult *out, int timeoutMs = 2500);
    bool connectSimulator();
    bool waitOnline(int timeoutMs = 2500);
    int countActiveAlarms(const QString &type);
    QVector<AlarmRecord> alarmsOfType(const QString &type);

    std::unique_ptr<QTemporaryDir> m_dir;
    std::unique_ptr<DatabaseManager> m_db;
    std::unique_ptr<PetRepository> m_petRepo;
    std::unique_ptr<FeedingRepository> m_feedingRepo;
    std::unique_ptr<EnvironmentRepository> m_envRepo;
    std::unique_ptr<DeviceRepository> m_deviceRepo;
    std::unique_ptr<GpsRepository> m_gpsRepo;
    std::unique_ptr<AlarmRepository> m_alarmRepo;
    std::unique_ptr<SettingsRepository> m_settingsRepo;

    std::unique_ptr<DeviceServer> m_server;
    std::unique_ptr<AlarmService> m_alarmService;
    std::unique_ptr<DeviceService> m_deviceService;
    std::unique_ptr<GpsService> m_gpsService;
    std::unique_ptr<CommandManager> m_commandManager;
    std::unique_ptr<EnvironmentService> m_envService;
    std::unique_ptr<ControlService> m_controlService;
    std::unique_ptr<FeedingService> m_feedingService;
    std::unique_ptr<PetService> m_petService;

    std::unique_ptr<SimulatorEngine> m_engine;
    std::unique_ptr<SimulatorConnection> m_connection;
    QVector<CommandResult> m_results;
    QString m_deviceId;
};

void IntegrationTest::init()
{
    m_results.clear();
    m_deviceId = QStringLiteral("sim-hub-001");
    m_dir.reset(new QTemporaryDir);
    QVERIFY(m_dir->isValid());

    m_db.reset(new DatabaseManager);
    QString error;
    QVERIFY2(m_db->open(m_dir->filePath("smartpet.db"), &error), qPrintable(error));
    QVERIFY2(m_db->initializeSchema(&error), qPrintable(error));
    m_petRepo.reset(new PetRepository(m_db.get()));
    m_feedingRepo.reset(new FeedingRepository(m_db.get()));
    m_envRepo.reset(new EnvironmentRepository(m_db.get()));
    m_deviceRepo.reset(new DeviceRepository(m_db.get()));
    m_gpsRepo.reset(new GpsRepository(m_db.get()));
    m_alarmRepo.reset(new AlarmRepository(m_db.get()));
    m_settingsRepo.reset(new SettingsRepository(m_db.get()));

    m_server.reset(new DeviceServer);
    QVERIFY2(m_server->listen("127.0.0.1", 0, &error), qPrintable(error));
    m_alarmService.reset(new AlarmService(m_alarmRepo.get()));
    m_deviceService.reset(new DeviceService(m_server.get(), m_deviceRepo.get()));
    m_deviceService->setHeartbeatTimeoutMs(400);
    m_gpsService.reset(new GpsService(m_gpsRepo.get(), m_deviceService.get()));
    m_commandManager.reset(new CommandManager(m_deviceService.get(), m_deviceRepo.get()));
    m_commandManager->setControlTimeoutMs(350);
    m_commandManager->setFeedingTimeoutMs(500);
    m_envService.reset(new EnvironmentService(m_envRepo.get(), m_deviceService.get(), m_alarmService.get()));
    m_envService->setStaleTimeoutMs(600);
    m_controlService.reset(new ControlService(m_deviceService.get(), m_commandManager.get(),
                                              m_deviceRepo.get(), m_alarmService.get()));
    m_feedingService.reset(new FeedingService(m_feedingRepo.get(), m_petRepo.get(), m_settingsRepo.get(),
                                              m_deviceService.get(), m_alarmService.get(), m_commandManager.get()));
    m_petService.reset(new PetService(m_petRepo.get()));
    connect(m_commandManager.get(), &CommandManager::commandFinished, this,
            [this](const CommandResult &result) { m_results.append(result); });

    SimulatorConfig config;
    config.deviceId = m_deviceId;
    config.telemetryIntervalMs = 80;
    config.heartbeatIntervalMs = 80;
    config.initialStockG = 200.0;
    config.capacityG = 500.0;
    config.baseTemperatureC = 24.0;
    config.baseHumidityPct = 50.0;
    config.baseLightLux = 400.0;
    config.persistState = false;
    m_engine.reset(new SimulatorEngine(config));
    m_connection.reset(new SimulatorConnection(m_engine.get()));
    m_connection->setEndpoint("127.0.0.1", m_server->port());
    QVERIFY(connectSimulator());
}

void IntegrationTest::cleanup()
{
    if (m_connection) {
        m_connection->setOnline(false);
        m_connection.reset();
    }
    m_engine.reset();
    m_petService.reset();
    m_feedingService.reset();
    m_controlService.reset();
    m_envService.reset();
    m_commandManager.reset();
    m_gpsService.reset();
    m_deviceService.reset();
    m_alarmService.reset();
    if (m_server)
        m_server->stop();
    m_server.reset();
    m_settingsRepo.reset();
    m_alarmRepo.reset();
    m_gpsRepo.reset();
    m_deviceRepo.reset();
    m_envRepo.reset();
    m_feedingRepo.reset();
    m_petRepo.reset();
    if (m_db) {
        m_db->close();
        m_db.reset();
    }
    m_dir.reset();
}

bool IntegrationTest::connectSimulator()
{
    m_connection->setOnline(true);
    return true;
}

bool IntegrationTest::waitOnline(int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        if (m_deviceService->isOnline(m_deviceId))
            return true;
        QTest::qWait(10);
    }
    return m_deviceService->isOnline(m_deviceId);
}

bool IntegrationTest::waitForResult(const QString &requestId, CommandResult *out, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        for (const CommandResult &result : m_results) {
            if (result.requestId == requestId) {
                if (out)
                    *out = result;
                return true;
            }
        }
        QTest::qWait(10);
    }
    return false;
}

QVector<AlarmRecord> IntegrationTest::alarmsOfType(const QString &type)
{
    AlarmFilter filter;
    filter.alarmType = type;
    filter.limit = 1000;
    return m_alarmService->list(filter);
}

int IntegrationTest::countActiveAlarms(const QString &type)
{
    int count = 0;
    for (const AlarmRecord &alarm : alarmsOfType(type)) {
        if (alarm.isActive)
            ++count;
    }
    return count;
}

void IntegrationTest::handshakeTelemetryAndControl()
{
    QVERIFY(waitOnline());
    QTRY_VERIFY_WITH_TIMEOUT(m_envRepo->count() >= 2, 2500);

    const DeviceService::DeviceState state = m_deviceService->state(m_deviceId);
    QCOMPARE(state.deviceName, QString("智能宠物模拟设备"));
    QCOMPARE(state.role, QString("all_in_one"));
    QVERIFY(state.transportConnected);
    QVERIFY(state.online);
    QVERIFY(state.hasFeeder);
    QCOMPARE(state.feederStockG, 200.0);
    QCOMPARE(state.source, QString("simulation"));

    const QVector<EnvSample> samples = m_envRepo->queryRange(QString(), QString(), 100);
    QVERIFY(!samples.isEmpty());
    QCOMPARE(samples.first().source, QString("simulation"));
    QCOMPARE(samples.first().deviceId, m_deviceId);
    QVERIFY(m_envService->hasLatest(m_deviceId));
    QVERIFY(m_envService->isFresh(m_deviceId));

    // Auto mode must reject manual actuator commands, with a matching ACK.
    SubmitOutcome outcome = m_controlService->setLight(m_deviceId, true);
    QVERIFY2(outcome.accepted, qPrintable(outcome.errorMessage));
    CommandResult result;
    QVERIFY(waitForResult(outcome.requestId, &result));
    QVERIFY(!result.success);
    QCOMPARE(result.status, QString("rejected"));
    QCOMPARE(result.errorCode, QString("MODE_CONFLICT"));
    QVERIFY(!m_deviceService->primaryState().lightOn);

    outcome = m_controlService->setMode(m_deviceId, "manual");
    QVERIFY(outcome.accepted);
    QVERIFY(waitForResult(outcome.requestId, &result));
    QVERIFY2(result.success, qPrintable(result.errorMessage));
    QCOMPARE(m_deviceService->primaryState().mode, QString("manual"));

    outcome = m_controlService->setLight(m_deviceId, true);
    QVERIFY(outcome.accepted);
    QVERIFY(waitForResult(outcome.requestId, &result));
    QVERIFY(result.success);
    QVERIFY(m_deviceService->primaryState().lightOn);

    outcome = m_controlService->setMotor(m_deviceId, true);
    QVERIFY(outcome.accepted);
    QVERIFY(waitForResult(outcome.requestId, &result));
    QVERIFY(result.success);
    QVERIFY(m_deviceService->primaryState().motorOn);

    Thresholds thresholds;
    thresholds.tempHighC = 28.0;
    thresholds.lightOnBelowLux = 120.0;
    thresholds.lightOffAboveLux = 260.0;
    outcome = m_controlService->setThresholds(m_deviceId, thresholds);
    QVERIFY(outcome.accepted);
    QVERIFY(waitForResult(outcome.requestId, &result));
    QVERIFY(result.success);
    QCOMPARE(m_deviceService->primaryState().thresholds.tempHighC, 28.0);
    QCOMPARE(m_deviceService->primaryState().thresholds.lightOnBelowLux, 120.0);

    // Invalid thresholds are rejected locally and never sent.
    Thresholds invalid = thresholds;
    invalid.tempLowC = invalid.tempHighC + 1.0;
    const int pendingBefore = m_commandManager->pendingCount();
    outcome = m_controlService->setThresholds(m_deviceId, invalid);
    QVERIFY(!outcome.accepted);
    QCOMPARE(outcome.errorCode, QString("INVALID_PARAMS"));
    QCOMPARE(m_commandManager->pendingCount(), pendingBefore);

    // The command log contains real completed and rejected commands.
    const QVector<ControlLogEntry> controlLogs = m_deviceRepo->listControlLogs(100);
    QVERIFY(controlLogs.size() >= 5);
    int completed = 0;
    int rejected = 0;
    for (const ControlLogEntry &entry : controlLogs) {
        if (entry.status == "completed")
            ++completed;
        if (entry.status == "rejected")
            ++rejected;
    }
    QVERIFY(completed >= 4);
    QVERIFY(rejected >= 1);
}

void IntegrationTest::autoPolicyOverTcp()
{
    QVERIFY(waitOnline());
    // Force stable telemetry, low light => auto light ON.
    m_engine->setOverrideEnabled(true);
    m_engine->setOverrideValues(24.0, 50.0, 10.0);
    QTRY_VERIFY_WITH_TIMEOUT(m_deviceService->primaryState().lightOn, 2500);
    QCOMPARE(m_deviceService->primaryState().mode, QString("auto"));
    QVERIFY(!m_deviceService->primaryState().motorOn);

    // Middle of hysteresis band: light remains ON across several telemetry cycles.
    m_engine->setOverrideValues(24.0, 50.0, 200.0);
    QTest::qWait(300);
    QVERIFY(m_deviceService->primaryState().lightOn);

    // Above off threshold: auto light OFF.
    m_engine->setOverrideValues(24.0, 50.0, 400.0);
    QTRY_VERIFY_WITH_TIMEOUT(!m_deviceService->primaryState().lightOn, 2500);

    // High temperature => motor ON.
    m_engine->setOverrideValues(35.0, 50.0, 400.0);
    QTRY_VERIFY_WITH_TIMEOUT(m_deviceService->primaryState().motorOn, 2500);

    // Still above the recovery bound (30 - 1 = 29): motor must hold ON.
    m_engine->setOverrideValues(29.5, 50.0, 400.0);
    QTest::qWait(300);
    QVERIFY(m_deviceService->primaryState().motorOn);

    // Recovered: motor OFF.
    m_engine->setOverrideValues(28.0, 50.0, 400.0);
    QTRY_VERIFY_WITH_TIMEOUT(!m_deviceService->primaryState().motorOn, 2500);

    int autoLogs = 0;
    const QVector<ControlLogEntry> logs = m_deviceRepo->listControlLogs(200);
    for (const ControlLogEntry &entry : logs) {
        if (entry.triggerType == "auto" && entry.command == "auto_adjust")
            ++autoLogs;
    }
    QVERIFY2(autoLogs >= 4, qPrintable(QString("auto logs = %1").arg(autoLogs)));
}

void IntegrationTest::feedingStockFailureAndRefill()
{
    QVERIFY(waitOnline());
    QTRY_VERIFY_WITH_TIMEOUT(m_envRepo->count() >= 1, 2000);

    Pet pet;
    pet.name = "豆包";
    pet.species = "猫";
    pet.ageYears = 2.0;
    pet.weightKg = 4.5;
    const ServiceResult petResult = m_petService->add(pet);
    QVERIFY2(petResult.ok, qPrintable(petResult.error));

    // Manual feed: pending/executing -> ACK -> completed, stock updated by simulator.
    SubmitOutcome outcome = m_feedingService->manualFeed(petResult.id, 30.0);
    QVERIFY2(outcome.accepted, qPrintable(outcome.errorMessage));
    CommandResult result;
    QVERIFY(waitForResult(outcome.requestId, &result));
    QVERIFY2(result.success, qPrintable(result.errorMessage));
    QCOMPARE(result.result.value("dispensed_g").toDouble(), 30.0);
    QCOMPARE(result.result.value("remaining_g").toDouble(), 170.0);
    QCOMPARE(m_deviceService->primaryState().feederStockG, 170.0);

    QVector<FeedingRecord> records = m_feedingService->recordsForDate(QDate::currentDate());
    FeedingRecord found;
    bool foundRecord = false;
    for (const FeedingRecord &record : records) {
        if (record.requestId == outcome.requestId) {
            found = record;
            foundRecord = true;
        }
    }
    QVERIFY(foundRecord);
    QCOMPARE(found.status, QString("completed"));
    QVERIFY(found.hasActualWeight);
    QCOMPARE(found.actualWeightG, 30.0);
    QCOMPARE(found.source, QString("simulation"));
    QCOMPARE(found.triggerType, QString("manual"));

    // Injected failure: no stock deduction, failed record and episodic alarm.
    m_engine->setFailMode(SimulatorEngine::FailMode::Next);
    outcome = m_feedingService->manualFeed(petResult.id, 20.0);
    QVERIFY(outcome.accepted);
    QVERIFY(waitForResult(outcome.requestId, &result));
    QVERIFY(!result.success);
    QCOMPARE(result.errorCode, QString("INJECTED_FAILURE"));
    QCOMPARE(m_deviceService->primaryState().feederStockG, 170.0);
    QVERIFY(m_engine->failMode() == SimulatorEngine::FailMode::None);
    QCOMPARE(alarmsOfType("feed_failed").size(), 1);
    for (const FeedingRecord &record : m_feedingService->recordsForDate(QDate::currentDate())) {
        if (record.requestId == outcome.requestId) {
            QCOMPARE(record.status, QString("failed"));
            QCOMPARE(record.failureCode, QString("INJECTED_FAILURE"));
            QVERIFY(!record.hasActualWeight);
        }
    }

    // Insufficient stock (400 g <= capacity, > stock 170): rejected, no deduction, second alarm.
    outcome = m_feedingService->manualFeed(petResult.id, 400.0);
    QVERIFY(outcome.accepted);
    QVERIFY(waitForResult(outcome.requestId, &result));
    QVERIFY(!result.success);
    QCOMPARE(result.errorCode, QString("STOCK_INSUFFICIENT"));
    QCOMPARE(m_deviceService->primaryState().feederStockG, 170.0);
    QCOMPARE(alarmsOfType("feed_failed").size(), 2);

    // Refill beyond capacity is rejected without partial refill.
    outcome = m_feedingService->startRefill(350.0);
    QVERIFY(outcome.accepted);
    QVERIFY(waitForResult(outcome.requestId, &result));
    QVERIFY(!result.success);
    QCOMPARE(result.errorCode, QString("CAPACITY_EXCEEDED"));
    QCOMPARE(m_deviceService->primaryState().feederStockG, 170.0);
    QCOMPARE(alarmsOfType("refill_failed").size(), 1);

    // Valid refill: 170 + 100 = 270.
    outcome = m_feedingService->startRefill(100.0);
    QVERIFY(outcome.accepted);
    QVERIFY(waitForResult(outcome.requestId, &result));
    QVERIFY2(result.success, qPrintable(result.errorMessage));
    QCOMPARE(m_deviceService->primaryState().feederStockG, 270.0);

    // Low stock alarm follows configured threshold and recovers when threshold lowered.
    QString error;
    QVERIFY(m_feedingService->setLowStockThreshold(280.0, &error));
    QCOMPARE(countActiveAlarms("low_stock"), 1);
    QVERIFY(m_feedingService->setLowStockThreshold(50.0, &error));
    QCOMPARE(countActiveAlarms("low_stock"), 0);

    const FeedingStats stats = m_feedingService->statsForDate(QDate::currentDate());
    QCOMPARE(stats.completedCount, 1); // refill is not a feeding record
    QCOMPARE(stats.failedCount, 2);
    QCOMPARE(stats.totalActualG, 30.0);
}

void IntegrationTest::scheduledFeedingOncePerDay()
{
    QVERIFY(waitOnline());
    Pet pet;
    pet.name = "团子";
    pet.species = "狗";
    pet.ageYears = 3.0;
    pet.weightKg = 10.0;
    const ServiceResult petResult = m_petService->add(pet);
    QVERIFY(petResult.ok);

    FeedingPlan plan;
    plan.petId = petResult.id;
    plan.planName = "早餐";
    plan.feedTime = "09:15";
    plan.amountG = 30.0;
    plan.enabled = true;
    const ServiceResult planResult = m_feedingService->addPlan(plan);
    QVERIFY2(planResult.ok, qPrintable(planResult.error));

    const QDate today = QDate::currentDate();
    const QDateTime due(today, QTime(9, 15));
    m_feedingService->processSchedulesAt(due);
    m_feedingService->processSchedulesAt(due);
    QTRY_VERIFY_WITH_TIMEOUT(!m_feedingService->isBusy(), 2500);
    QTest::qWait(150);

    QVector<FeedingRecord> records = m_feedingService->recordsForDate(today);
    int scheduledCount = 0;
    for (const FeedingRecord &record : records) {
        if (record.triggerType == "scheduled") {
            ++scheduledCount;
            QCOMPARE(record.status, QString("completed"));
            QCOMPARE(record.actualWeightG, 30.0);
        }
    }
    QCOMPARE(scheduledCount, 1);
    QCOMPARE(m_deviceService->primaryState().feederStockG, 170.0);
    FeedingStats stats = m_feedingService->statsForDate(today);
    QCOMPARE(stats.scheduledAttempts, 1);
    QCOMPARE(stats.scheduledCompleted, 1);

    // Second plan while device offline: failed record + alarm, still at most once per day.
    FeedingPlan offlinePlan;
    offlinePlan.petId = petResult.id;
    offlinePlan.planName = "离线计划";
    offlinePlan.feedTime = "10:00";
    offlinePlan.amountG = 25.0;
    offlinePlan.enabled = true;
    QVERIFY(m_feedingService->addPlan(offlinePlan).ok);

    m_connection->setOnline(false);
    QTRY_VERIFY_WITH_TIMEOUT(!m_deviceService->isOnline(m_deviceId), 2000);
    const QDateTime offlineDue(today, QTime(10, 0));
    m_feedingService->processSchedulesAt(offlineDue);
    m_feedingService->processSchedulesAt(offlineDue);

    records = m_feedingService->recordsForDate(today);
    int offlineCount = 0;
    bool foundOfflineFailure = false;
    for (const FeedingRecord &record : records) {
        if (record.planName == "离线计划") {
            ++offlineCount;
            QCOMPARE(record.status, QString("failed"));
            QCOMPARE(record.failureCode, QString("OFFLINE"));
            foundOfflineFailure = true;
        }
    }
    QCOMPARE(offlineCount, 1);
    QVERIFY(foundOfflineFailure);
    QCOMPARE(alarmsOfType("feed_failed").size(), 1);
    QVERIFY(m_deviceService->primaryState().feederStockG == 170.0);
}

void IntegrationTest::timeoutOfflineAndReconnect()
{
    QVERIFY(waitOnline());

    // Command delayed beyond timeout: must end as timeout, not success.
    m_engine->setCommandDelayMs(900);
    SubmitOutcome outcome = m_controlService->setMode(m_deviceId, "manual");
    QVERIFY(outcome.accepted);
    CommandResult result;
    QVERIFY(waitForResult(outcome.requestId, &result, 3000));
    QVERIFY(!result.success);
    QCOMPARE(result.status, QString("timeout"));
    QCOMPARE(result.errorCode, QString("ACK_TIMEOUT"));
    const int timedOutLogId = result.controlLogId;
    m_engine->setCommandDelayMs(0);

    // Heartbeat pause => offline after heartbeat timeout; commands rejected locally.
    m_engine->setHeartbeatPaused(true);
    QTRY_VERIFY_WITH_TIMEOUT(!m_deviceService->isOnline(m_deviceId), 2500);
    QVERIFY(m_deviceService->isTransportConnected(m_deviceId));
    const int pendingBefore = m_commandManager->pendingCount();
    outcome = m_controlService->setLight(m_deviceId, true);
    QVERIFY(!outcome.accepted);
    QCOMPARE(outcome.errorCode, QString("OFFLINE"));
    QCOMPARE(m_commandManager->pendingCount(), pendingBefore);
    QCOMPARE(countActiveAlarms("device_offline"), 1);

    // Heartbeat resumes on the same connection => online again, alarm recovered.
    m_engine->setHeartbeatPaused(false);
    QTRY_VERIFY_WITH_TIMEOUT(m_deviceService->isOnline(m_deviceId), 2500);
    QCOMPARE(countActiveAlarms("device_offline"), 0);
    QVector<AlarmRecord> offlineAlarms = alarmsOfType("device_offline");
    QVERIFY(!offlineAlarms.isEmpty());
    QVERIFY(!offlineAlarms.first().recoveredAt.isEmpty());

    // A late ACK/status from the earlier delayed command must not turn the timed-out log into success.
    QTest::qWait(1000);
    bool foundControlLog = false;
    for (const ControlLogEntry &entry : m_deviceRepo->listControlLogs(100)) {
        if (entry.id == timedOutLogId) {
            foundControlLog = true;
            QCOMPARE(entry.status, QString("timeout"));
            QCOMPARE(entry.errorCode, QString("ACK_TIMEOUT"));
        }
    }
    QVERIFY(foundControlLog);

    // Disconnect with a pending command: it fails as CONNECTION_LOST, never success.
    m_engine->setCommandDelayMs(800);
    outcome = m_controlService->setMode(m_deviceId, "manual");
    QVERIFY(outcome.accepted);
    QVERIFY(m_commandManager->hasPending(outcome.requestId));
    m_connection->setOnline(false);
    QVERIFY(waitForResult(outcome.requestId, &result, 2000));
    QVERIFY(!result.success);
    QCOMPARE(result.status, QString("failed"));
    QCOMPARE(result.errorCode, QString("CONNECTION_LOST"));
    QTRY_VERIFY_WITH_TIMEOUT(!m_deviceService->isOnline(m_deviceId), 2000);
    QVERIFY(!m_deviceService->isTransportConnected(m_deviceId));

    // Reconnect: TCP client auto-connects again, new hello and heartbeat restore online.
    m_engine->setCommandDelayMs(0);
    m_connection->setOnline(true);
    QTRY_VERIFY_WITH_TIMEOUT(m_deviceService->isOnline(m_deviceId), 3500);
    QVERIFY(m_deviceService->isTransportConnected(m_deviceId));
    outcome = m_controlService->setMode(m_deviceId, "auto");
    QVERIFY2(outcome.accepted, qPrintable(outcome.errorMessage));
    QVERIFY(waitForResult(outcome.requestId, &result, 2000));
    QVERIFY2(result.success, qPrintable(result.errorMessage));
    QCOMPARE(m_deviceService->primaryState().mode, QString("auto"));
}

void IntegrationTest::malformedAndAbnormalData()
{
    QVERIFY(waitOnline());
    QTRY_VERIFY_WITH_TIMEOUT(m_envRepo->count() >= 2, 2500);

    // Malformed JSON frame is logged and does not break the session.
    m_connection->sendRawLine("{this is not valid json");
    QTRY_VERIFY_WITH_TIMEOUT(m_envRepo->count() >= 4, 2000);
    DeviceLogFilter filter;
    filter.category = "protocol";
    filter.level = "error";
    const QVector<DeviceLogEntry> protocolErrors = m_deviceRepo->listDeviceLogs(filter);
    QVERIFY(!protocolErrors.isEmpty());
    QVERIFY(protocolErrors.first().summary.contains("INVALID_JSON"));
    QVERIFY(m_deviceService->isOnline(m_deviceId));

    // Abnormal telemetry: out-of-range temperature rejected, no sample persisted, sensor alarm active.
    const int countBefore = m_envRepo->count();
    m_engine->setAbnormalTelemetry(true);
    QTRY_VERIFY_WITH_TIMEOUT(countActiveAlarms("sensor_anomaly") >= 1, 2500);
    QTest::qWait(250);
    QCOMPARE(m_envRepo->count(), countBefore);
    const QVector<EnvSample> samples = m_envRepo->queryRange(QString(), QString(), 1000);
    for (const EnvSample &sample : samples) {
        QVERIFY(sample.temperatureC >= -40.0 && sample.temperatureC <= 80.0);
        QVERIFY(sample.humidityPct <= 100.0);
    }
    const QVector<DeviceLogEntry> afterAbnormal = m_deviceRepo->listDeviceLogs(filter);
    bool foundTelemetryReject = false;
    for (const DeviceLogEntry &entry : afterAbnormal) {
        if (entry.summary.contains("INVALID_PAYLOAD") || entry.summary.contains("遥测校验失败"))
            foundTelemetryReject = true;
    }
    QVERIFY(foundTelemetryReject);

    // Recovery: valid telemetry resumes, sensor conditions recover and samples are stored again.
    m_engine->setAbnormalTelemetry(false);
    QTRY_VERIFY_WITH_TIMEOUT(m_envRepo->count() > countBefore, 2500);
    QTRY_COMPARE_WITH_TIMEOUT(countActiveAlarms("sensor_anomaly"), 0, 2500);
    QVERIFY(m_envService->hasLatest(m_deviceId));
    QVERIFY(m_deviceService->isOnline(m_deviceId));
}

void IntegrationTest::gpsDeviceIsolationPersistenceAndReconnect()
{
    QVERIFY(waitOnline());
    // Keep the GPS session alive during the main assertions; timeout is exercised explicitly later.
    m_deviceService->setHeartbeatTimeoutMs(5000);
    const QString envId = m_deviceId;
    const QString gpsId = QStringLiteral("gps-sim-001");
    const QString legacyEnvId = QStringLiteral("legacy-env-002");
    QCOMPARE(m_deviceService->primaryDeviceId(), envId);
    QTRY_VERIFY_WITH_TIMEOUT(m_envService->hasLatest(envId), 2500);

    int telemetryRejectedCount = 0;
    connect(m_deviceService.get(), &DeviceService::telemetryRejected, this,
            [&telemetryRejectedCount](const QString &, const QString &, const QString &) { ++telemetryRejectedCount; });

    auto sendFrame = [](QTcpSocket &socket, const QString &deviceId, const QString &msgType, qint64 seq,
                        const QJsonObject &payload, const QString &source) {
        QJsonObject root;
        root.insert(QStringLiteral("protocol"), protocolVersion());
        root.insert(QStringLiteral("device_id"), deviceId);
        root.insert(QStringLiteral("msg_type"), msgType);
        root.insert(QStringLiteral("seq"), seq);
        root.insert(QStringLiteral("timestamp"), QStringLiteral("2026-12-27T08:00:00.000Z"));
        root.insert(QStringLiteral("source"), source);
        root.insert(QStringLiteral("payload"), payload);
        QByteArray line = QJsonDocument(root).toJson(QJsonDocument::Compact);
        line.append('\n');
        const bool ok = socket.write(line) == line.size();
        socket.flush();
        return ok;
    };
    auto validGpsPayload = [](double latitude, double longitude) {
        QJsonObject payload;
        payload.insert(QStringLiteral("valid"), true);
        payload.insert(QStringLiteral("status"), QStringLiteral("fixed"));
        payload.insert(QStringLiteral("latitude"), latitude);
        payload.insert(QStringLiteral("longitude"), longitude);
        return payload;
    };
    auto invalidGpsPayload = [](const QString &status) {
        QJsonObject payload;
        payload.insert(QStringLiteral("valid"), false);
        payload.insert(QStringLiteral("status"), status);
        return payload;
    };
    DeviceSnapshot placeholderSnapshot;
    placeholderSnapshot.mode = QStringLiteral("manual");
    placeholderSnapshot.lightOn = false;
    placeholderSnapshot.motorOn = false;
    placeholderSnapshot.hasFeeder = false;
    placeholderSnapshot.feederCapacityG = 0.0;
    placeholderSnapshot.feederStockG = 0.0;
    auto helloPayload = [&placeholderSnapshot](const QString &role, const QString &name, bool gpsCapability) {
        QJsonObject payload;
        payload.insert(QStringLiteral("device_name"), name);
        payload.insert(QStringLiteral("role"), role);
        payload.insert(QStringLiteral("model"), QStringLiteral("Stage4 GPS/Env Simulator"));
        payload.insert(QStringLiteral("firmware_version"), QStringLiteral("0.1.0-stage4-test"));
        payload.insert(QStringLiteral("heartbeat_interval_ms"), 100);
        QJsonArray capabilities;
        capabilities.append(QStringLiteral("heartbeat"));
        if (gpsCapability)
            capabilities.append(QStringLiteral("gps"));
        payload.insert(QStringLiteral("capabilities"), capabilities);
        payload.insert(QStringLiteral("state"), placeholderSnapshot.toJson());
        return payload;
    };

    DeviceLogFilter protocolFilter;
    protocolFilter.category = QStringLiteral("protocol");
    protocolFilter.level = QStringLiteral("error");

    // A legacy environment device sending a "gps" message must be rejected and must not enter GPS history.
    {
        QTcpSocket legacySocket;
        legacySocket.connectToHost(QStringLiteral("127.0.0.1"), m_server->port());
        QVERIFY(legacySocket.waitForConnected(1500));
        QVERIFY(sendFrame(legacySocket, legacyEnvId, QStringLiteral("hello"), 1,
                          helloPayload(QStringLiteral("environment_hub"), QStringLiteral("旧环境设备"), false),
                          QStringLiteral("simulation")));
        QTRY_VERIFY_WITH_TIMEOUT(m_deviceService->hasDevice(legacyEnvId)
                                     && m_deviceService->isOnline(legacyEnvId), 2000);
        const int protocolErrorsBefore = m_deviceRepo->listDeviceLogs(protocolFilter).size();
        QVERIFY(sendFrame(legacySocket, legacyEnvId, QStringLiteral("gps"), 2,
                          validGpsPayload(22.1, 114.1), QStringLiteral("simulation")));
        QTRY_VERIFY_WITH_TIMEOUT(m_deviceRepo->listDeviceLogs(protocolFilter).size() > protocolErrorsBefore, 2000);
        QVERIFY(!m_gpsService->hasDevice(legacyEnvId));
        QVERIFY(!m_gpsRepo->latestValid(legacyEnvId, nullptr));
        QCOMPARE(m_gpsRepo->count(), 0);
        QCOMPARE(m_deviceService->primaryDeviceId(), envId);
        QVERIFY(!m_envService->hasLatest(legacyEnvId));
        const QVector<DeviceLogEntry> errors = m_deviceRepo->listDeviceLogs(protocolFilter);
        bool foundRoleReject = false;
        for (const DeviceLogEntry &entry : errors) {
            if (entry.deviceId == legacyEnvId && entry.summary.contains(QStringLiteral("非 gps_tracker")))
                foundRoleReject = true;
        }
        QVERIFY(foundRoleReject);
        legacySocket.disconnectFromHost();
        if (legacySocket.state() != QAbstractSocket::UnconnectedState)
            legacySocket.waitForDisconnected(1000);
        QTest::qWait(100);
    }

    // Connect an independent simulated GPS tracker alongside the environment simulator.
    QTcpSocket gpsSocket;
    gpsSocket.connectToHost(QStringLiteral("127.0.0.1"), m_server->port());
    QVERIFY(gpsSocket.waitForConnected(1500));
    qint64 seq = 1;
    QVERIFY(sendFrame(gpsSocket, gpsId, QStringLiteral("hello"), seq,
                      helloPayload(QStringLiteral("gps_tracker"), QStringLiteral("模拟 GPS 设备"), true),
                      QStringLiteral("simulation")));
    QTRY_VERIFY_WITH_TIMEOUT(m_deviceService->hasDevice(gpsId) && m_deviceService->isOnline(gpsId), 2500);
    QTRY_VERIFY_WITH_TIMEOUT(m_gpsService->hasDevice(gpsId) && m_gpsService->state(gpsId).online, 2000);

    // Isolation: environment primary/feeder never switch to the GPS tracker.
    QCOMPARE(m_deviceService->primaryDeviceId(), envId);
    QCOMPARE(m_deviceService->primaryState().role, QStringLiteral("all_in_one"));
    QCOMPARE(m_feedingService->feederDeviceId(), envId);
    QVERIFY(m_deviceService->isGpsDevice(gpsId));
    const DeviceService::DeviceState gpsDeviceState = m_deviceService->state(gpsId);
    QCOMPARE(gpsDeviceState.role, QStringLiteral("gps_tracker"));
    QVERIFY(!gpsDeviceState.hasFeeder);
    QCOMPARE(gpsDeviceState.feederCapacityG, 0.0);
    QCOMPARE(gpsDeviceState.feederStockG, 0.0);
    QVERIFY(!m_envService->hasLatest(gpsId));
    QCOMPARE(m_gpsService->currentDeviceId(), gpsId);
    GpsDeviceState gpsState = m_gpsService->state(gpsId);
    QVERIFY(!gpsState.valid);
    QVERIFY(!gpsState.hasLastValid);

    QString commandError;
    QJsonObject commandParams;
    commandParams.insert(QStringLiteral("on"), true);
    QVERIFY(!m_deviceService->sendCommand(gpsId, QStringLiteral("req-gps-control"), QStringLiteral("set_light"),
                                          commandParams, &commandError));
    QVERIFY(commandError.contains(QStringLiteral("GPS")));

    // First valid fix: persisted and pushed to map snapshot (includes track for mapReady).
    ++seq;
    QVERIFY(sendFrame(gpsSocket, gpsId, QStringLiteral("gps"), seq,
                      validGpsPayload(22.543096, 114.057865), QStringLiteral("simulation")));
    QTRY_VERIFY_WITH_TIMEOUT(m_gpsService->state(gpsId).valid, 2000);
    gpsState = m_gpsService->state(gpsId);
    QCOMPARE(gpsState.fixStatus, QStringLiteral("fixed"));
    QVERIFY(qAbs(gpsState.latitude - 22.543096) < 1e-9);
    QVERIFY(qAbs(gpsState.longitude - 114.057865) < 1e-9);
    QVERIFY(gpsState.hasLastValid);
    QVERIFY(!gpsState.lastValidReceivedAt.isEmpty());
    QCOMPARE(gpsState.lastValidDeviceTimestamp, QStringLiteral("2026-12-27T08:00:00.000Z"));
    QCOMPARE(m_gpsRepo->count(), 1);
    QVector<GpsSample> track = m_gpsService->history(gpsId, QString(), QString(), 100);
    QCOMPARE(track.size(), 1);
    QCOMPARE(track.first().source, QStringLiteral("simulation"));
    QCOMPARE(track.first().deviceTimestamp, QStringLiteral("2026-12-27T08:00:00.000Z"));
    QJsonObject mapState = m_gpsService->mapStateMessage(gpsId, track);
    QCOMPARE(mapState.value(QStringLiteral("type")).toString(), QStringLiteral("gpsState"));
    QVERIFY(mapState.value(QStringLiteral("online")).toBool());
    QVERIFY(mapState.value(QStringLiteral("valid")).toBool());
    QVERIFY(mapState.value(QStringLiteral("latitude")).isDouble());
    QCOMPARE(mapState.value(QStringLiteral("track")).toArray().size(), 1);
    QJsonObject mapUpdate = m_gpsService->mapUpdateMessage(gpsId);
    QCOMPARE(mapUpdate.value(QStringLiteral("type")).toString(), QStringLiteral("gpsUpdate"));
    QVERIFY(mapUpdate.value(QStringLiteral("valid")).toBool());
    QVERIFY(mapUpdate.contains(QStringLiteral("latitude")));

    // Invalid fix: status changes, current coordinates are cleared, last valid/history stay intact.
    ++seq;
    QVERIFY(sendFrame(gpsSocket, gpsId, QStringLiteral("gps"), seq,
                      invalidGpsPayload(QStringLiteral("no_fix")), QStringLiteral("simulation")));
    QTRY_VERIFY_WITH_TIMEOUT(m_gpsService->state(gpsId).fixStatus == QStringLiteral("no_fix")
                                 && !m_gpsService->state(gpsId).valid, 2000);
    gpsState = m_gpsService->state(gpsId);
    QVERIFY(gpsState.valid == false);
    QCOMPARE(gpsState.latitude, 0.0);
    QCOMPARE(gpsState.longitude, 0.0);
    QVERIFY(gpsState.hasLastValid);
    QVERIFY(qAbs(gpsState.lastValidLatitude - 22.543096) < 1e-9);
    QVERIFY(qAbs(gpsState.lastValidLongitude - 114.057865) < 1e-9);
    QCOMPARE(m_gpsRepo->count(), 1);
    QCOMPARE(m_gpsService->history(gpsId, QString(), QString(), 100).size(), 1);
    mapUpdate = m_gpsService->mapUpdateMessage(gpsId);
    QVERIFY(!mapUpdate.value(QStringLiteral("valid")).toBool());
    QVERIFY(!mapUpdate.contains(QStringLiteral("latitude")));
    QVERIFY(!mapUpdate.contains(QStringLiteral("longitude")));
    QVERIFY(mapUpdate.value(QStringLiteral("has_last_valid")).toBool());
    QVERIFY(qAbs(mapUpdate.value(QStringLiteral("last_valid_latitude")).toDouble() - 22.543096) < 1e-9);

    // Duplicate seq: ignored even if the payload would be valid (no history/current change).
    QVERIFY(sendFrame(gpsSocket, gpsId, QStringLiteral("gps"), seq,
                      validGpsPayload(0.0, 0.0), QStringLiteral("simulation")));
    QTest::qWait(150);
    QCoreApplication::processEvents();
    gpsState = m_gpsService->state(gpsId);
    QVERIFY(!gpsState.valid);
    QCOMPARE(gpsState.fixStatus, QStringLiteral("no_fix"));
    QCOMPARE(m_gpsRepo->count(), 1);

    // Malformed GPS payload is rejected by codec/device layer; GPS split stays outside telemetry/alarms.
    const int protocolErrorsBeforeBadGps = m_deviceRepo->listDeviceLogs(protocolFilter).size();
    ++seq;
    QVERIFY(sendFrame(gpsSocket, gpsId, QStringLiteral("gps"), seq,
                      validGpsPayload(95.0, 114.0), QStringLiteral("simulation")));
    QTRY_VERIFY_WITH_TIMEOUT(m_deviceRepo->listDeviceLogs(protocolFilter).size() > protocolErrorsBeforeBadGps, 2000);
    gpsState = m_gpsService->state(gpsId);
    QVERIFY(!gpsState.valid);
    QCOMPARE(gpsState.fixStatus, QStringLiteral("no_fix"));
    QCOMPARE(m_gpsRepo->count(), 1);
    QVERIFY(!m_envService->hasLatest(gpsId));
    QCOMPARE(countActiveAlarms(QStringLiteral("sensor_anomaly")), 0);
    QCOMPARE(telemetryRejectedCount, 0);

    // Second valid fix arrives normally after rejected invalid/duplicate/malformed messages.
    ++seq;
    QVERIFY(sendFrame(gpsSocket, gpsId, QStringLiteral("gps"), seq,
                      validGpsPayload(22.543200, 114.058000), QStringLiteral("simulation")));
    QTRY_VERIFY_WITH_TIMEOUT(qAbs(m_gpsService->state(gpsId).lastValidLatitude - 22.543200) < 1e-9, 2000);
    gpsState = m_gpsService->state(gpsId);
    QVERIFY(gpsState.valid);
    QCOMPARE(gpsState.fixStatus, QStringLiteral("fixed"));
    QCOMPARE(m_gpsRepo->count(), 2);
    track = m_gpsService->history(gpsId, QString(), QString(), 100);
    QCOMPARE(track.size(), 2);
    QVERIFY(track.first().receivedAt <= track.last().receivedAt);
    QCOMPARE(track.last().source, QStringLiteral("simulation"));

    // TCP disconnect: GPS marked offline, last valid preserved as history only.
    const QString preservedReceivedAt = gpsState.lastValidReceivedAt;
    gpsSocket.disconnectFromHost();
    if (gpsSocket.state() != QAbstractSocket::UnconnectedState)
        QVERIFY(gpsSocket.waitForDisconnected(1500));
    QTRY_VERIFY_WITH_TIMEOUT(m_deviceService->hasDevice(gpsId) && !m_deviceService->isOnline(gpsId), 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!m_gpsService->state(gpsId).online, 2000);
    QTRY_VERIFY_WITH_TIMEOUT(!m_deviceService->isTransportConnected(gpsId), 2000);
    gpsState = m_gpsService->state(gpsId);
    QVERIFY(!gpsState.valid);
    QVERIFY(gpsState.hasLastValid);
    QVERIFY(qAbs(gpsState.lastValidLatitude - 22.543200) < 1e-9);
    QCOMPARE(gpsState.lastValidReceivedAt, preservedReceivedAt);
    QCOMPARE(m_gpsRepo->count(), 2);
    mapUpdate = m_gpsService->mapUpdateMessage(gpsId);
    QVERIFY(!mapUpdate.value(QStringLiteral("online")).toBool());
    QVERIFY(!mapUpdate.value(QStringLiteral("valid")).toBool());
    QVERIFY(!mapUpdate.contains(QStringLiteral("latitude")));
    QVERIFY(mapUpdate.value(QStringLiteral("has_last_valid")).toBool());
    QCOMPARE(m_deviceService->primaryDeviceId(), envId);
    QCOMPARE(m_feedingService->feederDeviceId(), envId);

    // Reconnect with a fresh TCP session: seq resets, old position is not valid until a new gps message.
    gpsSocket.connectToHost(QStringLiteral("127.0.0.1"), m_server->port());
    QVERIFY(gpsSocket.waitForConnected(1500));
    seq = 1;
    QVERIFY(sendFrame(gpsSocket, gpsId, QStringLiteral("hello"), seq,
                      helloPayload(QStringLiteral("gps_tracker"), QStringLiteral("模拟 GPS 设备"), true),
                      QStringLiteral("simulation")));
    QTRY_VERIFY_WITH_TIMEOUT(m_deviceService->isOnline(gpsId) && m_gpsService->state(gpsId).online, 2500);
    gpsState = m_gpsService->state(gpsId);
    QVERIFY(!gpsState.valid);
    QCOMPARE(gpsState.fixStatus, QStringLiteral("searching"));
    QVERIFY(gpsState.hasLastValid);
    QVERIFY(qAbs(gpsState.lastValidLatitude - 22.543200) < 1e-9);
    QCOMPARE(m_gpsRepo->count(), 2);

    ++seq;
    QVERIFY(sendFrame(gpsSocket, gpsId, QStringLiteral("gps"), seq,
                      validGpsPayload(22.544000, 114.059000), QStringLiteral("simulation")));
    QTRY_VERIFY_WITH_TIMEOUT(qAbs(m_gpsService->state(gpsId).lastValidLatitude - 22.544000) < 1e-9, 2000);
    QVERIFY(m_gpsService->state(gpsId).valid);
    QCOMPARE(m_gpsRepo->count(), 3);

    // Heartbeat timeout offline: stale realtime coordinates are cleared, history remains available.
    m_deviceService->setHeartbeatTimeoutMs(300);
    QTRY_VERIFY_WITH_TIMEOUT(!m_deviceService->isOnline(gpsId), 2500);
    QTRY_VERIFY_WITH_TIMEOUT(!m_gpsService->state(gpsId).online, 2000);
    QVERIFY(m_deviceService->isTransportConnected(gpsId));
    gpsState = m_gpsService->state(gpsId);
    QVERIFY(!gpsState.valid);
    QVERIFY(gpsState.hasLastValid);
    QVERIFY(qAbs(gpsState.lastValidLatitude - 22.544000) < 1e-9);
    QCOMPARE(m_gpsRepo->count(), 3);

    // While heartbeat-timed-out (transport still connected), a valid gps frame is stored as
    // history but must not become a realtime valid coordinate until the device is online again.
    ++seq;
    QVERIFY(sendFrame(gpsSocket, gpsId, QStringLiteral("gps"), seq,
                      validGpsPayload(22.545000, 114.060000), QStringLiteral("simulation")));
    QTRY_VERIFY_WITH_TIMEOUT(m_gpsRepo->count() == 4, 2000);
    gpsState = m_gpsService->state(gpsId);
    QVERIFY(!gpsState.online);
    QVERIFY(!gpsState.valid);
    QCOMPARE(gpsState.latitude, 0.0);
    QCOMPARE(gpsState.longitude, 0.0);
    QVERIFY(gpsState.hasLastValid);
    QVERIFY(qAbs(gpsState.lastValidLatitude - 22.545000) < 1e-9);
    mapUpdate = m_gpsService->mapUpdateMessage(gpsId);
    QVERIFY(!mapUpdate.value(QStringLiteral("online")).toBool());
    QVERIFY(!mapUpdate.value(QStringLiteral("valid")).toBool());
    QVERIFY(!mapUpdate.contains(QStringLiteral("latitude")));
    m_deviceService->setHeartbeatTimeoutMs(5000);

    // Same connection recovers on heartbeat, but requires a fresh gps message for a valid realtime fix.
    ++seq;
    QVERIFY(sendFrame(gpsSocket, gpsId, QStringLiteral("heartbeat"), seq, QJsonObject(), QStringLiteral("simulation")));
    QTRY_VERIFY_WITH_TIMEOUT(m_deviceService->isOnline(gpsId) && m_gpsService->state(gpsId).online, 2000);
    gpsState = m_gpsService->state(gpsId);
    QVERIFY(!gpsState.valid);
    QVERIFY(gpsState.hasLastValid);
    ++seq;
    QVERIFY(sendFrame(gpsSocket, gpsId, QStringLiteral("gps"), seq,
                      validGpsPayload(22.544100, 114.059100), QStringLiteral("simulation")));
    QTRY_VERIFY_WITH_TIMEOUT(qAbs(m_gpsService->state(gpsId).lastValidLatitude - 22.544100) < 1e-9, 2000);
    QVERIFY(m_gpsService->state(gpsId).valid);
    QCOMPARE(m_gpsRepo->count(), 5);

    // Restart-style reload restores latest valid from SQLite without treating it as a live new sample.
    GpsService restoredService(m_gpsRepo.get(), m_deviceService.get());
    restoredService.reload();
    QVERIFY(restoredService.hasDevice(gpsId));
    const GpsDeviceState restored = restoredService.state(gpsId);
    QVERIFY(restored.hasLastValid);
    QVERIFY(qAbs(restored.lastValidLatitude - 22.544100) < 1e-9);
    QVERIFY(qAbs(restored.lastValidLongitude - 114.059100) < 1e-9);

    // Persisted reload selects the environment device as primary and keeps GPS feeder-free.
    {
        // Remove the temporary legacy socket device so this assertion covers environment + GPS only.
        QSqlQuery cleanup(m_db->database());
        QVERIFY(cleanup.exec(QStringLiteral("DELETE FROM device_state WHERE device_id = 'legacy-env-002'")));
    }
    DeviceService restoredDevices(m_server.get(), m_deviceRepo.get());
    restoredDevices.loadPersistedDevices();
    QVERIFY(restoredDevices.hasDevice(envId));
    QVERIFY(restoredDevices.hasDevice(gpsId));
    QCOMPARE(restoredDevices.primaryDeviceId(), envId);
    QVERIFY(restoredDevices.isGpsDevice(gpsId));
    QVERIFY(!restoredDevices.state(gpsId).hasFeeder);

    QCOMPARE(m_deviceService->primaryDeviceId(), envId);
    QCOMPARE(m_feedingService->feederDeviceId(), envId);
    QVERIFY(m_envService->hasLatest(envId));
    QCOMPARE(telemetryRejectedCount, 0);
    // GPS disconnect/timeout must not create environment alarm records.
    const QVector<AlarmRecord> offlineAlarms = alarmsOfType(QStringLiteral("device_offline"));
    for (const AlarmRecord &alarm : offlineAlarms)
        QVERIFY(alarm.deviceId != gpsId);

    gpsSocket.disconnectFromHost();
    QTest::qWait(100);
}

void IntegrationTest::gpsSimulatorEndToEndWithEnvironment()
{
    auto waitFor = [](const std::function<bool()> &predicate, int timeoutMs = 3000) {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < timeoutMs) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            if (predicate())
                return true;
            QTest::qWait(10);
        }
        return predicate();
    };

    QVERIFY(waitOnline());
    QTRY_VERIFY_WITH_TIMEOUT(m_envService->hasLatest(m_deviceId), 2500);
    const QString envId = m_deviceId;
    const QString gpsId = QStringLiteral("sim-gps-e2e-001");
    QCOMPARE(m_deviceService->primaryDeviceId(), envId);
    QVERIFY(m_deviceService->state(envId).hasFeeder);

    // Real GPS simulator process/engine implementation sending through TCP alongside environment simulator.
    SimulatorConfig gpsConfig;
    gpsConfig.deviceId = gpsId;
    gpsConfig.deviceName = QStringLiteral("模拟 GPS 宠物项圈");
    gpsConfig.role = QStringLiteral("gps_tracker");
    gpsConfig.model = QStringLiteral("Virtual GPS Tracker (Stage 5 E2E)");
    gpsConfig.firmwareVersion = QStringLiteral("0.1.0-sim-gps");
    gpsConfig.source = QStringLiteral("simulation");
    gpsConfig.heartbeatIntervalMs = 80;
    gpsConfig.gpsIntervalMs = 10000; // manual sends make the E2E assertions deterministic
    gpsConfig.gpsStatus = QStringLiteral("fixed");
    gpsConfig.gpsLatitude = 22.543096;
    gpsConfig.gpsLongitude = 114.057865;
    gpsConfig.gpsAutoUpdate = false;
    gpsConfig.persistState = false;
    SimulatorEngine gpsEngine(gpsConfig);
    SimulatorConnection gpsConnection(&gpsEngine);
    gpsConnection.setEndpoint(QStringLiteral("127.0.0.1"), m_server->port());
    gpsConnection.setOnline(true);
    QVERIFY2(waitFor([&]() { return gpsConnection.isConnected() && m_deviceService->hasDevice(gpsId); }, 3500),
             "GPS simulator did not connect/handshake");
    QVERIFY2(waitFor([&]() {
                 return m_deviceService->isOnline(gpsId) && m_gpsService->hasDevice(gpsId)
                     && m_gpsService->state(gpsId).online;
             }, 3000), "GPS simulator was not online in Qt");

    // Simulator-originated data must be marked simulation and isolated from environment/feeder paths.
    QCOMPARE(m_deviceService->state(gpsId).role, QStringLiteral("gps_tracker"));
    QCOMPARE(m_deviceService->state(gpsId).source, QStringLiteral("simulation"));
    QCOMPARE(m_gpsService->state(gpsId).source, QStringLiteral("simulation"));
    QVERIFY(!m_deviceService->state(gpsId).hasFeeder);
    QCOMPARE(m_deviceService->primaryDeviceId(), envId);
    QCOMPARE(m_feedingService->feederDeviceId(), envId);
    QVERIFY(!m_envService->hasLatest(gpsId));

    // 1) Valid fix + continuous position updates from simulator -> TCP -> Qt -> SQLite -> map payload.
    QVERIFY2(waitFor([&]() { return m_gpsService->state(gpsId).valid && m_gpsRepo->count() >= 1; }),
             "initial valid GPS sample was not persisted");
    int expectedSamples = m_gpsRepo->count();
    QVERIFY(qAbs(m_gpsService->state(gpsId).lastValidLatitude - 22.543096) < 1e-9);
    QVERIFY(qAbs(m_gpsService->state(gpsId).lastValidLongitude - 114.057865) < 1e-9);

    const QVector<QPair<double, double>> positions = {
        { 22.543180, 114.057920 },
        { 22.543260, 114.058010 },
        { 22.543330, 114.058090 }
    };
    for (const auto &point : positions) {
        gpsEngine.setGpsPosition(point.first, point.second);
        gpsEngine.sendGpsNow();
        ++expectedSamples;
        QVERIFY2(waitFor([&]() {
                     const GpsDeviceState state = m_gpsService->state(gpsId);
                     return m_gpsRepo->count() >= expectedSamples && state.valid
                         && qAbs(state.lastValidLatitude - point.first) < 1e-9
                         && qAbs(state.lastValidLongitude - point.second) < 1e-9;
                 }), "continuous GPS position update not received");
    }
    const GpsDeviceState validState = m_gpsService->state(gpsId);
    QCOMPARE(validState.fixStatus, QStringLiteral("fixed"));
    QVERIFY(validState.valid);
    QCOMPARE(validState.source, QStringLiteral("simulation"));
    QCOMPARE(m_gpsRepo->count(), expectedSamples);

    QVector<GpsSample> track = m_gpsService->history(gpsId, QString(), QString(), 5000);
    QCOMPARE(track.size(), expectedSamples);
    for (int i = 0; i < track.size(); ++i) {
        QCOMPARE(track.at(i).deviceId, gpsId);
        QCOMPARE(track.at(i).source, QStringLiteral("simulation"));
        QVERIFY(track.at(i).valid);
        if (i > 0)
            QVERIFY(track.at(i - 1).receivedAt <= track.at(i).receivedAt);
    }
    QVERIFY(qAbs(track.last().latitude - 22.543330) < 1e-9);
    QVERIFY(qAbs(track.last().longitude - 114.058090) < 1e-9);
    const QVector<GpsSample> rangeTrack = m_gpsService->history(gpsId, track.first().receivedAt,
                                                                track.last().receivedAt, 5000);
    QCOMPARE(rangeTrack.size(), track.size());

    QJsonObject mapState = m_gpsService->mapStateMessage(gpsId, track);
    QCOMPARE(mapState.value(QStringLiteral("type")).toString(), QStringLiteral("gpsState"));
    QVERIFY(mapState.value(QStringLiteral("online")).toBool());
    QVERIFY(mapState.value(QStringLiteral("valid")).toBool());
    QCOMPARE(mapState.value(QStringLiteral("source")).toString(), QStringLiteral("simulation"));
    QVERIFY(qAbs(mapState.value(QStringLiteral("latitude")).toDouble() - 22.543330) < 1e-9);
    QCOMPARE(mapState.value(QStringLiteral("track")).toArray().size(), track.size());
    QJsonObject mapUpdate = m_gpsService->mapUpdateMessage(gpsId);
    QCOMPARE(mapUpdate.value(QStringLiteral("type")).toString(), QStringLiteral("gpsUpdate"));
    QVERIFY(mapUpdate.value(QStringLiteral("valid")).toBool());
    const QJsonObject trackMessage = m_gpsService->mapTrackMessage(gpsId, track);
    QCOMPARE(trackMessage.value(QStringLiteral("type")).toString(), QStringLiteral("track"));
    QCOMPARE(trackMessage.value(QStringLiteral("track")).toArray().size(), track.size());

    // 2) Concurrent environment telemetry, control and feeding remain functional while GPS updates.
    const int envCountBeforeConcurrent = m_envRepo->count();
    SubmitOutcome outcome = m_controlService->setMode(envId, QStringLiteral("manual"));
    QVERIFY2(outcome.accepted, qPrintable(outcome.errorMessage));
    CommandResult commandResult;
    QVERIFY(waitForResult(outcome.requestId, &commandResult, 2500));
    QVERIFY2(commandResult.success, qPrintable(commandResult.errorMessage));
    QCOMPARE(m_deviceService->primaryState().mode, QStringLiteral("manual"));

    outcome = m_controlService->setLight(envId, true);
    QVERIFY2(outcome.accepted, qPrintable(outcome.errorMessage));
    QVERIFY(waitForResult(outcome.requestId, &commandResult, 2500));
    QVERIFY2(commandResult.success, qPrintable(commandResult.errorMessage));
    QVERIFY(m_deviceService->primaryState().lightOn);

    Pet pet;
    pet.name = QStringLiteral("并发测试宠物");
    pet.species = QStringLiteral("猫");
    pet.ageYears = 2.0;
    pet.weightKg = 4.0;
    const ServiceResult petResult = m_petService->add(pet);
    QVERIFY2(petResult.ok, qPrintable(petResult.error));
    const double stockBeforeFeed = m_deviceService->primaryState().feederStockG;
    outcome = m_feedingService->manualFeed(petResult.id, 20.0);
    QVERIFY2(outcome.accepted, qPrintable(outcome.errorMessage));
    QVERIFY(waitForResult(outcome.requestId, &commandResult, 3000));
    QVERIFY2(commandResult.success, qPrintable(commandResult.errorMessage));
    QVERIFY(qAbs(m_deviceService->primaryState().feederStockG - (stockBeforeFeed - 20.0)) < 1e-6);
    QVERIFY(waitFor([&]() { return m_envRepo->count() > envCountBeforeConcurrent; }));
    QVERIFY(m_envService->isFresh(envId));
    QVERIFY(m_gpsService->state(gpsId).valid);
    QCOMPARE(m_gpsRepo->count(), expectedSamples);
    QCOMPARE(m_deviceService->primaryDeviceId(), envId);
    QCOMPARE(m_feedingService->feederDeviceId(), envId);
    for (const EnvSample &sample : m_envRepo->queryRange(QString(), QString(), 5000)) {
        QVERIFY(sample.deviceId != gpsId);
    }

    // 3) Invalid simulator statuses do not overwrite last valid coordinates or insert history.
    const int sampleCountBeforeInvalid = m_gpsRepo->count();
    const double preservedLat = m_gpsService->state(gpsId).lastValidLatitude;
    const double preservedLon = m_gpsService->state(gpsId).lastValidLongitude;
    const QString preservedReceivedAt = m_gpsService->state(gpsId).lastValidReceivedAt;
    for (const QString &status : { QStringLiteral("searching"), QStringLiteral("no_fix"),
                                   QStringLiteral("unavailable") }) {
        gpsEngine.setGpsFixStatus(status);
        gpsEngine.sendGpsNow();
        QVERIFY2(waitFor([&]() {
                     const GpsDeviceState state = m_gpsService->state(gpsId);
                     return state.online && state.fixStatus == status && !state.valid;
                 }), qPrintable(QStringLiteral("status not applied: %1").arg(status)));
        const GpsDeviceState state = m_gpsService->state(gpsId);
        QVERIFY(state.hasLastValid);
        QVERIFY(qAbs(state.lastValidLatitude - preservedLat) < 1e-9);
        QVERIFY(qAbs(state.lastValidLongitude - preservedLon) < 1e-9);
        QCOMPARE(state.lastValidReceivedAt, preservedReceivedAt);
        QCOMPARE(m_gpsRepo->count(), sampleCountBeforeInvalid);
        const QJsonObject update = m_gpsService->mapUpdateMessage(gpsId);
        QCOMPARE(update.value(QStringLiteral("fix_status")).toString(), status);
        QVERIFY(!update.value(QStringLiteral("valid")).toBool());
        QVERIFY(!update.contains(QStringLiteral("latitude")));
        QVERIFY(!update.contains(QStringLiteral("longitude")));
        QVERIFY(update.value(QStringLiteral("has_last_valid")).toBool());
    }

    // "Driver init failure/no-fix" analog: GPS unavailable must not affect environment/control/feeding.
    const int envCountBeforeUnavailable = m_envRepo->count();
    outcome = m_controlService->setLight(envId, false);
    QVERIFY2(outcome.accepted, qPrintable(outcome.errorMessage));
    QVERIFY(waitForResult(outcome.requestId, &commandResult, 2500));
    QVERIFY2(commandResult.success, qPrintable(commandResult.errorMessage));
    QVERIFY(!m_deviceService->primaryState().lightOn);
    const double stockBeforeUnavailableFeed = m_deviceService->primaryState().feederStockG;
    outcome = m_feedingService->manualFeed(petResult.id, 10.0);
    QVERIFY2(outcome.accepted, qPrintable(outcome.errorMessage));
    QVERIFY(waitForResult(outcome.requestId, &commandResult, 3000));
    QVERIFY2(commandResult.success, qPrintable(commandResult.errorMessage));
    QVERIFY(qAbs(m_deviceService->primaryState().feederStockG - (stockBeforeUnavailableFeed - 10.0)) < 1e-6);
    QVERIFY(waitFor([&]() { return m_envRepo->count() > envCountBeforeUnavailable; }));
    QVERIFY(m_envService->isFresh(envId));
    QVERIFY(m_deviceService->isOnline(envId));
    QCOMPARE(m_gpsService->state(gpsId).fixStatus, QStringLiteral("unavailable"));
    QCOMPARE(m_gpsRepo->count(), sampleCountBeforeInvalid);

    // 4) Boundary coordinates and (0,0) are accepted through the real simulator/TCP/database chain.
    gpsEngine.setGpsFixStatus(QStringLiteral("fixed"));
    const QVector<QPair<double, double>> boundaryPoints = {
        { 0.0, 0.0 }, { 90.0, 180.0 }, { -90.0, -180.0 }
    };
    for (const auto &point : boundaryPoints) {
        const int previousCount = m_gpsRepo->count();
        gpsEngine.setGpsPosition(point.first, point.second);
        gpsEngine.sendGpsNow();
        QVERIFY2(waitFor([&]() {
                     const GpsDeviceState state = m_gpsService->state(gpsId);
                     return m_gpsRepo->count() == previousCount + 1 && state.valid
                         && qAbs(state.lastValidLatitude - point.first) < 1e-9
                         && qAbs(state.lastValidLongitude - point.second) < 1e-9;
                 }), "boundary GPS coordinate was not accepted through simulator/TCP");
        GpsSample latest;
        QVERIFY(m_gpsRepo->latestValid(gpsId, &latest));
        QCOMPARE(latest.source, QStringLiteral("simulation"));
        QCOMPARE(latest.latitude, point.first);
        QCOMPARE(latest.longitude, point.second);
    }
    const int validCountAfterBoundaries = m_gpsRepo->count();

    // Finite out-of-range coordinate injected by simulator is rejected by Qt validation, no state/history change.
    DeviceLogFilter protocolErrorFilter;
    protocolErrorFilter.category = QStringLiteral("protocol");
    protocolErrorFilter.level = QStringLiteral("error");
    const int protocolErrorsBeforeRange = m_deviceRepo->listDeviceLogs(protocolErrorFilter).size();
    gpsEngine.setGpsPosition(95.0, 114.0);
    gpsEngine.sendGpsNow();
    QVERIFY2(waitFor([&]() {
                 return m_deviceRepo->listDeviceLogs(protocolErrorFilter).size() > protocolErrorsBeforeRange;
             }), "out-of-range GPS payload was not rejected/logged");
    QCOMPARE(m_gpsRepo->count(), validCountAfterBoundaries);
    QVERIFY(m_gpsService->state(gpsId).valid);
    QVERIFY(qAbs(m_gpsService->state(gpsId).lastValidLatitude - (-90.0)) < 1e-9);
    QVERIFY(qAbs(m_gpsService->state(gpsId).lastValidLongitude - (-180.0)) < 1e-9);

    // 5) Missing fields / wrong types / illegal JSON / NaN+Infinity raw tokens over TCP: reject safely.
    {
        QTcpSocket badSocket;
        badSocket.connectToHost(QStringLiteral("127.0.0.1"), m_server->port());
        QVERIFY(badSocket.waitForConnected(1500));
        QList<QByteArray> badFrames;
        badFrames << QByteArrayLiteral("{this is not valid json");
        badFrames << QByteArrayLiteral(
            "{\"protocol\":\"smartpet/1.0\",\"device_id\":\"sim-gps-e2e-001\",\"msg_type\":\"gps\","
            "\"seq\":1,\"timestamp\":\"2026-12-27T08:00:00.000Z\",\"source\":\"simulation\","
            "\"payload\":{\"valid\":true,\"latitude\":22.5,\"longitude\":114.0}}");
        badFrames << QByteArrayLiteral(
            "{\"protocol\":\"smartpet/1.0\",\"device_id\":\"sim-gps-e2e-001\",\"msg_type\":\"gps\","
            "\"seq\":1,\"timestamp\":\"2026-12-27T08:00:00.000Z\",\"source\":\"simulation\","
            "\"payload\":{\"valid\":true,\"status\":\"fixed\",\"latitude\":\"22.5\",\"longitude\":114.0}}");
        badFrames << QByteArrayLiteral(
            "{\"protocol\":\"smartpet/1.0\",\"device_id\":\"sim-gps-e2e-001\",\"msg_type\":\"gps\","
            "\"seq\":1,\"timestamp\":\"2026-12-27T08:00:00.000Z\",\"source\":\"simulation\","
            "\"payload\":{\"valid\":true,\"status\":\"fixed\",\"latitude\":91.0,\"longitude\":114.0}}");
        badFrames << QByteArrayLiteral(
            "{\"protocol\":\"smartpet/1.0\",\"device_id\":\"sim-gps-e2e-001\",\"msg_type\":\"gps\","
            "\"seq\":1,\"timestamp\":\"2026-12-27T08:00:00.000Z\",\"source\":\"simulation\","
            "\"payload\":{\"valid\":true,\"status\":\"fixed\",\"latitude\":NaN,\"longitude\":114.0}}");
        badFrames << QByteArrayLiteral(
            "{\"protocol\":\"smartpet/1.0\",\"device_id\":\"sim-gps-e2e-001\",\"msg_type\":\"gps\","
            "\"seq\":1,\"timestamp\":\"2026-12-27T08:00:00.000Z\",\"source\":\"simulation\","
            "\"payload\":{\"valid\":true,\"status\":\"fixed\",\"latitude\":22.5,\"longitude\":Infinity}}");
        const int errorsBeforeRaw = m_deviceRepo->listDeviceLogs(protocolErrorFilter).size();
        for (const QByteArray &frame : badFrames) {
            QByteArray line = frame;
            line.append('\n');
            QCOMPARE(badSocket.write(line), line.size());
        }
        badSocket.flush();
        QVERIFY2(waitFor([&]() {
                     return m_deviceRepo->listDeviceLogs(protocolErrorFilter).size() >= errorsBeforeRaw + badFrames.size();
                 }, 3000), "malformed GPS TCP frames were not all rejected/logged");
        badSocket.disconnectFromHost();
        if (badSocket.state() != QAbstractSocket::UnconnectedState)
            badSocket.waitForDisconnected(1000);
    }
    QCOMPARE(m_gpsRepo->count(), validCountAfterBoundaries);
    QVERIFY(m_gpsService->state(gpsId).valid);
    QVERIFY(qAbs(m_gpsService->state(gpsId).lastValidLatitude - (-90.0)) < 1e-9);
    QVERIFY(m_deviceService->isOnline(envId));
    QVERIFY(m_envService->hasLatest(envId));

    // 6) GPS TCP disconnect/reconnect: offline keeps history; reconnect reports new valid position.
    const double lastBoundaryLat = m_gpsService->state(gpsId).lastValidLatitude;
    const double lastBoundaryLon = m_gpsService->state(gpsId).lastValidLongitude;
    gpsConnection.setOnline(false);
    QVERIFY2(waitFor([&]() {
                 return m_deviceService->hasDevice(gpsId) && !m_deviceService->isOnline(gpsId)
                     && !m_gpsService->state(gpsId).online && !m_gpsService->state(gpsId).valid;
             }, 3000), "GPS simulator offline not reflected in Qt");
    QVERIFY(m_gpsService->state(gpsId).hasLastValid);
    QVERIFY(qAbs(m_gpsService->state(gpsId).lastValidLatitude - lastBoundaryLat) < 1e-9);
    QVERIFY(qAbs(m_gpsService->state(gpsId).lastValidLongitude - lastBoundaryLon) < 1e-9);
    QCOMPARE(m_gpsRepo->count(), validCountAfterBoundaries);
    mapUpdate = m_gpsService->mapUpdateMessage(gpsId);
    QVERIFY(!mapUpdate.value(QStringLiteral("online")).toBool());
    QVERIFY(!mapUpdate.value(QStringLiteral("valid")).toBool());
    QVERIFY(!mapUpdate.contains(QStringLiteral("latitude")));
    QVERIFY(mapUpdate.value(QStringLiteral("has_last_valid")).toBool());
    QCOMPARE(m_deviceService->primaryDeviceId(), envId);
    QCOMPARE(m_feedingService->feederDeviceId(), envId);
    const int envCountWhileGpsOffline = m_envRepo->count();
    QVERIFY(waitFor([&]() { return m_envRepo->count() > envCountWhileGpsOffline; }));
    QVERIFY(m_envService->isFresh(envId));

    gpsEngine.setGpsFixStatus(QStringLiteral("fixed"));
    gpsEngine.setGpsPosition(22.551234, 114.061234);
    gpsConnection.setOnline(true);
    QVERIFY2(waitFor([&]() {
                 return gpsConnection.isConnected() && m_deviceService->isOnline(gpsId)
                     && m_gpsService->state(gpsId).online && m_gpsService->state(gpsId).valid
                     && qAbs(m_gpsService->state(gpsId).lastValidLatitude - 22.551234) < 1e-9
                     && qAbs(m_gpsService->state(gpsId).lastValidLongitude - 114.061234) < 1e-9;
             }, 3500), "GPS simulator did not recover after reconnect");
    QVERIFY(m_gpsRepo->count() > validCountAfterBoundaries);
    GpsSample reconnectLatest;
    QVERIFY(m_gpsRepo->latestValid(gpsId, &reconnectLatest));
    QCOMPARE(reconnectLatest.source, QStringLiteral("simulation"));
    QVERIFY(qAbs(reconnectLatest.latitude - 22.551234) < 1e-9);
    QVERIFY(qAbs(reconnectLatest.longitude - 114.061234) < 1e-9);
    track = m_gpsService->history(gpsId, QString(), QString(), 5000);
    QCOMPARE(track.last().source, QStringLiteral("simulation"));
    QVERIFY(track.last().receivedAt >= track.first().receivedAt);
    QCOMPARE(m_deviceService->primaryDeviceId(), envId);
    QCOMPARE(m_feedingService->feederDeviceId(), envId);
    QVERIFY(m_deviceService->isOnline(envId));
    QVERIFY(m_envService->hasLatest(envId));
    QCOMPARE(m_deviceService->state(gpsId).source, QStringLiteral("simulation"));

    gpsConnection.setOnline(false);
    QTest::qWait(100);
}

void IntegrationTest::gpsUnsynchronizedColdStartThenSync()
{
    auto waitFor = [](const std::function<bool()> &predicate, int timeoutMs = 2500) {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < timeoutMs) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            if (predicate())
                return true;
            QTest::qWait(10);
        }
        return predicate();
    };

    QVERIFY(waitOnline());
    m_deviceService->setHeartbeatTimeoutMs(5000);
    const QString gpsId = QStringLiteral("gps-cold-start-001");
    const QString envId = m_deviceId;

    QTcpSocket gpsSocket;
    gpsSocket.connectToHost(QStringLiteral("127.0.0.1"), m_server->port());
    QVERIFY(gpsSocket.waitForConnected(1500));

    // Envelope helper: timestamp + time_synced. Use QJsonValue() for explicit JSON null.
    auto sendMessage = [&gpsSocket, &gpsId](const QString &msgType, qint64 seq, const QString &timestamp,
                                            bool timeSynced, const QJsonObject &payload) -> bool {
        QJsonObject root;
        root.insert(QStringLiteral("protocol"), protocolVersion());
        root.insert(QStringLiteral("device_id"), gpsId);
        root.insert(QStringLiteral("msg_type"), msgType);
        root.insert(QStringLiteral("seq"), seq);
        if (timestamp.isEmpty())
            root.insert(QStringLiteral("timestamp"), QJsonValue());
        else
            root.insert(QStringLiteral("timestamp"), timestamp);
        root.insert(QStringLiteral("time_synced"), timeSynced);
        root.insert(QStringLiteral("source"), QStringLiteral("hardware"));
        root.insert(QStringLiteral("payload"), payload);
        QByteArray line = QJsonDocument(root).toJson(QJsonDocument::Compact);
        line.append('\n');
        const bool ok = gpsSocket.write(line) == line.size();
        gpsSocket.flush();
        return ok;
    };

    DeviceSnapshot placeholder;
    QJsonObject helloPayload;
    helloPayload.insert(QStringLiteral("device_name"), QStringLiteral("Cold Start GPS"));
    helloPayload.insert(QStringLiteral("role"), QStringLiteral("gps_tracker"));
    helloPayload.insert(QStringLiteral("model"), QStringLiteral("BearPi-HM Nano 2 + E53-ST1 (L80-R)"));
    helloPayload.insert(QStringLiteral("firmware_version"), QStringLiteral("0.1.0-gps-test"));
    helloPayload.insert(QStringLiteral("heartbeat_interval_ms"), 2000);
    helloPayload.insert(QStringLiteral("capabilities"), QJsonArray{QStringLiteral("heartbeat"), QStringLiteral("gps")});
    helloPayload.insert(QStringLiteral("state"), placeholder.toJson());

    // 1) Unsynchronized GPS hello is accepted, device registers, no fake UTC timestamp is required.
    QVERIFY(sendMessage(QStringLiteral("hello"), 1, QString(), false, helloPayload));
    QVERIFY2(waitFor([&]() {
                 return m_deviceService->hasDevice(gpsId) && m_deviceService->isOnline(gpsId)
                     && m_gpsService->hasDevice(gpsId) && m_gpsService->state(gpsId).online;
             }), "unsynchronized GPS hello was not accepted");
    QCOMPARE(m_deviceService->primaryDeviceId(), envId);
    QVERIFY(!m_deviceService->state(gpsId).hasFeeder);
    QCOMPARE(m_deviceService->state(gpsId).source, QStringLiteral("hardware"));
    GpsDeviceState gpsState = m_gpsService->state(gpsId);
    QCOMPARE(gpsState.source, QStringLiteral("hardware"));
    QVERIFY(!gpsState.valid);
    QVERIFY(!gpsState.hasLastValid);
    QCOMPARE(m_gpsRepo->count(), 0);

    DeviceLogFilter protocolErrorFilter;
    protocolErrorFilter.category = QStringLiteral("protocol");
    protocolErrorFilter.level = QStringLiteral("error");
    const int protocolErrorsAfterHello = m_deviceRepo->listDeviceLogs(protocolErrorFilter).size();

    // 2) Unsynchronized heartbeat and searching gps are accepted for the registered GPS session.
    QJsonObject heartbeatPayload;
    heartbeatPayload.insert(QStringLiteral("uptime_ms"), 1234);
    QVERIFY(sendMessage(QStringLiteral("heartbeat"), 2, QString(), false, heartbeatPayload));
    QJsonObject searchingPayload;
    searchingPayload.insert(QStringLiteral("valid"), false);
    searchingPayload.insert(QStringLiteral("status"), QStringLiteral("searching"));
    QVERIFY(sendMessage(QStringLiteral("gps"), 3, QString(), false, searchingPayload));
    QVERIFY2(waitFor([&]() {
                 return m_gpsService->state(gpsId).online
                     && m_gpsService->state(gpsId).fixStatus == QStringLiteral("searching")
                     && !m_gpsService->state(gpsId).valid;
             }), "unsynchronized searching gps was not processed");
    QTest::qWait(120);
    QCoreApplication::processEvents();
    QCOMPARE(m_deviceRepo->listDeviceLogs(protocolErrorFilter).size(), protocolErrorsAfterHello);
    QCOMPARE(m_gpsRepo->count(), 0);
    QVERIFY(!m_gpsService->state(gpsId).hasLastValid);
    QJsonObject mapUpdate = m_gpsService->mapUpdateMessage(gpsId);
    QVERIFY(!mapUpdate.value(QStringLiteral("valid")).toBool());
    QVERIFY(!mapUpdate.contains(QStringLiteral("latitude")));
    QVERIFY(!mapUpdate.contains(QStringLiteral("longitude")));
    QVERIFY(!m_envService->hasLatest(gpsId));

    // 3) Unsynchronized valid=true coordinates are rejected even inside a GPS session.
    QJsonObject fixedPayload;
    fixedPayload.insert(QStringLiteral("valid"), true);
    fixedPayload.insert(QStringLiteral("status"), QStringLiteral("fixed"));
    fixedPayload.insert(QStringLiteral("latitude"), 22.543096);
    fixedPayload.insert(QStringLiteral("longitude"), 114.057865);
    QVERIFY(sendMessage(QStringLiteral("gps"), 4, QString(), false, fixedPayload));
    QVERIFY2(waitFor([&]() {
                 return m_deviceRepo->listDeviceLogs(protocolErrorFilter).size() > protocolErrorsAfterHello;
             }), "unsynchronized valid GPS payload was not rejected");
    QVERIFY(!m_gpsService->state(gpsId).valid);
    QCOMPARE(m_gpsService->state(gpsId).fixStatus, QStringLiteral("searching"));
    QCOMPARE(m_gpsRepo->count(), 0);
    QCOMPARE(m_deviceService->primaryDeviceId(), envId);

    // 4) After legal RMC A UTC becomes available, real-timestamp valid fix is accepted and persisted as hardware.
    const QString realTimestamp = QStringLiteral("2026-12-27T08:00:00.000Z");
    QVERIFY(sendMessage(QStringLiteral("gps"), 5, realTimestamp, true, fixedPayload));
    QVERIFY2(waitFor([&]() {
                 const GpsDeviceState state = m_gpsService->state(gpsId);
                 return state.valid && qAbs(state.lastValidLatitude - 22.543096) < 1e-9
                     && qAbs(state.lastValidLongitude - 114.057865) < 1e-9 && m_gpsRepo->count() == 1;
             }), "synced GPS fix was not accepted/persisted");
    gpsState = m_gpsService->state(gpsId);
    QVERIFY(gpsState.valid);
    QCOMPARE(gpsState.fixStatus, QStringLiteral("fixed"));
    QCOMPARE(gpsState.source, QStringLiteral("hardware"));
    QCOMPARE(gpsState.lastValidDeviceTimestamp, realTimestamp);
    GpsSample latest;
    QVERIFY(m_gpsRepo->latestValid(gpsId, &latest));
    QCOMPARE(latest.source, QStringLiteral("hardware"));
    QCOMPARE(latest.deviceTimestamp, realTimestamp);
    QCOMPARE(latest.latitude, 22.543096);
    QCOMPARE(latest.longitude, 114.057865);
    const QJsonObject mapState = m_gpsService->mapStateMessage(gpsId, m_gpsService->history(gpsId, QString(), QString(), 100));
    QVERIFY(mapState.value(QStringLiteral("valid")).toBool());
    QCOMPARE(mapState.value(QStringLiteral("source")).toString(), QStringLiteral("hardware"));
    QCOMPARE(mapState.value(QStringLiteral("last_valid_device_timestamp")).toString(), realTimestamp);

    // 5) Synced heartbeat remains accepted; synced no_fix does not overwrite last valid/history.
    QVERIFY(sendMessage(QStringLiteral("heartbeat"), 6, QStringLiteral("2026-12-27T08:00:01.000Z"), true, heartbeatPayload));
    QJsonObject noFixPayload;
    noFixPayload.insert(QStringLiteral("valid"), false);
    noFixPayload.insert(QStringLiteral("status"), QStringLiteral("no_fix"));
    QVERIFY(sendMessage(QStringLiteral("gps"), 7, QStringLiteral("2026-12-27T08:00:02.000Z"), true, noFixPayload));
    QVERIFY2(waitFor([&]() {
                 const GpsDeviceState state = m_gpsService->state(gpsId);
                 return state.fixStatus == QStringLiteral("no_fix") && !state.valid && state.hasLastValid;
             }), "synced no_fix was not applied");
    QCOMPARE(m_gpsRepo->count(), 1);
    QVERIFY(qAbs(m_gpsService->state(gpsId).lastValidLatitude - 22.543096) < 1e-9);
    QCOMPARE(m_deviceService->primaryDeviceId(), envId);
    QCOMPARE(m_feedingService->feederDeviceId(), envId);

    gpsSocket.disconnectFromHost();
    if (gpsSocket.state() != QAbstractSocket::UnconnectedState)
        gpsSocket.waitForDisconnected(1000);
    QTest::qWait(80);
}

void IntegrationTest::dedicatedFeederSimulatorSelectsAndFeeds()
{
    auto waitFor = [](const std::function<bool()> &predicate, int timeoutMs = 3000) {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < timeoutMs) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            if (predicate())
                return true;
            QTest::qWait(10);
        }
        return predicate();
    };

    QVERIFY(waitOnline());
    QTRY_VERIFY_WITH_TIMEOUT(m_envRepo->count() >= 1, 2000);
    const QString envId = m_deviceId;
    const double envStockBefore = m_deviceService->state(envId).feederStockG;

    SimulatorConfig feederConfig;
    feederConfig.deviceId = QStringLiteral("sim-feeder-e2e-001");
    feederConfig.deviceName = QStringLiteral("Unit Dedicated Feeder");
    feederConfig.role = QStringLiteral("feeder");
    feederConfig.model = QStringLiteral("Virtual Smart Feeder (Integration)");
    feederConfig.firmwareVersion = QStringLiteral("1.0.0-sim-feeder");
    feederConfig.source = QStringLiteral("simulation");
    feederConfig.capacityG = 500.0;
    feederConfig.initialStockG = 420.0;
    feederConfig.heartbeatIntervalMs = 80;
    feederConfig.telemetryIntervalMs = 80;
    feederConfig.feederAutoThresholdG = 100.0;
    feederConfig.feederAutoAddG = 100.0;
    feederConfig.feederAutoCheckIntervalMs = 35;
    feederConfig.persistState = false;
    SimulatorEngine feederEngine(feederConfig);
    SimulatorConnection feederConnection(&feederEngine);
    feederConnection.setEndpoint(QStringLiteral("127.0.0.1"), m_server->port());
    feederConnection.setOnline(true);
    QVERIFY2(waitFor([&]() {
                 return feederConnection.isConnected() && m_deviceService->hasDevice(feederConfig.deviceId);
             }, 3500), "dedicated feeder simulator did not connect");
    QVERIFY2(waitFor([&]() { return m_deviceService->isOnline(feederConfig.deviceId); }, 2500),
             "dedicated feeder simulator was not online");

    // Dedicated feeder must not replace the environment primary, but FeedingService must prefer it.
    const QString feederId = feederConfig.deviceId;
    QCOMPARE(m_deviceService->primaryDeviceId(), envId);
    const DeviceService::DeviceState feederState = m_deviceService->state(feederId);
    QCOMPARE(feederState.role, QStringLiteral("feeder"));
    QCOMPARE(feederState.source, QStringLiteral("simulation"));
    QVERIFY(feederState.hasFeeder);
    QCOMPARE(feederState.feederCapacityG, 500.0);
    QCOMPARE(feederState.feederStockG, 420.0);
    QCOMPARE(m_feedingService->feederDeviceId(), feederId);

    Pet pet;
    pet.name = QStringLiteral("DedicatedFeederPet");
    pet.species = QStringLiteral("cat");
    pet.ageYears = 2.0;
    pet.weightKg = 4.0;
    const ServiceResult petResult = m_petService->add(pet);
    QVERIFY2(petResult.ok, qPrintable(petResult.error));

    SubmitOutcome outcome = m_feedingService->manualFeed(petResult.id, 30.0);
    QVERIFY2(outcome.accepted, qPrintable(outcome.errorMessage));
    CommandResult result;
    QVERIFY(waitForResult(outcome.requestId, &result));
    QVERIFY2(result.success, qPrintable(result.errorMessage));
    QCOMPARE(result.deviceId, feederId);
    QCOMPARE(result.result.value(QStringLiteral("dispensed_g")).toDouble(), 30.0);
    QCOMPARE(result.result.value(QStringLiteral("remaining_g")).toDouble(), 390.0);
    QCOMPARE(feederEngine.stockG(), 390.0);
    QCOMPARE(feederEngine.feedCount(), 1);
    QCOMPARE(m_deviceService->state(feederId).feederStockG, 390.0);
    // All-in-one environment simulator stock must remain untouched.
    QCOMPARE(m_deviceService->state(envId).feederStockG, envStockBefore);

    QVector<FeedingRecord> records = m_feedingService->recordsForDate(QDate::currentDate());
    bool foundRecord = false;
    for (const FeedingRecord &record : records) {
        if (record.requestId != outcome.requestId)
            continue;
        foundRecord = true;
        QCOMPARE(record.status, QStringLiteral("completed"));
        QCOMPARE(record.actualWeightG, 30.0);
        QCOMPARE(record.source, QStringLiteral("simulation"));
    }
    QVERIFY(foundRecord);

    SubmitOutcome refill = m_feedingService->startRefill(50.0);
    QVERIFY2(refill.accepted, qPrintable(refill.errorMessage));
    QVERIFY(waitForResult(refill.requestId, &result));
    QVERIFY2(result.success, qPrintable(result.errorMessage));
    QCOMPARE(result.deviceId, feederId);
    QCOMPARE(feederEngine.stockG(), 440.0);
    QCOMPARE(m_deviceService->state(feederId).feederStockG, 440.0);
    QCOMPARE(m_deviceService->state(envId).feederStockG, envStockBefore);

    // Local stock change in simulator must push status and refresh Qt services immediately.
    feederEngine.setStockG(123.5);
    QVERIFY2(waitFor([&]() {
                 return qAbs(m_deviceService->state(feederId).feederStockG - 123.5) < 1e-6
                     && qAbs(m_feedingService->currentFeederState().stockG - 123.5) < 1e-6;
             }, 2500), "local stock change was not propagated to Qt");

    // Auto refill rule from Qt -> simulator ACK -> stock below threshold auto-refills and syncs back.
    SubmitOutcome autoOutcome = m_feedingService->setFeederAuto(true, 150.0, 100.0);
    QVERIFY2(autoOutcome.accepted, qPrintable(autoOutcome.errorMessage));
    QVERIFY(waitForResult(autoOutcome.requestId, &result));
    QVERIFY2(result.success, qPrintable(result.errorMessage));
    QCOMPARE(result.deviceId, feederId);
    QCOMPARE(result.result.value(QStringLiteral("auto_mode")).toBool(), true);
    QCOMPARE(result.result.value(QStringLiteral("threshold_g")).toDouble(), 150.0);
    QCOMPARE(result.result.value(QStringLiteral("add_g")).toDouble(), 100.0);
    QVERIFY2(waitFor([&]() {
                 const DeviceService::DeviceState st = m_deviceService->state(feederId);
                 return st.feederAutoMode && qAbs(st.feederAutoThresholdG - 150.0) < 1e-6
                     && qAbs(st.feederAutoAddG - 100.0) < 1e-6
                     && qAbs(feederEngine.stockG() - 223.5) < 1e-6
                     && qAbs(st.feederStockG - 223.5) < 1e-6;
             }, 2500), "auto refill did not trigger/sync");
    QCOMPARE(feederEngine.autoRefillCount(), 1);

    SubmitOutcome autoOff = m_feedingService->setFeederAuto(false, 150.0, 100.0);
    QVERIFY2(autoOff.accepted, qPrintable(autoOff.errorMessage));
    QVERIFY(waitForResult(autoOff.requestId, &result));
    QVERIFY2(result.success, qPrintable(result.errorMessage));
    QVERIFY2(waitFor([&]() { return !m_deviceService->state(feederId).feederAutoMode; }, 2000),
             "auto mode off was not reflected");

    feederConnection.setOnline(false);
    QTest::qWait(60);
}

QTEST_GUILESS_MAIN(IntegrationTest)
#include "tst_integration.moc"
