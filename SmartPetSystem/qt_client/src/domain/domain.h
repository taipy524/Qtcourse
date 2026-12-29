#pragma once

#include <QDateTime>
#include <QString>
#include <QVector>

namespace smartpet {

struct ServiceResult
{
    bool ok = false;
    QString error;
    int id = 0;
    static ServiceResult success(int id = 0) { return ServiceResult{true, QString(), id}; }
    static ServiceResult failure(const QString &message) { return ServiceResult{false, message, 0}; }
};

struct Pet
{
    int id = 0;
    QString name;
    QString species;
    QString breed;
    double ageYears = 0.0;
    double weightKg = 0.0;
    QString notes;
    QString createdAt;
    QString updatedAt;
};

struct FeedingPlan
{
    int id = 0;
    int petId = 0;
    QString petName;
    QString planName;
    QString feedTime; // HH:mm (local)
    double amountG = 30.0;
    bool enabled = true;
    QString createdAt;
    QString updatedAt;
};

struct FeedingRecord
{
    int id = 0;
    int petId = 0;
    bool hasPet = false;
    QString petName;
    int planId = 0;
    bool hasPlan = false;
    QString planName;
    QString scheduledDate;
    QString triggerType; // manual | scheduled
    QString requestId;
    double plannedWeightG = 0.0;
    double actualWeightG = 0.0;
    bool hasActualWeight = false;
    QString status; // pending | executing | completed | failed | timeout
    QString source;
    QString failureCode;
    QString failureMessage;
    QString occurredAt;
    QString createdAt;
    QString updatedAt;
};

struct FeederState
{
    QString deviceId;
    double capacityG = 0.0;
    double stockG = 0.0;
    double lowThresholdG = 80.0;
    QString source;
    QString updatedAt;
};

struct EnvSample
{
    int id = 0;
    QString deviceId;
    double temperatureC = 0.0;
    double humidityPct = 0.0;
    double lightLux = 0.0;
    QString deviceTimestamp;
    QString receivedAt;
    QString source;
};

// A persisted valid GPS sample (gps_location only stores valid == true rows).
struct GpsSample
{
    int id = 0;
    QString deviceId;
    bool valid = true;
    double latitude = 0.0;
    double longitude = 0.0;
    QString deviceTimestamp;
    QString receivedAt;
    QString source;
};

// Runtime state maintained by GpsService for one gps_tracker device.
struct GpsDeviceState
{
    QString deviceId;
    QString deviceName;
    bool transportConnected = false;
    bool online = false;
    QString fixStatus = QStringLiteral("unavailable"); // fixed | searching | no_fix | unavailable
    bool valid = false;                                // current realtime fix only
    double latitude = 0.0;                             // meaningful only when valid == true
    double longitude = 0.0;                            // meaningful only when valid == true
    bool hasLastValid = false;                         // history restored from DB or latest valid sample
    double lastValidLatitude = 0.0;
    double lastValidLongitude = 0.0;
    QString lastValidReceivedAt;
    QString lastValidDeviceTimestamp;
    QString lastMessageAt;
    QString lastError;
    QString source;
    QString updatedAt;
};

struct ControlLogEntry
{
    int id = 0;
    QString deviceId;
    QString requestId;
    QString command;
    QString triggerType;
    QString paramsJson;
    QString reasonCode;
    QString status;
    QString createdAt;
    QString completedAt;
    QString resultJson;
    QString errorCode;
    QString errorMessage;
    QString source;
};

struct DeviceLogEntry
{
    int id = 0;
    QString deviceId;
    QString direction;
    QString category;
    QString level;
    QString msgType;
    QString requestId;
    QString summary;
    QString rawJson;
    QString createdAt;
};

struct AlarmRecord
{
    int id = 0;
    QString deviceId;
    int petId = 0;
    QString alarmType;
    QString severity;
    QString title;
    QString message;
    QString dedupeKey;
    bool isActive = false;
    QString processStatus; // unhandled | acknowledged | processed
    QString occurredAt;
    QString recoveredAt;
    QString acknowledgedAt;
    QString processedAt;
    QString handleNote;
    QString source;
};

struct AlarmFilter
{
    QString alarmType;
    QString processStatus;
    int activeFilter = -1; // -1 all, 1 active, 0 recovered
    QString fromUtc;
    QString toUtc;
    int limit = 500;
};

struct DeviceLogFilter
{
    QString category;
    QString level;
    int limit = 300;
};

struct FeedingStats
{
    int completedCount = 0;
    int failedCount = 0;
    double totalActualG = 0.0;
    int scheduledAttempts = 0;
    int scheduledCompleted = 0;
    int manualCompleted = 0;
};

struct EnvStats
{
    int count = 0;
    double minTemp = 0.0;
    double maxTemp = 0.0;
    double avgTemp = 0.0;
    double minHumidity = 0.0;
    double maxHumidity = 0.0;
    double avgHumidity = 0.0;
    double minLight = 0.0;
    double maxLight = 0.0;
    double avgLight = 0.0;
};

bool isGpsTrackerRole(const QString &role);
bool isEnvironmentRole(const QString &role);
QString sourceDisplayName(const QString &source);
QString deviceRoleDisplayName(const QString &role);
QString gpsStatusDisplayName(const QString &status);
QString commandDisplayName(const QString &command);
QString triggerDisplayName(const QString &trigger);
QString commandStatusDisplayName(const QString &status);
QString feedingStatusDisplayName(const QString &status);
QString alarmTypeDisplayName(const QString &type);
QString processStatusDisplayName(const QString &status);
QString directionDisplayName(const QString &direction);
QString logCategoryDisplayName(const QString &category);
QString actuatorReasonDisplayName(const QString &reason);

} // namespace smartpet
