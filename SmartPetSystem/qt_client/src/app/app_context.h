#pragma once

#include "alarm_service.h"
#include "command_manager.h"
#include "control_service.h"
#include "database.h"
#include "device_service.h"
#include "environment_service.h"
#include "feeding_service.h"
#include "gps_service.h"
#include "pet_service.h"

#include <QObject>

namespace smartpet {

struct AppOptions
{
    QString dataDir;
    QString listenHost = QStringLiteral("192.168.43.4");
    quint16 listenPort = 45678;
    int heartbeatTimeoutMs = 6000;
    int telemetryStaleMs = 5000;
    int controlTimeoutMs = 3000;
    int feedingTimeoutMs = 5000;
    bool autoListen = true;
    bool startScheduler = true;
    bool closeStaleAlarms = true;
};

class AppContext : public QObject
{
    Q_OBJECT
public:
    explicit AppContext(const AppOptions &options, QObject *parent = nullptr);
    ~AppContext() override;

    bool initialize(QString *error = nullptr);
    const AppOptions &options() const { return m_options; }
    QString databasePath() const;
    QString startupWarning() const { return m_startupWarning; }

    DatabaseManager *database() const { return m_database; }
    AlarmService *alarmService() const { return m_alarmService; }
    DeviceService *deviceService() const { return m_deviceService; }
    GpsService *gpsService() const { return m_gpsService; }
    CommandManager *commandManager() const { return m_commandManager; }
    EnvironmentService *environmentService() const { return m_environmentService; }
    ControlService *controlService() const { return m_controlService; }
    FeedingService *feedingService() const { return m_feedingService; }
    PetService *petService() const { return m_petService; }
    DeviceServer *deviceServer() const { return m_deviceServer; }

private:
    AppOptions m_options;
    QString m_startupWarning;

    DatabaseManager *m_database = nullptr;
    DeviceServer *m_deviceServer = nullptr;
    DeviceRepository *m_deviceRepository = nullptr;
    GpsRepository *m_gpsRepository = nullptr;
    FeedingRepository *m_feedingRepository = nullptr;
    PetRepository *m_petRepository = nullptr;
    EnvironmentRepository *m_environmentRepository = nullptr;
    AlarmRepository *m_alarmRepository = nullptr;
    SettingsRepository *m_settingsRepository = nullptr;

    AlarmService *m_alarmService = nullptr;
    DeviceService *m_deviceService = nullptr;
    GpsService *m_gpsService = nullptr;
    CommandManager *m_commandManager = nullptr;
    EnvironmentService *m_environmentService = nullptr;
    ControlService *m_controlService = nullptr;
    FeedingService *m_feedingService = nullptr;
    PetService *m_petService = nullptr;
};

} // namespace smartpet
