#pragma once

#include <QJsonObject>
#include <QString>
#include <QStringList>

namespace smartpet {

constexpr int DefaultTcpPort = 45678;
constexpr int MaxFrameBytes = 64 * 1024;
constexpr int DefaultHeartbeatIntervalMs = 2000;
constexpr int DefaultHeartbeatTimeoutMs = 6000;
constexpr int DefaultTelemetryStaleMs = 5000;
constexpr int DefaultCommandTimeoutMs = 3000;
constexpr int DefaultFeedingTimeoutMs = 5000;

const QString &protocolVersion();
QString simulationSource();
QString hardwareSource();
bool isKnownSource(const QString &source);

QString makeRequestId();

struct Thresholds
{
    double tempLowC = 10.0;
    double tempHighC = 30.0;
    double tempHysteresisC = 1.0;
    double humidityLowPct = 25.0;
    double humidityHighPct = 70.0;
    double humidityHysteresisPct = 5.0;
    double lightOnBelowLux = 150.0;
    double lightOffAboveLux = 300.0;

    QJsonObject toJson() const;
    static bool fromJson(const QJsonObject &object, Thresholds *out, QString *error = nullptr);
    static bool validate(const Thresholds &value, QString *error = nullptr);
};

// Authoritative device state snapshot carried by hello / ack / status messages.
struct DeviceSnapshot
{
    QString mode = QStringLiteral("manual"); // auto | manual
    bool lightOn = false;
    bool motorOn = false;
    Thresholds thresholds;
    bool hasFeeder = false;
    double feederCapacityG = 0.0;
    double feederStockG = 0.0;
    // Optional feeder-only auto mode (stock below threshold triggers automatic refill).
    bool feederAutoMode = false;
    double feederAutoThresholdG = 0.0;
    double feederAutoAddG = 0.0;

    QJsonObject toJson() const;
    static bool fromJson(const QJsonObject &object, DeviceSnapshot *out, QString *error = nullptr);
};

struct TelemetryData
{
    double temperatureC = 0.0;
    double humidityPct = 0.0;
    double lightLux = 0.0;
};

// GPS fix payload carried by msg_type="gps" (decimal degrees, WGS84-style).
struct GpsData
{
    bool valid = false;          // true only for status == "fixed"
    QString status;              // fixed | searching | no_fix | unavailable
    double latitude = 0.0;       // decimal degrees [-90, 90], valid only if valid
    double longitude = 0.0;      // decimal degrees [-180, 180], valid only if valid
    bool hasAltitudeM = false;   // optional; absent/null means not provided
    double altitudeM = 0.0;
    bool hasSatellites = false;  // optional; absent/null means not provided
    int satellites = 0;
};

struct AckData
{
    QString command;
    bool success = false;
    QString status;
    QString errorCode;
    QString errorMessage;
    QJsonObject result;
    DeviceSnapshot state;
};

struct StatusData
{
    DeviceSnapshot state;
    QString reasonCode;
    QStringList changed;
};

bool validateHelloPayload(const QJsonObject &payload, QString *error = nullptr);
bool validateTelemetryPayload(const QJsonObject &payload, TelemetryData *out = nullptr, QString *error = nullptr);
bool validateGpsPayload(const QJsonObject &payload, GpsData *out = nullptr, QString *error = nullptr);
bool validateAckPayload(const QJsonObject &payload, AckData *out = nullptr, QString *error = nullptr);
bool validateStatusPayload(const QJsonObject &payload, StatusData *out = nullptr, QString *error = nullptr);
bool validateEventPayload(const QJsonObject &payload, QString *error = nullptr);
bool validateCommandPayload(const QJsonObject &payload, QString *error = nullptr);

QJsonObject buildCommandPayload(const QString &command, const QJsonObject &params);
QJsonObject makeDeviceMessage(const QString &deviceId, const QString &msgType, qint64 seq,
                              const QString &source, const QJsonObject &payload,
                              const QString &requestId = QString(),
                              const QString &timestamp = QString());
QJsonObject makeCommandMessage(const QString &deviceId, const QString &requestId,
                               const QString &command, const QJsonObject &params,
                               const QString &timestamp = QString());

} // namespace smartpet
