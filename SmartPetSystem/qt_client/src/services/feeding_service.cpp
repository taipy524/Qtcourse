#include "feeding_service.h"

#include "time_utils.h"

#include <QJsonDocument>
#include <QRegularExpression>
#include <cmath>

namespace smartpet {

FeedingService::FeedingService(FeedingRepository *feedingRepository, PetRepository *petRepository,
                               SettingsRepository *settingsRepository, DeviceService *deviceService,
                               AlarmService *alarmService, CommandManager *commandManager,
                               QObject *parent)
    : QObject(parent)
    , m_feedingRepository(feedingRepository)
    , m_petRepository(petRepository)
    , m_settingsRepository(settingsRepository)
    , m_deviceService(deviceService)
    , m_alarmService(alarmService)
    , m_commandManager(commandManager)
    , m_schedulerTimer(new QTimer(this))
{
    m_schedulerTimer->setInterval(1000);
    connect(m_schedulerTimer, &QTimer::timeout, this, &FeedingService::onSchedulerTick);
    connect(m_commandManager, &CommandManager::commandFinished, this, &FeedingService::onCommandFinished);
    connect(m_deviceService, &DeviceService::deviceStateChanged, this, &FeedingService::onDeviceStateChanged);
}

void FeedingService::startScheduler()
{
    m_schedulerTimer->start();
}

void FeedingService::stopScheduler()
{
    m_schedulerTimer->stop();
}

void FeedingService::onSchedulerTick()
{
    processSchedulesAt(QDateTime::currentDateTime());
}

QString FeedingService::feederDeviceId() const
{
    const QStringList ids = m_deviceService->deviceIds();
    // Prefer an online dedicated feeder simulator over a combined all_in_one simulator.
    for (const QString &deviceId : ids) {
        const DeviceService::DeviceState state = m_deviceService->state(deviceId);
        if (state.hasFeeder && state.source == simulationSource() && state.role == QStringLiteral("feeder")
            && m_deviceService->isOnline(deviceId)) {
            return deviceId;
        }
    }

    QString offlineSimFeeder;
    QString onlineOtherFeeder;
    QString offlineOtherFeeder;

    for (const QString &deviceId : ids) {
        const DeviceService::DeviceState state = m_deviceService->state(deviceId);
        if (!state.hasFeeder)
            continue;
        const bool simulation = state.source == simulationSource();
        const bool online = m_deviceService->isOnline(deviceId);
        if (simulation && online)
            return deviceId;
        if (simulation && offlineSimFeeder.isEmpty())
            offlineSimFeeder = deviceId;
        if (!simulation && online && onlineOtherFeeder.isEmpty())
            onlineOtherFeeder = deviceId;
        if (!simulation && offlineOtherFeeder.isEmpty())
            offlineOtherFeeder = deviceId;
    }
    if (!offlineSimFeeder.isEmpty())
        return offlineSimFeeder;
    if (!onlineOtherFeeder.isEmpty())
        return onlineOtherFeeder;
    if (!offlineOtherFeeder.isEmpty())
        return offlineOtherFeeder;
    return m_deviceService->primaryDeviceId();
}

QVector<FeedingPlan> FeedingService::listPlans() const
{
    return m_feedingRepository->listPlans();
}

bool FeedingService::validatePlan(FeedingPlan *plan, QString *error) const
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    plan->planName = plan->planName.trimmed();
    plan->feedTime = plan->feedTime.trimmed();
    if (plan->petId <= 0 || !m_petRepository->get(plan->petId, nullptr))
        return fail(QStringLiteral("必须选择有效的宠物档案"));
    if (plan->planName.isEmpty())
        return fail(QStringLiteral("计划名称不能为空"));
    if (plan->planName.size() > 30)
        return fail(QStringLiteral("计划名称不能超过 30 个字符"));
    static const QRegularExpression timePattern(QStringLiteral("^([01]\\d|2[0-3]):[0-5]\\d$"));
    if (!timePattern.match(plan->feedTime).hasMatch())
        return fail(QStringLiteral("喂食时间必须为 HH:mm 格式"));
    if (!std::isfinite(plan->amountG) || plan->amountG < 1.0 || plan->amountG > 500.0)
        return fail(QStringLiteral("每次模拟投喂重量必须在 1 到 500 g 之间"));
    return true;
}

ServiceResult FeedingService::addPlan(FeedingPlan plan)
{
    QString error;
    if (!validatePlan(&plan, &error))
        return ServiceResult::failure(error);
    const int id = m_feedingRepository->addPlan(plan, &error);
    if (id <= 0)
        return ServiceResult::failure(error.isEmpty() ? QStringLiteral("新增喂养计划失败") : error);
    emit plansChanged();
    return ServiceResult::success(id);
}

ServiceResult FeedingService::updatePlan(FeedingPlan plan)
{
    QString error;
    if (plan.id <= 0)
        return ServiceResult::failure(QStringLiteral("喂养计划 ID 无效"));
    if (!validatePlan(&plan, &error))
        return ServiceResult::failure(error);
    if (!m_feedingRepository->updatePlan(plan, &error))
        return ServiceResult::failure(error);
    emit plansChanged();
    return ServiceResult::success(plan.id);
}

ServiceResult FeedingService::removePlan(int id)
{
    QString error;
    if (!m_feedingRepository->removePlan(id, &error))
        return ServiceResult::failure(error);
    emit plansChanged();
    return ServiceResult::success(id);
}

ServiceResult FeedingService::setPlanEnabled(int id, bool enabled)
{
    QString error;
    if (!m_feedingRepository->setPlanEnabled(id, enabled, &error))
        return ServiceResult::failure(error);
    emit plansChanged();
    return ServiceResult::success(id);
}

double FeedingService::lowStockThreshold() const
{
    return m_settingsRepository->doubleValue(SettingsRepository::lowStockThresholdKey(), 80.0);
}

bool FeedingService::setLowStockThreshold(double thresholdG, QString *error)
{
    if (!std::isfinite(thresholdG) || thresholdG < 0.0 || thresholdG > 5000.0) {
        if (error)
            *error = QStringLiteral("低余量阈值必须在 0 到 5000 g 之间");
        return false;
    }
    if (!m_settingsRepository->setDoubleValue(SettingsRepository::lowStockThresholdKey(), thresholdG, error))
        return false;
    emit lowThresholdChanged(thresholdG);
    const QString deviceId = feederDeviceId();
    if (!deviceId.isEmpty())
        evaluateLowStock(deviceId);
    emit feederStateChanged();
    return true;
}

FeederState FeedingService::currentFeederState() const
{
    FeederState state;
    state.lowThresholdG = lowStockThreshold();
    const QString deviceId = feederDeviceId();
    if (!deviceId.isEmpty() && m_deviceService->hasDevice(deviceId)) {
        const DeviceService::DeviceState device = m_deviceService->state(deviceId);
        state.deviceId = deviceId;
        state.capacityG = device.feederCapacityG;
        state.stockG = device.feederStockG;
        state.source = device.source;
        state.updatedAt = device.updatedAt;
        return state;
    }
    FeederState persisted;
    if (m_feedingRepository->feederState(deviceId, &persisted))
        return persisted;
    return state;
}

void FeedingService::refreshLowStock()
{
    const QString deviceId = feederDeviceId();
    if (!deviceId.isEmpty())
        evaluateLowStock(deviceId);
}

void FeedingService::onDeviceStateChanged(const QString &deviceId)
{
    const DeviceService::DeviceState state = m_deviceService->state(deviceId);
    if (!state.hasFeeder)
        return;
    m_feedingRepository->saveFeederState(deviceId, state.feederCapacityG, state.feederStockG,
                                         state.source, state.updatedAt);
    evaluateLowStock(deviceId);
    emit feederStateChanged();
}

void FeedingService::evaluateLowStock(const QString &deviceId)
{
    const DeviceService::DeviceState state = m_deviceService->state(deviceId);
    if (deviceId.isEmpty() || !state.hasFeeder)
        return;
    const double threshold = lowStockThreshold();
    const QString key = QStringLiteral("low_stock:%1").arg(deviceId);
    if (threshold > 0.0 && state.feederStockG < threshold - 1e-9) {
        m_alarmService->raiseCondition(key, QStringLiteral("low_stock"), QStringLiteral("模拟储粮不足"),
                                       QStringLiteral("当前模拟储粮余量 %1 g 低于低余量阈值 %2 g（软件模拟值，非真实称重）")
                                           .arg(state.feederStockG, 0, 'f', 1).arg(threshold, 0, 'f', 1),
                                       deviceId, state.source, 0, QStringLiteral("warning"));
    } else {
        m_alarmService->recoverCondition(key);
    }
}

QVector<FeedingRecord> FeedingService::recordsForDate(const QDate &date, int petId, int limit) const
{
    return m_feedingRepository->listRecords(toUtcIso(startOfLocalDayUtc(date)),
                                            toUtcIso(endOfLocalDayUtc(date)), petId, limit);
}

FeedingStats FeedingService::statsForDate(const QDate &date, int petId) const
{
    const QVector<FeedingRecord> records = recordsForDate(date, petId, 10000);
    FeedingStats stats;
    for (const FeedingRecord &record : records) {
        const bool scheduled = record.triggerType == QStringLiteral("scheduled");
        if (scheduled)
            ++stats.scheduledAttempts;
        if (record.status == QStringLiteral("completed")) {
            ++stats.completedCount;
            stats.totalActualG += record.actualWeightG;
            if (scheduled)
                ++stats.scheduledCompleted;
            else
                ++stats.manualCompleted;
        } else if (record.status == QStringLiteral("failed") || record.status == QStringLiteral("timeout")) {
            ++stats.failedCount;
        }
    }
    return stats;
}

void FeedingService::reportFeedFailure(const FeedingRecord &record, const QString &detail)
{
    const bool scheduled = record.triggerType == QStringLiteral("scheduled");
    const QString title = scheduled ? QStringLiteral("喂食计划执行失败") : QStringLiteral("模拟投喂失败");
    const QString message = QStringLiteral("%1（%2，计划 %3 g）：%4")
                                .arg(record.petName, record.planName.isEmpty() ? triggerDisplayName(record.triggerType) : record.planName)
                                .arg(record.plannedWeightG, 0, 'f', 1).arg(detail);
    m_alarmService->reportEvent(QStringLiteral("feed_failed"), title, message, record.source.isEmpty() ? QString() : feederDeviceId(),
                                record.source.isEmpty() ? simulationSource() : record.source,
                                record.hasPet ? record.petId : 0, QStringLiteral("warning"));
}

SubmitOutcome FeedingService::manualFeed(int petId, double weightG)
{
    SubmitOutcome outcome;
    Pet pet;
    QString error;
    if (!m_petRepository->get(petId, &pet, &error)) {
        outcome.errorCode = QStringLiteral("INVALID_PET");
        outcome.errorMessage = error;
        return outcome;
    }
    if (!std::isfinite(weightG) || weightG < 1.0 || weightG > 500.0) {
        outcome.errorCode = QStringLiteral("INVALID_PARAMS");
        outcome.errorMessage = QStringLiteral("模拟投喂重量必须在 1 到 500 g 之间");
        return outcome;
    }
    const QString deviceId = feederDeviceId();
    if (deviceId.isEmpty() || !m_deviceService->hasDevice(deviceId)) {
        outcome.errorCode = QStringLiteral("OFFLINE");
        outcome.errorMessage = QStringLiteral("未发现模拟投喂器，未发送模拟投喂命令");
        return outcome;
    }
    const DeviceService::DeviceState state = m_deviceService->state(deviceId);
    if (!state.hasFeeder) {
        outcome.errorCode = QStringLiteral("NO_FEEDER");
        outcome.errorMessage = QStringLiteral("当前主设备没有模拟投喂器，请启动并连接设备模拟器");
        return outcome;
    }
    if (!m_deviceService->isOnline(deviceId)) {
        outcome.errorCode = QStringLiteral("OFFLINE");
        outcome.errorMessage = QStringLiteral("模拟投喂器离线，未发送模拟投喂命令");
        return outcome;
    }
    outcome.requestId = m_commandManager->newRequestId();

    const QString now = nowUtcIso();
    FeedingRecord record;
    record.hasPet = true;
    record.petId = pet.id;
    record.petName = pet.name;
    record.triggerType = QStringLiteral("manual");
    record.requestId = outcome.requestId;
    record.plannedWeightG = weightG;
    record.status = QStringLiteral("pending");
    record.source = state.source;
    record.occurredAt = now;
    const int recordId = m_feedingRepository->createRecord(record, &error);
    if (recordId <= 0) {
        outcome.errorCode = QStringLiteral("DB_ERROR");
        outcome.errorMessage = QStringLiteral("创建喂食记录失败: %1").arg(error);
        return outcome;
    }

    outcome = m_commandManager->submit(deviceId, QStringLiteral("feed"),
                                       QJsonObject{{QStringLiteral("weight_g"), weightG}},
                                       QStringLiteral("qt_manual"), QStringLiteral("USER_MANUAL_FEED"),
                                       recordId, outcome.requestId);
    if (!outcome.accepted) {
        m_feedingRepository->failRecord(recordId, QStringLiteral("failed"), outcome.errorCode, outcome.errorMessage);
        FeedingRecord failedRecord;
        if (m_feedingRepository->getRecord(recordId, &failedRecord)) {
            if (failedRecord.source != record.source)
                failedRecord.source = record.source;
            reportFeedFailure(failedRecord, QStringLiteral("[%1] %2").arg(outcome.errorCode, outcome.errorMessage));
        }
        emit recordsChanged();
        emit feederStateChanged();
        return outcome;
    }

    m_feedingRepository->markRecordExecuting(recordId);
    ++m_pendingFeedCount;
    emit recordsChanged();
    emit busyChanged();
    emit feedingPending(outcome.requestId, QStringLiteral("feed"),
                        QStringLiteral("投喂命令已发送，等待设备确认"));
    return outcome;
}

SubmitOutcome FeedingService::startRefill(double amountG)
{
    SubmitOutcome outcome;
    if (!std::isfinite(amountG) || amountG <= 0.0 || amountG > 5000.0) {
        outcome.errorCode = QStringLiteral("INVALID_PARAMS");
        outcome.errorMessage = QStringLiteral("补充量必须为大于 0 的数值");
        return outcome;
    }
    const QString deviceId = feederDeviceId();
    if (deviceId.isEmpty() || !m_deviceService->hasDevice(deviceId)) {
        outcome.errorCode = QStringLiteral("OFFLINE");
        outcome.errorMessage = QStringLiteral("未发现模拟投喂器，未发送补充储粮命令");
        return outcome;
    }
    const DeviceService::DeviceState state = m_deviceService->state(deviceId);
    if (!state.hasFeeder) {
        outcome.errorCode = QStringLiteral("NO_FEEDER");
        outcome.errorMessage = QStringLiteral("当前主设备没有模拟投喂器，请启动并连接设备模拟器");
        return outcome;
    }
    if (!m_deviceService->isOnline(deviceId)) {
        outcome.errorCode = QStringLiteral("OFFLINE");
        outcome.errorMessage = QStringLiteral("模拟投喂器离线，未发送补充储粮命令");
        return outcome;
    }
    outcome = m_commandManager->submit(deviceId, QStringLiteral("refill"),
                                       QJsonObject{{QStringLiteral("amount_g"), amountG}},
                                       QStringLiteral("qt_manual"), QStringLiteral("USER_REFILL"), 0);
    if (!outcome.accepted)
        return outcome;
    ++m_pendingRefillCount;
    emit busyChanged();
    emit feedingPending(outcome.requestId, QStringLiteral("refill"),
                        QStringLiteral("添加饲料命令已发送，等待设备确认"));
    return outcome;
}

SubmitOutcome FeedingService::setFeederAuto(bool enabled, double thresholdG, double addG)
{
    SubmitOutcome outcome;
    if (!std::isfinite(thresholdG) || !std::isfinite(addG)
        || thresholdG <= 0.0 || thresholdG > 5000.0 || addG <= 0.0 || addG > 5000.0) {
        outcome.errorCode = QStringLiteral("INVALID_PARAMS");
        outcome.errorMessage = QStringLiteral("自动补粮阈值和补粮量必须在 (0, 5000] g 范围内");
        return outcome;
    }
    const QString deviceId = feederDeviceId();
    if (deviceId.isEmpty() || !m_deviceService->hasDevice(deviceId)) {
        outcome.errorCode = QStringLiteral("OFFLINE");
        outcome.errorMessage = QStringLiteral("未发现模拟投喂器，无法设置自动补粮规则");
        return outcome;
    }
    const DeviceService::DeviceState state = m_deviceService->state(deviceId);
    if (!state.hasFeeder) {
        outcome.errorCode = QStringLiteral("NO_FEEDER");
        outcome.errorMessage = QStringLiteral("当前设备没有模拟投喂器");
        return outcome;
    }
    if (!m_deviceService->isOnline(deviceId)) {
        outcome.errorCode = QStringLiteral("OFFLINE");
        outcome.errorMessage = QStringLiteral("模拟投喂器离线，无法设置自动补粮规则");
        return outcome;
    }
    if (thresholdG > state.feederCapacityG + 1e-6 || addG > state.feederCapacityG + 1e-6) {
        outcome.errorCode = QStringLiteral("INVALID_PARAMS");
        outcome.errorMessage = QStringLiteral("自动补粮阈值和补粮量不能超过投喂器容量 %1 g")
                                   .arg(state.feederCapacityG, 0, 'f', 1);
        return outcome;
    }
    QJsonObject params;
    params.insert(QStringLiteral("enabled"), enabled);
    params.insert(QStringLiteral("threshold_g"), thresholdG);
    params.insert(QStringLiteral("add_g"), addG);
    outcome = m_commandManager->submit(deviceId, QStringLiteral("set_feeder_auto"), params,
                                       QStringLiteral("qt_manual"),
                                       enabled ? QStringLiteral("USER_FEEDER_AUTO_ON")
                                               : QStringLiteral("USER_FEEDER_AUTO_OFF"),
                                       0);
    if (!outcome.accepted)
        return outcome;
    ++m_pendingFeederConfigCount;
    emit busyChanged();
    emit feedingPending(outcome.requestId, QStringLiteral("set_feeder_auto"),
                        QStringLiteral("自动补粮规则已发送，等待设备确认"));
    return outcome;
}

void FeedingService::processSchedulesAt(const QDateTime &localNow)
{
    const QDate date = localNow.date();
    const QString dateText = localDateString(date);
    const QString timeText = localNow.time().toString(QStringLiteral("HH:mm"));
    const QString triggeredAt = toUtcIso(localNow.toUTC());
    const QVector<FeedingPlan> plans = m_feedingRepository->enabledPlans();
    for (const FeedingPlan &plan : plans) {
        if (plan.feedTime != timeText)
            continue;
        const QString key = QStringLiteral("%1|%2").arg(plan.id).arg(dateText);
        if (m_handledScheduleKeys.contains(key))
            continue;
        m_handledScheduleKeys.insert(key);

        const QString requestId = m_commandManager->newRequestId();
        int recordId = 0;
        bool claimed = false;
        QString error;
        if (!m_feedingRepository->claimScheduledRecord(plan, dateText, requestId, simulationSource(),
                                                       triggeredAt, &recordId, &claimed, &error)) {
            emit errorOccurred(QStringLiteral("定时喂食记录占位失败: %1").arg(error));
            continue;
        }
        if (!claimed)
            continue; // already attempted by a previous app session / scheduler run

        FeedingRecord record;
        if (!m_feedingRepository->getRecord(recordId, &record)) {
            emit errorOccurred(QStringLiteral("无法读取刚创建的定时喂食记录"));
            continue;
        }

        const QString deviceId = feederDeviceId();
        const bool hasFeederDevice = !deviceId.isEmpty() && m_deviceService->hasDevice(deviceId);
        const DeviceService::DeviceState feederState = hasFeederDevice
            ? m_deviceService->state(deviceId) : DeviceService::DeviceState();
        SubmitOutcome outcome;
        if (!hasFeederDevice || !feederState.hasFeeder) {
            outcome.accepted = false;
            outcome.requestId = requestId;
            outcome.errorCode = hasFeederDevice ? QStringLiteral("NO_FEEDER") : QStringLiteral("OFFLINE");
            outcome.errorMessage = QStringLiteral("计划触发时没有可用的模拟投喂器，未发送模拟投喂命令");
        } else if (!m_deviceService->isOnline(deviceId)) {
            outcome.accepted = false;
            outcome.requestId = requestId;
            outcome.errorCode = QStringLiteral("OFFLINE");
            outcome.errorMessage = QStringLiteral("计划触发时设备离线，未发送模拟投喂命令");
        } else {
            outcome = m_commandManager->submit(deviceId, QStringLiteral("feed"),
                                               QJsonObject{{QStringLiteral("weight_g"), plan.amountG}},
                                               QStringLiteral("schedule"), QStringLiteral("SCHEDULED_FEED"),
                                               recordId, requestId);
        }
        if (!outcome.accepted) {
            m_feedingRepository->failRecord(recordId, QStringLiteral("failed"), outcome.errorCode, outcome.errorMessage);
            FeedingRecord failedRecord;
            if (m_feedingRepository->getRecord(recordId, &failedRecord))
                reportFeedFailure(failedRecord, QStringLiteral("[%1] %2").arg(outcome.errorCode, outcome.errorMessage));
            emit recordsChanged();
            emit errorOccurred(QStringLiteral("定时计划「%1」触发失败: %2").arg(plan.planName, outcome.errorMessage));
            continue;
        }

        m_feedingRepository->markRecordExecuting(recordId);
        ++m_pendingFeedCount;
        emit recordsChanged();
        emit busyChanged();
        emit feedingPending(requestId, QStringLiteral("feed"),
                            QStringLiteral("定时计划「%1」已触发：投喂命令已发送，等待应答（%2 g）")
                                .arg(plan.planName).arg(plan.amountG, 0, 'f', 1));
    }
}

void FeedingService::onCommandFinished(const CommandResult &result)
{
    if (result.command == QStringLiteral("feed")) {
        if (m_pendingFeedCount > 0)
            --m_pendingFeedCount;
        if (result.feedingRecordId > 0) {
            FeedingRecord record;
            const bool hasRecord = m_feedingRepository->getRecord(result.feedingRecordId, &record);
            if (result.success) {
                const double actual = result.result.value(QStringLiteral("dispensed_g"))
                                          .toDouble(hasRecord ? record.plannedWeightG : 0.0);
                m_feedingRepository->completeRecord(result.feedingRecordId, actual, nowUtcIso());
            } else {
                const QString recordStatus = result.status == QStringLiteral("timeout")
                    ? QStringLiteral("timeout") : QStringLiteral("failed");
                m_feedingRepository->failRecord(result.feedingRecordId, recordStatus,
                                                result.errorCode, result.errorMessage);
                FeedingRecord failedRecord;
                if (m_feedingRepository->getRecord(result.feedingRecordId, &failedRecord)) {
                    reportFeedFailure(failedRecord, QStringLiteral("[%1] %2（request_id=%3）")
                                                         .arg(result.errorCode, result.errorMessage, result.requestId));
                }
            }
            emit recordsChanged();
        }
    } else if (result.command == QStringLiteral("refill")) {
        if (m_pendingRefillCount > 0)
            --m_pendingRefillCount;
        if (result.success)
            evaluateLowStock(result.deviceId);
    } else if (result.command == QStringLiteral("set_feeder_auto")) {
        if (m_pendingFeederConfigCount > 0)
            --m_pendingFeederConfigCount;
    } else {
        return;
    }

    emit feedingFinished(result);
    emit busyChanged();
    emit feederStateChanged();
}

void FeedingService::refreshAfterPetChange()
{
    emit plansChanged();
    emit recordsChanged();
}

} // namespace smartpet
