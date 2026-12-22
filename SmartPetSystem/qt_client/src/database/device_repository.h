#pragma once

#include "database.h"
#include "domain.h"
#include "protocol.h"

namespace smartpet {

struct PersistedDeviceState
{
    QString deviceId;
    QString deviceName;
    QString role;
    bool transportConnected = false;
    bool online = false;
    DeviceSnapshot snapshot;
    QString lastHeartbeatAt;
    QString lastTelemetryAt;
    QString lastError;
    QString source;
    QString updatedAt;
};

class DeviceRepository
{
public:
    explicit DeviceRepository(DatabaseManager *db);

    bool saveDeviceState(const PersistedDeviceState &state, QString *error = nullptr);
    QVector<PersistedDeviceState> loadDeviceStates(QString *error = nullptr) const;

    int insertDeviceLog(DeviceLogEntry *entry, QString *error = nullptr);
    QVector<DeviceLogEntry> listDeviceLogs(const DeviceLogFilter &filter, QString *error = nullptr) const;

    int insertControlLog(ControlLogEntry *entry, QString *error = nullptr);
    bool updateControlLog(int id, const QString &status, const QString &resultJson,
                          const QString &errorCode, const QString &errorMessage,
                          const QString &completedAt, const QString &reasonCode = QString(),
                          QString *error = nullptr);
    QVector<ControlLogEntry> listControlLogs(int limit, QString *error = nullptr) const;

private:
    DatabaseManager *m_db = nullptr;
};

} // namespace smartpet
