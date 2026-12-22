#include "environment_service.h"

#include "time_utils.h"

#include <algorithm>

namespace smartpet {

EnvironmentService::EnvironmentService(EnvironmentRepository *repository, DeviceService *deviceService,
                                       AlarmService *alarmService, QObject *parent)
    : QObject(parent)
    , m_repository(repository)
    , m_deviceService(deviceService)
    , m_alarmService(alarmService)
    , m_freshnessTimer(new QTimer(this))
{
    connect(m_deviceService, &DeviceService::telemetryAccepted, this, &EnvironmentService::onTelemetryAccepted);
    connect(m_deviceService, &DeviceService::telemetryRejected, this, &EnvironmentService::onTelemetryRejected);
    connect(m_deviceService, &DeviceService::sensorAnomalyReported, this, &EnvironmentService::onSensorAnomalyReported);
    connect(m_deviceService, &DeviceService::deviceWentOffline, this, [this](const QString &deviceId, const QString &) {
        Q_UNUSED(deviceId);
        tickFreshness();
    });
    connect(m_deviceService, &DeviceService::deviceWentOnline, this, [this](const QString &) { tickFreshness(); });
    m_freshnessTimer->setInterval(500);
    connect(m_freshnessTimer, &QTimer::timeout, this, &EnvironmentService::tickFreshness);
    m_freshnessTimer->start();
}

void EnvironmentService::onTelemetryAccepted(const QString &deviceId, const TelemetryData &data,
                                             const QString &deviceTimestamp, const QString &source,
                                             const QString &receivedAt)
{
    EnvSample sample;
    sample.deviceId = deviceId;
    sample.temperatureC = data.temperatureC;
    sample.humidityPct = data.humidityPct;
    sample.lightLux = data.lightLux;
    sample.deviceTimestamp = deviceTimestamp;
    sample.receivedAt = receivedAt;
    sample.source = source;
    QString error;
    sample.id = m_repository->addSample(sample, &error);
    if (sample.id <= 0) {
        const QString message = QStringLiteral("环境数据入库失败: %1").arg(error);
        m_deviceService->logSystem(QStringLiteral("system"), QStringLiteral("error"), message, deviceId);
        emit errorOccurred(message);
        return;
    }

    m_latest.insert(deviceId, sample);
    QDateTime receivedUtc;
    parseIsoTimestamp(receivedAt, &receivedUtc);
    m_latestReceivedUtc.insert(deviceId, receivedUtc);

    // Fresh valid telemetry proves the previous "invalid data" condition recovered.
    m_alarmService->recoverCondition(QStringLiteral("sensor_data:%1").arg(deviceId), receivedAt);

    const DeviceService::DeviceState state = m_deviceService->state(deviceId);
    evaluateEnvironmentConditions(sample, state.thresholds);

    emit latestChanged(deviceId);
    emit telemetryStored(deviceId, sample);
    emit historyChanged();
    tickFreshness();
}

void EnvironmentService::evaluateEnvironmentConditions(const EnvSample &sample, const Thresholds &t)
{
    const QString deviceId = sample.deviceId;
    const QString source = sample.source;
    const QString suffix = source == simulationSource() ? QStringLiteral("模拟器") : QStringLiteral("硬件设备");

    auto evaluateHigh = [&](const QString &key, const QString &type, const QString &title, const QString &name,
                            double value, double high, double hysteresis, const QString &unit) {
        const QString dedupe = QStringLiteral("%1:%2").arg(type, deviceId);
        if (value > high) {
            m_alarmService->raiseCondition(dedupe, type, title,
                                           QStringLiteral("%1 %2 %3 高于上限 %4 %3（%5数据）")
                                               .arg(name).arg(value, 0, 'f', 1).arg(unit).arg(high, 0, 'f', 1).arg(suffix),
                                           deviceId, source, 0, QStringLiteral("warning"));
        } else if (value <= high - hysteresis) {
            m_alarmService->recoverCondition(dedupe, sample.receivedAt);
        }
    };
    auto evaluateLow = [&](const QString &key, const QString &type, const QString &title, const QString &name,
                           double value, double low, double hysteresis, const QString &unit) {
        Q_UNUSED(key);
        const QString dedupe = QStringLiteral("%1:%2").arg(type, deviceId);
        if (value < low) {
            m_alarmService->raiseCondition(dedupe, type, title,
                                           QStringLiteral("%1 %2 %3 低于下限 %4 %3（%5数据）")
                                               .arg(name).arg(value, 0, 'f', 1).arg(unit).arg(low, 0, 'f', 1).arg(suffix),
                                           deviceId, source, 0, QStringLiteral("warning"));
        } else if (value >= low + hysteresis) {
            m_alarmService->recoverCondition(dedupe, sample.receivedAt);
        }
    };

    evaluateHigh(QString(), QStringLiteral("temp_high"), QStringLiteral("温度过高"), QStringLiteral("温度"),
                 sample.temperatureC, t.tempHighC, t.tempHysteresisC, QStringLiteral("℃"));
    evaluateLow(QString(), QStringLiteral("temp_low"), QStringLiteral("温度过低"), QStringLiteral("温度"),
                sample.temperatureC, t.tempLowC, t.tempHysteresisC, QStringLiteral("℃"));
    evaluateHigh(QString(), QStringLiteral("humidity_high"), QStringLiteral("湿度过高"), QStringLiteral("湿度"),
                 sample.humidityPct, t.humidityHighPct, t.humidityHysteresisPct, QStringLiteral("%RH"));
    evaluateLow(QString(), QStringLiteral("humidity_low"), QStringLiteral("湿度过低"), QStringLiteral("湿度"),
                sample.humidityPct, t.humidityLowPct, t.humidityHysteresisPct, QStringLiteral("%RH"));

    const QString lightDedupe = QStringLiteral("light_low:%1").arg(deviceId);
    if (sample.lightLux < t.lightOnBelowLux) {
        m_alarmService->raiseCondition(lightDedupe, QStringLiteral("light_low"), QStringLiteral("光照偏低"),
                                       QStringLiteral("光照 %1 lx 低于提醒阈值 %2 lx（%3数据）")
                                           .arg(sample.lightLux, 0, 'f', 0).arg(t.lightOnBelowLux, 0, 'f', 0).arg(suffix),
                                       deviceId, source, 0, QStringLiteral("info"));
    } else if (sample.lightLux >= t.lightOffAboveLux) {
        m_alarmService->recoverCondition(lightDedupe, sample.receivedAt);
    }
}

void EnvironmentService::onTelemetryRejected(const QString &deviceId, const QString &error, const QString &source)
{
    m_alarmService->raiseCondition(QStringLiteral("sensor_data:%1").arg(deviceId),
                                   QStringLiteral("sensor_anomaly"), QStringLiteral("遥测数据异常"),
                                   QStringLiteral("收到不合理或无法使用的遥测数据：%1").arg(error),
                                   deviceId, source, 0, QStringLiteral("warning"));
    tickFreshness();
}

void EnvironmentService::onSensorAnomalyReported(const QString &deviceId, bool active, const QString &message, const QString &source)
{
    const QString key = QStringLiteral("sensor_event:%1").arg(deviceId);
    if (active) {
        m_alarmService->raiseCondition(key, QStringLiteral("sensor_anomaly"), QStringLiteral("传感器异常"), message,
                                       deviceId, source, 0, QStringLiteral("warning"));
    } else {
        m_alarmService->recoverCondition(key);
    }
}

bool EnvironmentService::isFresh(const QString &deviceId) const
{
    if (!m_latestReceivedUtc.contains(deviceId))
        return false;
    if (!m_deviceService->isOnline(deviceId))
        return false;
    return m_latestReceivedUtc.value(deviceId).msecsTo(QDateTime::currentDateTimeUtc()) <= m_staleTimeoutMs;
}

void EnvironmentService::tickFreshness()
{
    bool changed = false;
    const QStringList ids = m_deviceService->deviceIds();
    for (const QString &deviceId : ids) {
        const bool fresh = isFresh(deviceId);
        if (m_lastFreshState.contains(deviceId) && m_lastFreshState.value(deviceId) != fresh)
            changed = true;
        m_lastFreshState.insert(deviceId, fresh);
    }
    if (changed)
        emit freshnessChanged();
}

QVector<EnvSample> EnvironmentService::queryHistory(const QString &fromUtc, const QString &toUtc,
                                                    int limit, QString *error) const
{
    return m_repository->queryRange(fromUtc, toUtc, limit, error);
}

EnvStats EnvironmentService::computeStats(const QVector<EnvSample> &samples) const
{
    EnvStats stats;
    if (samples.isEmpty())
        return stats;
    stats.count = samples.size();
    stats.minTemp = stats.maxTemp = samples.first().temperatureC;
    stats.minHumidity = stats.maxHumidity = samples.first().humidityPct;
    stats.minLight = stats.maxLight = samples.first().lightLux;
    for (const EnvSample &s : samples) {
        stats.minTemp = qMin(stats.minTemp, s.temperatureC);
        stats.maxTemp = qMax(stats.maxTemp, s.temperatureC);
        stats.avgTemp += s.temperatureC;
        stats.minHumidity = qMin(stats.minHumidity, s.humidityPct);
        stats.maxHumidity = qMax(stats.maxHumidity, s.humidityPct);
        stats.avgHumidity += s.humidityPct;
        stats.minLight = qMin(stats.minLight, s.lightLux);
        stats.maxLight = qMax(stats.maxLight, s.lightLux);
        stats.avgLight += s.lightLux;
    }
    stats.avgTemp /= stats.count;
    stats.avgHumidity /= stats.count;
    stats.avgLight /= stats.count;
    return stats;
}

} // namespace smartpet
