#pragma once

#include "alarm_service.h"
#include "device_service.h"
#include "environment_repository.h"

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QTimer>

namespace smartpet {

class EnvironmentService : public QObject
{
    Q_OBJECT
public:
    EnvironmentService(EnvironmentRepository *repository, DeviceService *deviceService,
                       AlarmService *alarmService, QObject *parent = nullptr);

    void setStaleTimeoutMs(int timeoutMs) { m_staleTimeoutMs = qMax(100, timeoutMs); }
    int staleTimeoutMs() const { return m_staleTimeoutMs; }

    bool hasLatest(const QString &deviceId) const { return m_latest.contains(deviceId); }
    EnvSample latestSample(const QString &deviceId) const { return m_latest.value(deviceId); }
    bool isFresh(const QString &deviceId) const;

    QVector<EnvSample> queryHistory(const QString &fromUtc, const QString &toUtc, int limit,
                                    QString *error = nullptr) const;
    EnvStats computeStats(const QVector<EnvSample> &samples) const;

signals:
    void telemetryStored(const QString &deviceId, const smartpet::EnvSample &sample);
    void latestChanged(const QString &deviceId);
    void historyChanged();
    void freshnessChanged();
    void errorOccurred(const QString &message);

private slots:
    void onTelemetryAccepted(const QString &deviceId, const smartpet::TelemetryData &data,
                             const QString &deviceTimestamp, const QString &source, const QString &receivedAt);
    void onTelemetryRejected(const QString &deviceId, const QString &error, const QString &source);
    void onSensorAnomalyReported(const QString &deviceId, bool active, const QString &message, const QString &source);

private:
    void evaluateEnvironmentConditions(const EnvSample &sample, const Thresholds &thresholds);
    void tickFreshness();

    EnvironmentRepository *m_repository = nullptr;
    DeviceService *m_deviceService = nullptr;
    AlarmService *m_alarmService = nullptr;
    QTimer *m_freshnessTimer = nullptr;
    int m_staleTimeoutMs = 5000;
    QHash<QString, EnvSample> m_latest;
    QHash<QString, QDateTime> m_latestReceivedUtc;
    QHash<QString, bool> m_lastFreshState;
};

} // namespace smartpet
