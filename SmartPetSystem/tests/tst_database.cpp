#include <QtTest>

#include "alarm_repository.h"
#include "alarm_service.h"
#include "database.h"
#include "device_repository.h"
#include "environment_repository.h"
#include "feeding_repository.h"
#include "pet_repository.h"
#include "settings_repository.h"
#include "time_utils.h"

#include <QSqlQuery>
#include <QTemporaryDir>

using namespace smartpet;

static bool openDatabase(DatabaseManager &db, QTemporaryDir &dir)
{
    QString error;
    if (!db.open(dir.filePath("smartpet.db"), &error))
        return false;
    return db.initializeSchema(&error);
}

class DatabaseTest : public QObject
{
    Q_OBJECT
private slots:
    void schemaEnablesForeignKeys();
    void petPlanRecordLifecycle();
    void scheduledUniqueAndManualRequests();
    void environmentRangeQuery();
    void alarmDedupeRecoveryAndProcessing();
    void persistenceSurvivesReopen();
    void deviceStateAndLogs();
};

void DatabaseTest::schemaEnablesForeignKeys()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    DatabaseManager db;
    QVERIFY(openDatabase(db, dir));
    QSqlQuery q(db.database());
    QVERIFY(q.exec("PRAGMA foreign_keys"));
    QVERIFY(q.next());
    QCOMPARE(q.value(0).toInt(), 1);
    QVERIFY(q.exec("SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name IN "
                   "('pet_info','feeding_plan','feeding_record','feeder_state','environment_data','device_state',"
                   "'device_log','control_log','alarm_record','app_setting')"));
    QVERIFY(q.next());
    QCOMPARE(q.value(0).toInt(), 10);
}

void DatabaseTest::petPlanRecordLifecycle()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    DatabaseManager db;
    QVERIFY(openDatabase(db, dir));
    PetRepository pets(&db);
    FeedingRepository feeding(&db);

    Pet pet;
    pet.name = "豆包";
    pet.species = "猫";
    pet.breed = "英短";
    pet.ageYears = 2.5;
    pet.weightKg = 4.6;
    pet.notes = "测试档案";
    QString error;
    const int petId = pets.add(pet, &error);
    QVERIFY2(petId > 0, qPrintable(error));
    pet.id = petId;
    pet.name = "豆包二号";
    pet.weightKg = 4.8;
    QVERIFY(pets.update(pet, &error));
    Pet loaded;
    QVERIFY(pets.get(petId, &loaded, &error));
    QCOMPARE(loaded.name, QString("豆包二号"));
    QCOMPARE(loaded.weightKg, 4.8);

    FeedingPlan plan;
    plan.petId = petId;
    plan.planName = "早餐";
    plan.feedTime = "08:00";
    plan.amountG = 30.0;
    QVERIFY(feeding.addPlan(plan, &error) > 0);
    QCOMPARE(feeding.listPlans().size(), 1);

    FeedingPlan storedPlan = feeding.listPlans().first();
    FeedingRecord record;
    record.hasPet = true;
    record.petId = petId;
    record.petName = loaded.name;
    record.hasPlan = true;
    record.planId = storedPlan.id;
    record.planName = storedPlan.planName;
    record.triggerType = "manual";
    record.requestId = "req-lifecycle-1";
    record.plannedWeightG = 30.0;
    record.status = "pending";
    record.source = "simulation";
    const int recordId = feeding.createRecord(record, &error);
    QVERIFY2(recordId > 0, qPrintable(error));
    QVERIFY(feeding.markRecordExecuting(recordId, &error));
    QVERIFY(feeding.completeRecord(recordId, 30.0, nowUtcIso(), &error));
    FeedingRecord loadedRecord;
    QVERIFY(feeding.getRecord(recordId, &loadedRecord, &error));
    QCOMPARE(loadedRecord.status, QString("completed"));
    QVERIFY(loadedRecord.hasActualWeight);
    QCOMPARE(loadedRecord.actualWeightG, 30.0);

    // Deleting the pet cascades plans but preserves feeding history via SET NULL + snapshot.
    QVERIFY(pets.remove(petId, &error));
    QVERIFY(feeding.listPlans().isEmpty());
    QVERIFY(feeding.getRecord(recordId, &loadedRecord, &error));
    QVERIFY(!loadedRecord.hasPet);
    QVERIFY(!loadedRecord.hasPlan);
    QCOMPARE(loadedRecord.petName, QString("豆包二号"));
    QCOMPARE(loadedRecord.planName, QString("早餐"));
}

void DatabaseTest::scheduledUniqueAndManualRequests()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    DatabaseManager db;
    QVERIFY(openDatabase(db, dir));
    PetRepository pets(&db);
    FeedingRepository feeding(&db);
    QString error;
    Pet pet;
    pet.name = "团子";
    pet.species = "狗";
    pet.ageYears = 3.0;
    pet.weightKg = 8.0;
    const int petId = pets.add(pet, &error);
    QVERIFY(petId > 0);
    FeedingPlan plan;
    plan.petId = petId;
    plan.planName = "午餐";
    plan.feedTime = "12:00";
    plan.amountG = 40.0;
    plan.id = feeding.addPlan(plan, &error);
    QVERIFY(plan.id > 0);
    plan = feeding.listPlans().first();

    int recordId = 0;
    bool claimed = false;
    QVERIFY(feeding.claimScheduledRecord(plan, "2026-12-22", "req-s1", "simulation", nowUtcIso(), &recordId, &claimed, &error));
    QVERIFY(claimed);
    QVERIFY(recordId > 0);

    int secondId = 0;
    bool secondClaimed = true;
    QVERIFY(feeding.claimScheduledRecord(plan, "2026-12-22", "req-s2", "simulation", nowUtcIso(), &secondId, &secondClaimed, &error));
    QVERIFY(!secondClaimed);
    QCOMPARE(secondId, 0);

    bool otherDayClaimed = false;
    QVERIFY(feeding.claimScheduledRecord(plan, "2026-12-23", "req-s3", "simulation", nowUtcIso(), &secondId, &otherDayClaimed, &error));
    QVERIFY(otherDayClaimed);

    FeedingRecord manual;
    manual.hasPet = true;
    manual.petId = petId;
    manual.petName = "团子";
    manual.triggerType = "manual";
    manual.requestId = "req-m1";
    manual.plannedWeightG = 20.0;
    QVERIFY(feeding.createRecord(manual, &error) > 0);
    manual.hasPet = true;
    manual.petId = petId;
    const int duplicate = feeding.createRecord(manual, &error);
    QCOMPARE(duplicate, 0);
    QVERIFY(error.contains("UNIQUE", Qt::CaseInsensitive));
}

void DatabaseTest::environmentRangeQuery()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    DatabaseManager db;
    QVERIFY(openDatabase(db, dir));
    EnvironmentRepository repo(&db);
    QString error;
    for (int i = 0; i < 5; ++i) {
        EnvSample sample;
        sample.deviceId = "sim-hub-001";
        sample.temperatureC = 20.0 + i;
        sample.humidityPct = 50.0;
        sample.lightLux = 100.0 * i;
        sample.receivedAt = QString("2026-12-22T08:00:0%1.000Z").arg(i);
        sample.deviceTimestamp = sample.receivedAt;
        sample.source = i % 2 == 0 ? "simulation" : "hardware";
        QVERIFY(repo.addSample(sample, &error) > 0);
    }
    QCOMPARE(repo.count(), 5);
    const QVector<EnvSample> range = repo.queryRange("2026-12-22T08:00:01.000Z", "2026-12-22T08:00:03.000Z", 100, &error);
    QCOMPARE(range.size(), 3);
    QVERIFY(range.first().receivedAt >= range.last().receivedAt); // newest first
    QCOMPARE(range.first().temperatureC, 23.0);
    const QVector<EnvSample> limited = repo.queryRange(QString(), QString(), 2, &error);
    QCOMPARE(limited.size(), 2);
    QCOMPARE(limited.first().temperatureC, 24.0);
}

void DatabaseTest::alarmDedupeRecoveryAndProcessing()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    DatabaseManager db;
    QVERIFY(openDatabase(db, dir));
    AlarmRepository repo(&db);
    AlarmService service(&repo);

    const int first = service.raiseCondition("temp_high:sim", "temp_high", "温度过高", "too hot", "sim", "simulation");
    QVERIFY(first > 0);
    QCOMPARE(service.raiseCondition("temp_high:sim", "temp_high", "温度过高", "still hot", "sim", "simulation"), 0);
    QCOMPARE(service.activeCount(), 1);

    QString error;
    QVERIFY(service.acknowledge(first, &error));
    AlarmRecord record;
    QVERIFY(service.get(first, &record, &error));
    QCOMPARE(record.processStatus, QString("acknowledged"));
    QVERIFY(record.isActive);

    QVERIFY(service.process(first, "已开窗通风", &error));
    QVERIFY(service.get(first, &record, &error));
    QCOMPARE(record.processStatus, QString("processed"));
    QVERIFY(record.isActive);
    QVERIFY(record.recoveredAt.isEmpty());

    QVERIFY(service.recoverCondition("temp_high:sim"));
    QVERIFY(service.get(first, &record, &error));
    QVERIFY(!record.isActive);
    QVERIFY(!record.recoveredAt.isEmpty());
    QCOMPARE(record.processStatus, QString("processed"));
    QCOMPARE(service.activeCount(), 0);

    const int second = service.raiseCondition("temp_high:sim", "temp_high", "温度过高", "again", "sim", "simulation");
    QVERIFY(second > 0);
    QVERIFY(second != first);
    QCOMPARE(service.activeCount(), 1);

    const int event = service.reportEvent("feed_failed", "模拟投喂失败", "boom", "sim", "simulation");
    QVERIFY(event > 0);
    QVERIFY(service.get(event, &record, &error));
    QVERIFY(!record.isActive);
    QCOMPARE(record.processStatus, QString("unhandled"));
    QVERIFY(!record.recoveredAt.isEmpty());
    QVERIFY(!service.process(event, "   ", &error));

    AlarmFilter filter;
    filter.alarmType = "feed_failed";
    QCOMPARE(service.list(filter).size(), 1);
    filter = AlarmFilter();
    filter.activeFilter = 1;
    QCOMPARE(service.list(filter).size(), 1);
}

void DatabaseTest::persistenceSurvivesReopen()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath("smartpet.db");
    int petId = 0;
    {
        DatabaseManager db;
        QString error;
        QVERIFY(db.open(path, &error));
        QVERIFY(db.initializeSchema(&error));
        PetRepository pets(&db);
        Pet pet;
        pet.name = "重启保留";
        pet.species = "猫";
        pet.ageYears = 1.0;
        pet.weightKg = 3.0;
        petId = pets.add(pet, &error);
        QVERIFY(petId > 0);
        SettingsRepository settings(&db);
        QVERIFY(settings.setDoubleValue(SettingsRepository::lowStockThresholdKey(), 95.5, &error));
    }
    {
        DatabaseManager db;
        QString error;
        QVERIFY(db.open(path, &error));
        QVERIFY(db.initializeSchema(&error));
        PetRepository pets(&db);
        Pet pet;
        QVERIFY(pets.get(petId, &pet, &error));
        QCOMPARE(pet.name, QString("重启保留"));
        SettingsRepository settings(&db);
        QCOMPARE(settings.doubleValue(SettingsRepository::lowStockThresholdKey(), 80.0), 95.5);
    }
}

void DatabaseTest::deviceStateAndLogs()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    DatabaseManager db;
    QVERIFY(openDatabase(db, dir));
    DeviceRepository repo(&db);
    PersistedDeviceState state;
    state.deviceId = "sim-hub-001";
    state.deviceName = "模拟设备";
    state.role = "all_in_one";
    state.online = true;
    state.transportConnected = true;
    state.snapshot.mode = "auto";
    state.snapshot.lightOn = true;
    state.snapshot.hasFeeder = true;
    state.snapshot.feederCapacityG = 500.0;
    state.snapshot.feederStockG = 320.0;
    state.source = "simulation";
    state.updatedAt = nowUtcIso();
    QString error;
    QVERIFY(repo.saveDeviceState(state, &error));
    const QVector<PersistedDeviceState> loaded = repo.loadDeviceStates(&error);
    QCOMPARE(loaded.size(), 1);
    QVERIFY(!loaded.first().online);
    QVERIFY(!loaded.first().transportConnected);
    QCOMPARE(loaded.first().snapshot.feederStockG, 320.0);

    DeviceLogEntry log;
    log.deviceId = "sim-hub-001";
    log.direction = "rx";
    log.category = "telemetry";
    log.level = "info";
    log.msgType = "telemetry";
    log.summary = "收到遥测";
    QVERIFY(repo.insertDeviceLog(&log, &error) > 0);
    log.category = "protocol";
    log.level = "error";
    log.summary = "bad frame";
    QVERIFY(repo.insertDeviceLog(&log, &error) > 0);
    DeviceLogFilter filter;
    filter.level = "error";
    QCOMPARE(repo.listDeviceLogs(filter, &error).size(), 1);
    filter = DeviceLogFilter();
    QCOMPARE(repo.listDeviceLogs(filter, &error).size(), 2);

    ControlLogEntry control;
    control.deviceId = "sim-hub-001";
    control.requestId = "req-log";
    control.command = "set_light";
    control.triggerType = "qt_manual";
    control.paramsJson = "{\"on\":true}";
    control.status = "pending";
    control.source = "simulation";
    const int id = repo.insertControlLog(&control, &error);
    QVERIFY(id > 0);
    QVERIFY(repo.updateControlLog(id, "completed", "{\"light_on\":true}", QString(), QString(), nowUtcIso(), QString(), &error));
    QCOMPARE(repo.listControlLogs(10, &error).size(), 1);
    QCOMPARE(repo.listControlLogs(10, &error).first().status, QString("completed"));
}

QTEST_GUILESS_MAIN(DatabaseTest)
#include "tst_database.moc"
