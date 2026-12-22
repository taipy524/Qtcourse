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
#include "pet_repository.h"
#include "pet_service.h"
#include "settings_repository.h"
#include "simulator_connection.h"
#include "simulator_engine.h"
#include "time_utils.h"

#include <QElapsedTimer>
#include <QTemporaryDir>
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
    std::unique_ptr<AlarmRepository> m_alarmRepo;
    std::unique_ptr<SettingsRepository> m_settingsRepo;

    std::unique_ptr<DeviceServer> m_server;
    std::unique_ptr<AlarmService> m_alarmService;
    std::unique_ptr<DeviceService> m_deviceService;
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
    m_alarmRepo.reset(new AlarmRepository(m_db.get()));
    m_settingsRepo.reset(new SettingsRepository(m_db.get()));

    m_server.reset(new DeviceServer);
    QVERIFY2(m_server->listen("127.0.0.1", 0, &error), qPrintable(error));
    m_alarmService.reset(new AlarmService(m_alarmRepo.get()));
    m_deviceService.reset(new DeviceService(m_server.get(), m_deviceRepo.get()));
    m_deviceService->setHeartbeatTimeoutMs(400);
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
    m_deviceService.reset();
    m_alarmService.reset();
    if (m_server)
        m_server->stop();
    m_server.reset();
    m_settingsRepo.reset();
    m_alarmRepo.reset();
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

QTEST_GUILESS_MAIN(IntegrationTest)
#include "tst_integration.moc"
