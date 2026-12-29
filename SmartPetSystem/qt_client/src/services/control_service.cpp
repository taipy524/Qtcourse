#include "control_service.h"

#include "protocol.h"
#include "time_utils.h"

#include <QJsonDocument>
#include <QJsonArray>

namespace smartpet {

ControlService::ControlService(DeviceService *deviceService, CommandManager *commandManager,
                               DeviceRepository *deviceRepository, AlarmService *alarmService,
                               QObject *parent)
    : QObject(parent)
    , m_deviceService(deviceService)
    , m_commandManager(commandManager)
    , m_deviceRepository(deviceRepository)
    , m_alarmService(alarmService)
{
    connect(m_commandManager, &CommandManager::commandFinished, this, &ControlService::onCommandFinished);
    connect(m_deviceService, &DeviceService::stateChangedByDevice, this, &ControlService::onStateChangedByDevice);
    connect(m_deviceService, &DeviceService::deviceWentOffline, this, &ControlService::onDeviceWentOffline);
    connect(m_deviceService, &DeviceService::deviceWentOnline, this, &ControlService::onDeviceWentOnline);
}

SubmitOutcome ControlService::submit(const QString &deviceId, const QString &command, const QJsonObject &params,
                                     const QString &reasonCode)
{
    return m_commandManager->submit(deviceId, command, params, QStringLiteral("qt_manual"), reasonCode, 0);
}

SubmitOutcome ControlService::setMode(const QString &deviceId, const QString &mode)
{
    return submit(deviceId, QStringLiteral("set_mode"), QJsonObject{{QStringLiteral("mode"), mode}},
                  QStringLiteral("USER_SET_MODE"));
}

SubmitOutcome ControlService::setLight(const QString &deviceId, bool on)
{
    return submit(deviceId, QStringLiteral("set_light"), QJsonObject{{QStringLiteral("on"), on}},
                  QStringLiteral("USER_SET_LIGHT"));
}

SubmitOutcome ControlService::setMotor(const QString &deviceId, bool on)
{
    return submit(deviceId, QStringLiteral("set_motor"), QJsonObject{{QStringLiteral("on"), on}},
                  QStringLiteral("USER_SET_MOTOR"));
}

SubmitOutcome ControlService::setThresholds(const QString &deviceId, const Thresholds &thresholds)
{
    QString error;
    if (!Thresholds::validate(thresholds, &error)) {
        SubmitOutcome outcome;
        outcome.accepted = false;
        outcome.errorCode = QStringLiteral("INVALID_PARAMS");
        outcome.errorMessage = error;
        return outcome;
    }
    return submit(deviceId, QStringLiteral("set_thresholds"),
                  QJsonObject{{QStringLiteral("thresholds"), thresholds.toJson()}},
                  QStringLiteral("USER_SET_THRESHOLDS"));
}

QVector<ControlLogEntry> ControlService::listControlLogs(int limit) const
{
    return m_deviceRepository->listControlLogs(limit);
}

void ControlService::onCommandFinished(const CommandResult &result)
{
    if (result.command != QStringLiteral("feed")) {
        if (!result.success) {
            const DeviceService::DeviceState state = m_deviceService->state(result.deviceId);
            const bool timeout = result.status == QStringLiteral("timeout");
            const QString type = timeout ? QStringLiteral("command_timeout")
                                         : (result.command == QStringLiteral("refill") ? QStringLiteral("refill_failed")
                                                                                        : QStringLiteral("control_failed"));
            const QString title = timeout ? QStringLiteral("命令应答超时")
                                          : QStringLiteral("%1失败").arg(commandDisplayName(result.command));
            m_alarmService->reportEvent(type, title,
                                        QStringLiteral("%1：%2 [%3] %4（request_id=%5）")
                                            .arg(commandDisplayName(result.command), result.errorMessage,
                                                 result.errorCode, triggerDisplayName(QStringLiteral("qt_manual")),
                                                 result.requestId),
                                        result.deviceId, state.source);
        }
    }
    emit controlLogsChanged();
    emit commandFinished(result);
}

void ControlService::onStateChangedByDevice(const QString &deviceId, const QString &reasonCode,
                                            const QStringList &changed, const QString &source)
{
    const bool autoChange = reasonCode.startsWith(QStringLiteral("AUTO_"));
    const bool localChange = reasonCode.startsWith(QStringLiteral("LOCAL_"));
    if (!autoChange && !localChange)
        return;

    const DeviceService::DeviceState state = m_deviceService->state(deviceId);
    QJsonObject params;
    params.insert(QStringLiteral("changed"), QJsonArray::fromStringList(changed));
    params.insert(QStringLiteral("mode"), state.mode);
    params.insert(QStringLiteral("light_on"), state.lightOn);
    params.insert(QStringLiteral("motor_on"), state.motorOn);
    QJsonObject result;
    result.insert(QStringLiteral("reason_code"), reasonCode);
    result.insert(QStringLiteral("actuator_state"), QJsonObject{{QStringLiteral("mode"), state.mode},
                                                                {QStringLiteral("light_on"), state.lightOn},
                                                                {QStringLiteral("motor_on"), state.motorOn}});

    ControlLogEntry entry;
    entry.deviceId = deviceId;
    entry.command = autoChange ? QStringLiteral("auto_adjust") : QStringLiteral("local_change");
    entry.triggerType = autoChange ? QStringLiteral("auto") : QStringLiteral("local");
    entry.paramsJson = QString::fromUtf8(QJsonDocument(params).toJson(QJsonDocument::Compact));
    entry.reasonCode = reasonCode;
    entry.status = QStringLiteral("completed");
    entry.resultJson = QString::fromUtf8(QJsonDocument(result).toJson(QJsonDocument::Compact));
    entry.source = source;
    entry.createdAt = nowUtcIso();
    entry.completedAt = entry.createdAt;
    m_deviceRepository->insertControlLog(&entry);
    emit controlLogsChanged();
}

void ControlService::onDeviceWentOffline(const QString &deviceId, const QString &reason)
{
    // GPS trackers are not controllable environment devices; their offline state is owned by GpsService.
    if (m_deviceService->isGpsDevice(deviceId))
        return;
    const DeviceService::DeviceState state = m_deviceService->state(deviceId);
    m_alarmService->raiseCondition(QStringLiteral("device_offline:%1").arg(deviceId),
                                   QStringLiteral("device_offline"), QStringLiteral("设备离线"),
                                   QStringLiteral("设备 %1 离线：%2").arg(deviceId, reason),
                                   deviceId, state.source, 0, QStringLiteral("critical"));
}

void ControlService::onDeviceWentOnline(const QString &deviceId)
{
    if (m_deviceService->isGpsDevice(deviceId))
        return;
    m_alarmService->recoverCondition(QStringLiteral("device_offline:%1").arg(deviceId));
}

} // namespace smartpet
