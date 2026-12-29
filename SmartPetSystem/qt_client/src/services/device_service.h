#pragma once

#include "device_repository.h"
#include "device_server.h"
#include "domain.h"
#include "protocol.h"

#include <QDateTime>
#include <QHash>
#include <QObject>
#include <QTimer>

namespace smartpet {

class DeviceService : public QObject
{
    Q_OBJECT
public:
    struct DeviceState
    {
        QString deviceId;
        QString deviceName;
        QString role = QStringLiteral("all_in_one");
        bool transportConnected = false;
        bool online = false;
        QString mode = QStringLiteral("manual");
        bool lightOn = false;
        bool motorOn = false;
        Thresholds thresholds;
        bool hasFeeder = false;
        double feederCapacityG = 0.0;
        double feederStockG = 0.0;
        bool feederAutoMode = false;
        double feederAutoThresholdG = 0.0;
        double feederAutoAddG = 0.0;
        QString source = QStringLiteral("simulation");
        QString lastHeartbeatAt;
        QString lastTelemetryAt;
        QString lastGpsAt;
        QString lastError;
        QString lastReason;
        QString updatedAt;
        QString clientAddress;
    };

    DeviceService(DeviceServer *server, DeviceRepository *repository, QObject *parent = nullptr);

    void loadPersistedDevices();
    void setHeartbeatTimeoutMs(int timeoutMs) { m_heartbeatTimeoutMs = timeoutMs; }
    int heartbeatTimeoutMs() const { return m_heartbeatTimeoutMs; }

    bool hasDevice() const { return !m_primaryDeviceId.isEmpty() && m_states.contains(m_primaryDeviceId); }
    QString primaryDeviceId() const { return m_primaryDeviceId; }
    QStringList deviceIds() const { return m_states.keys(); }
    bool hasDevice(const QString &deviceId) const { return m_states.contains(deviceId); }
    bool isGpsDevice(const QString &deviceId) const;
    QStringList gpsDeviceIds() const;
    DeviceState state(const QString &deviceId) const { return m_states.value(deviceId); }
    DeviceState primaryState() const { return state(m_primaryDeviceId); }
    bool isOnline(const QString &deviceId) const;
    bool isTransportConnected(const QString &deviceId) const;
    bool isPrimaryOnline() const { return isOnline(m_primaryDeviceId); }
    QDateTime lastHeartbeatReceivedUtc(const QString &deviceId) const { return m_lastHeartbeatReceived.value(deviceId); }
    QDateTime lastTelemetryReceivedUtc(const QString &deviceId) const { return m_lastTelemetryReceived.value(deviceId); }

    bool sendCommand(const QString &deviceId, const QString &requestId, const QString &command,
                     const QJsonObject &params, QString *error = nullptr);
    bool applySnapshot(const QString &deviceId, const DeviceSnapshot &snapshot, const QString &source,
                       const QString &reasonCode, const QStringList &changed, bool externalStatusChange);
    void setDeviceError(const QString &deviceId, const QString &error);

    bool startListening(const QString &host, quint16 port, QString *error = nullptr);
    void stopListening();
    bool isListening() const;
    QString listenEndpoint() const;

    void logSystem(const QString &category, const QString &level, const QString &summary,
                   const QString &deviceId = QString());
    QVector<DeviceLogEntry> listLogs(const DeviceLogFilter &filter, QString *error = nullptr) const;
    QVector<ControlLogEntry> listControlLogs(int limit, QString *error = nullptr) const;

signals:
    void devicesChanged();
    void primaryDeviceChanged(const QString &deviceId);
    void deviceStateChanged(const QString &deviceId);
    void logsChanged();
    void listeningChanged(bool listening, const QString &endpoint);

    void telemetryAccepted(const QString &deviceId, const smartpet::TelemetryData &data,
                           const QString &deviceTimestamp, const QString &source, const QString &receivedAt);
    void telemetryRejected(const QString &deviceId, const QString &error, const QString &source);
    void gpsMessageReceived(const QString &deviceId, const smartpet::GpsData &data, const QString &source,
                            const QString &receivedAt, const QString &rawTimestamp);
    void gpsMessageRejected(const QString &deviceId, const QString &error, const QString &source);
    void sensorAnomalyReported(const QString &deviceId, bool active, const QString &message, const QString &source);
    void ackReceived(const QString &deviceId, const QString &requestId, const QJsonObject &payload, const QString &source);
    void stateChangedByDevice(const QString &deviceId, const QString &reasonCode, const QStringList &changed, const QString &source);
    void deviceWentOnline(const QString &deviceId);
    void deviceWentOffline(const QString &deviceId, const QString &reason);
    void deviceTransportLost(const QString &deviceId);
    void commandFrameSent(const QString &deviceId, const QString &requestId, const QJsonObject &root);

private slots:
    void onConnectionOpened(quint64 connId, const QString &peer);
    void onConnectionClosed(quint64 connId);
    void onMessageReceived(quint64 connId, const QString &peer, const QJsonObject &root, const QByteArray &rawFrame);
    void onFrameRejected(quint64 connId, const QString &peer, const QByteArray &rawFrame,
                         const QString &errorCode, const QString &error);
    void checkHeartbeats();

private:
    void handleHello(quint64 connId, const QJsonObject &root);
    void persistState(const QString &deviceId);
    void insertLog(DeviceLogEntry entry);
    void setOnline(const QString &deviceId, bool online, const QString &reason, bool notify);
    static QString reverseFindDevice(const QHash<QString, quint64> &deviceToConn, quint64 connId);

    DeviceServer *m_server = nullptr;
    DeviceRepository *m_repository = nullptr;
    QTimer *m_heartbeatTimer = nullptr;
    int m_heartbeatTimeoutMs = 6000;

    QHash<QString, DeviceState> m_states;
    QHash<quint64, QString> m_connToDevice;
    QHash<QString, quint64> m_deviceToConn;
    QHash<quint64, qint64> m_lastSeq;
    QHash<QString, QDateTime> m_lastHeartbeatReceived;
    QHash<QString, QDateTime> m_lastTelemetryReceived;
    QString m_primaryDeviceId;
};

} // namespace smartpet
