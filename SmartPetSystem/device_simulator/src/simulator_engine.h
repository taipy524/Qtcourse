#pragma once

#include "protocol.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QRandomGenerator>
#include <QSet>
#include <QTimer>

namespace smartpet {

struct SimulatorConfig
{
    QString deviceId = QStringLiteral("sim-hub-001");
    QString deviceName = QStringLiteral("智能宠物模拟设备");
    QString role = QStringLiteral("all_in_one");
    QString model = QStringLiteral("Virtual Pet Hub (Stage 1)");
    QString firmwareVersion = QStringLiteral("1.0.0-sim");
    QString source = QStringLiteral("simulation");

    double capacityG = 500.0;
    double initialStockG = 350.0;
    double baseTemperatureC = 24.0;
    double baseHumidityPct = 52.0;
    double baseLightLux = 320.0;

    int telemetryIntervalMs = 1000;
    int heartbeatIntervalMs = 2000;
    quint32 randomSeed = 20261222;

    bool persistState = false;
    QString stateFilePath;
};

class SimulatorEngine : public QObject
{
    Q_OBJECT
public:
    enum class FailMode { None, Next, Always };
    Q_ENUM(FailMode)

    explicit SimulatorEngine(const SimulatorConfig &config = SimulatorConfig(), QObject *parent = nullptr);

    const SimulatorConfig &config() const { return m_config; }
    QString deviceId() const { return m_config.deviceId; }
    bool transportActive() const { return m_transportActive; }
    QString mode() const { return m_mode; }
    bool lightOn() const { return m_lightOn; }
    bool motorOn() const { return m_motorOn; }
    double stockG() const { return m_stockG; }
    double capacityG() const { return m_capacityG; }
    const Thresholds &thresholds() const { return m_thresholds; }
    DeviceSnapshot snapshot() const;
    bool heartbeatPaused() const { return m_heartbeatPaused; }
    int commandDelayMs() const { return m_commandDelayMs; }
    FailMode failMode() const { return m_failMode; }
    bool abnormalTelemetry() const { return m_abnormalTelemetry; }

    void onTransportConnected();
    void onTransportDisconnected();
    void handleIncomingFrame(const QByteArray &frame);

    void setHeartbeatPaused(bool paused);
    void setCommandDelayMs(int delayMs);
    void setFailMode(FailMode mode);
    void setAbnormalTelemetry(bool enabled);
    void setOverrideEnabled(bool enabled);
    void setOverrideValues(double temperatureC, double humidityPct, double lightLux);
    void setBaseValues(double temperatureC, double humidityPct, double lightLux);
    void sendTelemetryNow();
    void resetState();
    void resetRandom(quint32 seed);

signals:
    void outboundMessage(const QJsonObject &message);
    void logLine(const QString &direction, const QString &text, bool isError);
    void stateChanged();
    void transportActiveChanged(bool active);
    void heartbeatPausedChanged(bool paused);
    void failModeChanged(smartpet::SimulatorEngine::FailMode mode);
    void faultFlagChanged();
    void overrideEnabledChanged(bool enabled);
    void telemetryGenerated(double temperatureC, double humidityPct, double lightLux, bool abnormal);

private slots:
    void sendHeartbeat();

private:
    QJsonObject makeMessage(const QString &msgType, const QJsonObject &payload,
                            const QString &requestId = QString(), const QString &source = QString());
    void sendHello();
    void sendStatus(const QString &reasonCode, const QStringList &changed);
    void sendTelemetry();
    void evaluateAuto(double temperatureC, double humidityPct, double lightLux);
    void executeCommand(const QString &requestId, const QString &command, const QJsonObject &params);
    void sendAck(const QString &requestId, const QString &command, bool success, const QString &status,
                 const QString &errorCode, const QString &errorMessage,
                 const QJsonObject &result, const QString &source = QString());
    QJsonObject makeAck(const QString &requestId, const QString &command, bool success, const QString &status,
                        const QString &errorCode, const QString &errorMessage,
                        const QJsonObject &result, const QString &source = QString());
    bool loadPersistedState();
    void saveState();
    void clearPendingCommands();
    QString stateSummary() const;

    SimulatorConfig m_config;
    bool m_transportActive = false;
    bool m_heartbeatPaused = false;
    bool m_abnormalTelemetry = false;
    bool m_overrideEnabled = false;
    double m_overrideTemp = 24.0;
    double m_overrideHumidity = 50.0;
    double m_overrideLight = 300.0;
    int m_commandDelayMs = 0;
    FailMode m_failMode = FailMode::None;

    QString m_mode = QStringLiteral("auto");
    bool m_lightOn = false;
    bool m_motorOn = false;
    Thresholds m_thresholds;
    double m_capacityG = 500.0;
    double m_stockG = 350.0;

    double m_currentTemp = 24.0;
    double m_currentHumidity = 52.0;
    double m_currentLight = 320.0;

    qint64 m_seq = 0;
    QTimer *m_heartbeatTimer = nullptr;
    QTimer *m_telemetryTimer = nullptr;
    QRandomGenerator m_rng;

    QSet<QString> m_pendingRequests;
    QHash<QString, QTimer *> m_pendingTimers;
    QHash<QString, QJsonObject> m_ackCache;
};

} // namespace smartpet
