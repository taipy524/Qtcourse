#pragma once

#include "alarm_service.h"
#include "command_manager.h"
#include "device_repository.h"
#include "device_service.h"

#include <QObject>

namespace smartpet {

class ControlService : public QObject
{
    Q_OBJECT
public:
    ControlService(DeviceService *deviceService, CommandManager *commandManager,
                   DeviceRepository *deviceRepository, AlarmService *alarmService,
                   QObject *parent = nullptr);

    SubmitOutcome setMode(const QString &deviceId, const QString &mode);
    SubmitOutcome setLight(const QString &deviceId, bool on);
    SubmitOutcome setMotor(const QString &deviceId, bool on);
    SubmitOutcome setThresholds(const QString &deviceId, const Thresholds &thresholds);
    QVector<ControlLogEntry> listControlLogs(int limit = 200) const;

signals:
    void controlLogsChanged();
    void commandFinished(const smartpet::CommandResult &result);

private slots:
    void onCommandFinished(const smartpet::CommandResult &result);
    void onStateChangedByDevice(const QString &deviceId, const QString &reasonCode,
                                const QStringList &changed, const QString &source);
    void onDeviceWentOffline(const QString &deviceId, const QString &reason);
    void onDeviceWentOnline(const QString &deviceId);

private:
    SubmitOutcome submit(const QString &deviceId, const QString &command, const QJsonObject &params,
                         const QString &reasonCode);

    DeviceService *m_deviceService = nullptr;
    CommandManager *m_commandManager = nullptr;
    DeviceRepository *m_deviceRepository = nullptr;
    AlarmService *m_alarmService = nullptr;
};

} // namespace smartpet
