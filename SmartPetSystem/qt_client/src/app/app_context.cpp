#include "app_context.h"

#include "environment_repository.h"
#include "feeding_repository.h"
#include "pet_repository.h"
#include "device_repository.h"
#include "gps_repository.h"
#include "alarm_repository.h"
#include "settings_repository.h"

#include <QDir>

namespace smartpet {

AppContext::AppContext(const AppOptions &options, QObject *parent)
    : QObject(parent)
    , m_options(options)
    , m_database(new DatabaseManager(this))
    , m_deviceServer(new DeviceServer(this))
    , m_deviceRepository(new DeviceRepository(m_database))
    , m_gpsRepository(new GpsRepository(m_database))
    , m_feedingRepository(new FeedingRepository(m_database))
    , m_petRepository(new PetRepository(m_database))
    , m_environmentRepository(new EnvironmentRepository(m_database))
    , m_alarmRepository(new AlarmRepository(m_database))
    , m_settingsRepository(new SettingsRepository(m_database))
    , m_alarmService(new AlarmService(m_alarmRepository, this))
    , m_deviceService(new DeviceService(m_deviceServer, m_deviceRepository, this))
    , m_gpsService(new GpsService(m_gpsRepository, m_deviceService, this))
    , m_commandManager(new CommandManager(m_deviceService, m_deviceRepository, this))
    , m_environmentService(new EnvironmentService(m_environmentRepository, m_deviceService, m_alarmService, this))
    , m_controlService(new ControlService(m_deviceService, m_commandManager, m_deviceRepository, m_alarmService, this))
    , m_feedingService(new FeedingService(m_feedingRepository, m_petRepository, m_settingsRepository,
                                          m_deviceService, m_alarmService, m_commandManager, this))
    , m_petService(new PetService(m_petRepository, this))
{
    m_deviceService->setHeartbeatTimeoutMs(m_options.heartbeatTimeoutMs);
    m_environmentService->setStaleTimeoutMs(m_options.telemetryStaleMs);
    m_commandManager->setControlTimeoutMs(m_options.controlTimeoutMs);
    m_commandManager->setFeedingTimeoutMs(m_options.feedingTimeoutMs);
    connect(m_petService, &PetService::petsChanged, m_feedingService, &FeedingService::refreshAfterPetChange);
}

AppContext::~AppContext()
{
    if (m_feedingService)
        m_feedingService->stopScheduler();
    if (m_deviceServer)
        m_deviceServer->stop();
    if (m_database)
        m_database->close();
}

bool AppContext::initialize(QString *error)
{
    const QString dir = m_options.dataDir.isEmpty() ? QDir::currentPath() : m_options.dataDir;
    if (!QDir().mkpath(dir)) {
        const QString message = QStringLiteral("无法创建应用数据目录: %1").arg(dir);
        if (error)
            *error = message;
        return false;
    }
    QString dbError;
    if (!m_database->open(QDir(dir).filePath(QStringLiteral("smartpet.db")), &dbError)
        || !m_database->initializeSchema(&dbError)
        || !m_database->migrateSchema(&dbError)) {
        if (error)
            *error = dbError;
        return false;
    }

    m_deviceService->loadPersistedDevices();
    m_gpsService->reload();
    if (m_options.closeStaleAlarms)
        m_alarmService->closeConditionsFromPreviousSession();
    m_feedingService->refreshLowStock();

    if (m_options.autoListen) {
        QString listenError;
        if (!m_deviceService->startListening(m_options.listenHost, m_options.listenPort, &listenError))
            m_startupWarning = listenError;
    }
    if (m_options.startScheduler)
        m_feedingService->startScheduler();
    return true;
}

QString AppContext::databasePath() const
{
    return m_database->databasePath();
}

} // namespace smartpet
