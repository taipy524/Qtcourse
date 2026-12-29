#pragma once

#include "alarm_service.h"
#include "command_manager.h"
#include "device_service.h"
#include "feeding_repository.h"
#include "pet_repository.h"
#include "settings_repository.h"

#include <QDate>
#include <QObject>
#include <QSet>
#include <QTimer>

namespace smartpet {

class FeedingService : public QObject
{
    Q_OBJECT
public:
    FeedingService(FeedingRepository *feedingRepository, PetRepository *petRepository,
                   SettingsRepository *settingsRepository, DeviceService *deviceService,
                   AlarmService *alarmService, CommandManager *commandManager,
                   QObject *parent = nullptr);

    void startScheduler();
    void stopScheduler();
    void refreshLowStock();

    QVector<FeedingPlan> listPlans() const;
    ServiceResult addPlan(FeedingPlan plan);
    ServiceResult updatePlan(FeedingPlan plan);
    ServiceResult removePlan(int id);
    ServiceResult setPlanEnabled(int id, bool enabled);

    double lowStockThreshold() const;
    bool setLowStockThreshold(double thresholdG, QString *error = nullptr);
    FeederState currentFeederState() const;
    QString feederDeviceId() const;

    QVector<FeedingRecord> recordsForDate(const QDate &date, int petId = 0, int limit = 5000) const;
    FeedingStats statsForDate(const QDate &date, int petId = 0) const;

    SubmitOutcome manualFeed(int petId, double weightG);
    SubmitOutcome startRefill(double amountG);
    SubmitOutcome setFeederAuto(bool enabled, double thresholdG, double addG);
    void processSchedulesAt(const QDateTime &localNow);
    bool isBusy() const { return m_pendingFeedCount > 0 || m_pendingRefillCount > 0 || m_pendingFeederConfigCount > 0; }
    int pendingFeedCount() const { return m_pendingFeedCount; }
    int pendingRefillCount() const { return m_pendingRefillCount; }
    int pendingFeederConfigCount() const { return m_pendingFeederConfigCount; }

    void refreshAfterPetChange();

signals:
    void plansChanged();
    void recordsChanged();
    void feederStateChanged();
    void lowThresholdChanged(double threshold);
    void busyChanged();
    void feedingPending(const QString &requestId, const QString &command, const QString &message);
    void feedingFinished(const smartpet::CommandResult &result);
    void errorOccurred(const QString &message);

private slots:
    void onSchedulerTick();
    void onCommandFinished(const smartpet::CommandResult &result);
    void onDeviceStateChanged(const QString &deviceId);

private:
    bool validatePlan(FeedingPlan *plan, QString *error) const;
    void evaluateLowStock(const QString &deviceId);
    void reportFeedFailure(const FeedingRecord &record, const QString &detail);

    FeedingRepository *m_feedingRepository = nullptr;
    PetRepository *m_petRepository = nullptr;
    SettingsRepository *m_settingsRepository = nullptr;
    DeviceService *m_deviceService = nullptr;
    AlarmService *m_alarmService = nullptr;
    CommandManager *m_commandManager = nullptr;
    QTimer *m_schedulerTimer = nullptr;
    QSet<QString> m_handledScheduleKeys;
    int m_pendingFeedCount = 0;
    int m_pendingRefillCount = 0;
    int m_pendingFeederConfigCount = 0;
};

} // namespace smartpet
