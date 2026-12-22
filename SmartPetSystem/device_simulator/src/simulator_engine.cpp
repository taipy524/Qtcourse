#include "simulator_engine.h"

#include "auto_policy.h"
#include "protocol_codec.h"
#include "time_utils.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <cmath>

namespace smartpet {

SimulatorEngine::SimulatorEngine(const SimulatorConfig &config, QObject *parent)
    : QObject(parent)
    , m_config(config)
    , m_rng(config.randomSeed)
{
    m_capacityG = config.capacityG;
    m_stockG = config.initialStockG;
    m_currentTemp = config.baseTemperatureC;
    m_currentHumidity = config.baseHumidityPct;
    m_currentLight = config.baseLightLux;
    m_overrideTemp = config.baseTemperatureC;
    m_overrideHumidity = config.baseHumidityPct;
    m_overrideLight = config.baseLightLux;

    m_heartbeatTimer = new QTimer(this);
    m_heartbeatTimer->setInterval(config.heartbeatIntervalMs);
    connect(m_heartbeatTimer, &QTimer::timeout, this, &SimulatorEngine::sendHeartbeat);

    m_telemetryTimer = new QTimer(this);
    m_telemetryTimer->setInterval(config.telemetryIntervalMs);
    connect(m_telemetryTimer, &QTimer::timeout, this, &SimulatorEngine::sendTelemetryNow);

    if (m_config.persistState)
        loadPersistedState();
}

DeviceSnapshot SimulatorEngine::snapshot() const
{
    DeviceSnapshot value;
    value.mode = m_mode;
    value.lightOn = m_lightOn;
    value.motorOn = m_motorOn;
    value.thresholds = m_thresholds;
    value.hasFeeder = m_config.role == QStringLiteral("all_in_one") || m_config.role == QStringLiteral("feeder");
    value.feederCapacityG = value.hasFeeder ? m_capacityG : 0.0;
    value.feederStockG = value.hasFeeder ? m_stockG : 0.0;
    return value;
}

QString SimulatorEngine::stateSummary() const
{
    return QStringLiteral("mode=%1 light=%2 motor=%3 stock=%4/%5 temp=%6 hum=%7 lux=%8")
        .arg(m_mode)
        .arg(m_lightOn ? QStringLiteral("on") : QStringLiteral("off"))
        .arg(m_motorOn ? QStringLiteral("on") : QStringLiteral("off"))
        .arg(m_stockG, 0, 'f', 1)
        .arg(m_capacityG, 0, 'f', 1)
        .arg(m_currentTemp, 0, 'f', 1)
        .arg(m_currentHumidity, 0, 'f', 1)
        .arg(m_currentLight, 0, 'f', 1);
}

QJsonObject SimulatorEngine::makeMessage(const QString &msgType, const QJsonObject &payload,
                                         const QString &requestId, const QString &source)
{
    ++m_seq;
    return makeDeviceMessage(m_config.deviceId, msgType, m_seq,
                             source.isEmpty() ? m_config.source : source, payload, requestId, nowUtcIso());
}

void SimulatorEngine::onTransportConnected()
{
    if (m_transportActive)
        return;
    m_transportActive = true;
    m_seq = 0;
    m_pendingRequests.clear();
    m_ackCache.clear();
    clearPendingCommands();
    emit transportActiveChanged(true);
    emit logLine(QStringLiteral("SYS"), QStringLiteral("TCP 已连接，开始握手"), false);

    sendHello();
    m_heartbeatTimer->start();
    m_telemetryTimer->start();
    emit logLine(QStringLiteral("TX"), QStringLiteral("hello seq=1; %1").arg(stateSummary()), false);
}

void SimulatorEngine::onTransportDisconnected()
{
    if (!m_transportActive)
        return;
    m_transportActive = false;
    m_heartbeatTimer->stop();
    m_telemetryTimer->stop();
    clearPendingCommands();
    m_pendingRequests.clear();
    m_ackCache.clear();
    emit transportActiveChanged(false);
    emit logLine(QStringLiteral("SYS"), QStringLiteral("TCP 连接已断开；已取消未完成命令并清空本会话去重缓存"), false);
}

void SimulatorEngine::clearPendingCommands()
{
    for (QTimer *timer : m_pendingTimers) {
        if (timer) {
            timer->stop();
            timer->deleteLater();
        }
    }
    m_pendingTimers.clear();
}

void SimulatorEngine::sendHello()
{
    QJsonObject payload;
    payload.insert(QStringLiteral("device_name"), m_config.deviceName);
    payload.insert(QStringLiteral("role"), m_config.role);
    payload.insert(QStringLiteral("model"), m_config.model);
    payload.insert(QStringLiteral("firmware_version"), m_config.firmwareVersion);
    payload.insert(QStringLiteral("heartbeat_interval_ms"), m_config.heartbeatIntervalMs);
    payload.insert(QStringLiteral("capabilities"), QJsonArray{
        QStringLiteral("telemetry"), QStringLiteral("heartbeat"), QStringLiteral("light"),
        QStringLiteral("motor"), QStringLiteral("mode"), QStringLiteral("thresholds"),
        QStringLiteral("feeder")
    });
    payload.insert(QStringLiteral("state"), snapshot().toJson());
    emit outboundMessage(makeMessage(QStringLiteral("hello"), payload));
}

void SimulatorEngine::sendHeartbeat()
{
    if (!m_transportActive || m_heartbeatPaused)
        return;
    QJsonObject payload;
    payload.insert(QStringLiteral("uptime_ms"), 0);
    emit outboundMessage(makeMessage(QStringLiteral("heartbeat"), payload));
}

void SimulatorEngine::sendStatus(const QString &reasonCode, const QStringList &changed)
{
    if (!m_transportActive)
        return;
    QJsonObject payload;
    payload.insert(QStringLiteral("reason_code"), reasonCode);
    payload.insert(QStringLiteral("changed"), QJsonArray::fromStringList(changed));
    payload.insert(QStringLiteral("state"), snapshot().toJson());
    const QJsonObject message = makeMessage(QStringLiteral("status"), payload);
    emit outboundMessage(message);
    emit logLine(QStringLiteral("TX"), QStringLiteral("status %1 changed=[%2] %3")
                                          .arg(reasonCode, changed.join(QStringLiteral(",")), stateSummary()), false);
}

void SimulatorEngine::sendTelemetryNow()
{
    if (!m_transportActive)
        return;
    sendTelemetry();
}

void SimulatorEngine::sendTelemetry()
{
    if (!m_transportActive)
        return;

    QJsonObject payload;
    if (m_abnormalTelemetry) {
        payload.insert(QStringLiteral("temperature_c"), 999.0);
        payload.insert(QStringLiteral("humidity_pct"), 50.0);
        payload.insert(QStringLiteral("light_lux"), 200.0);
        emit outboundMessage(makeMessage(QStringLiteral("telemetry"), payload));
        emit telemetryGenerated(999.0, 50.0, 200.0, true);
        emit logLine(QStringLiteral("TX"), QStringLiteral("telemetry [异常注入] temperature_c=999.0"), true);
        return;
    }

    if (m_overrideEnabled) {
        m_currentTemp = m_overrideTemp;
        m_currentHumidity = m_overrideHumidity;
        m_currentLight = m_overrideLight;
    } else {
        auto step = [this](double current, double base, double noise, double minValue, double maxValue) {
            const double drift = (base - current) * 0.25;
            const double randomPart = (m_rng.generateDouble() * 2.0 - 1.0) * noise;
            return qBound(minValue, current + drift + randomPart, maxValue);
        };
        m_currentTemp = step(m_currentTemp, m_config.baseTemperatureC, 0.25,
                             m_config.baseTemperatureC - 5.0, m_config.baseTemperatureC + 5.0);
        m_currentHumidity = step(m_currentHumidity, m_config.baseHumidityPct, 0.6,
                                 m_config.baseHumidityPct - 8.0, m_config.baseHumidityPct + 8.0);
        m_currentLight = step(m_currentLight, m_config.baseLightLux, 12.0, 0.0,
                              qMax(0.0, m_config.baseLightLux + 120.0));
    }

    payload.insert(QStringLiteral("temperature_c"), std::round(m_currentTemp * 10.0) / 10.0);
    payload.insert(QStringLiteral("humidity_pct"), std::round(m_currentHumidity * 10.0) / 10.0);
    payload.insert(QStringLiteral("light_lux"), std::round(m_currentLight));
    emit outboundMessage(makeMessage(QStringLiteral("telemetry"), payload));
    emit telemetryGenerated(payload.value(QStringLiteral("temperature_c")).toDouble(),
                            payload.value(QStringLiteral("humidity_pct")).toDouble(),
                            payload.value(QStringLiteral("light_lux")).toDouble(), false);

    if (m_mode == QStringLiteral("auto"))
        evaluateAuto(m_currentTemp, m_currentHumidity, m_currentLight);
}

void SimulatorEngine::evaluateAuto(double temperatureC, double humidityPct, double lightLux)
{
    const AutoDecision decision = AutoPolicy::evaluate(m_lightOn, m_motorOn, temperatureC, humidityPct, lightLux, m_thresholds);
    if (decision.lightChanged) {
        m_lightOn = decision.lightOn;
        saveState();
        emit stateChanged();
        const QString reason = m_lightOn ? QStringLiteral("AUTO_LIGHT_ON_LOW_LUX")
                                         : QStringLiteral("AUTO_LIGHT_OFF_RECOVERED");
        emit logLine(QStringLiteral("SYS"), QStringLiteral("自动策略: %1").arg(reason), false);
        sendStatus(reason, QStringList{QStringLiteral("light_on")});
    }
    if (decision.motorChanged) {
        m_motorOn = decision.motorOn;
        saveState();
        emit stateChanged();
        const QString reason = m_motorOn ? QStringLiteral("AUTO_MOTOR_ON_ENV_HIGH")
                                         : QStringLiteral("AUTO_MOTOR_OFF_RECOVERED");
        emit logLine(QStringLiteral("SYS"), QStringLiteral("自动策略: %1").arg(reason), false);
        sendStatus(reason, QStringList{QStringLiteral("motor_on")});
    }
}

void SimulatorEngine::handleIncomingFrame(const QByteArray &frame)
{
    const DecodedMessage decoded = decodeFrame(frame, false);
    if (!decoded.ok) {
        emit logLine(QStringLiteral("RX"), QStringLiteral("命令报文无效 [%1] %2")
                                              .arg(decoded.errorCode, decoded.error), true);
        return;
    }

    const QString deviceId = decoded.root.value(QStringLiteral("device_id")).toString();
    if (deviceId != m_config.deviceId) {
        emit logLine(QStringLiteral("RX"), QStringLiteral("拒绝命令：目标 device_id=%1 与本设备不一致").arg(deviceId), true);
        return;
    }

    const QString requestId = decoded.root.value(QStringLiteral("request_id")).toString();
    const QString command = decoded.payload.value(QStringLiteral("command")).toString();
    const QJsonObject params = decoded.payload.value(QStringLiteral("params")).toObject();
    emit logLine(QStringLiteral("RX"), QStringLiteral("command request_id=%1 command=%2 params=%3")
                                          .arg(requestId, command,
                                               QString::fromUtf8(QJsonDocument(params).toJson(QJsonDocument::Compact))), false);

    if (m_pendingRequests.contains(requestId)) {
        emit logLine(QStringLiteral("RX"), QStringLiteral("重复命令 %1 仍在执行，忽略").arg(requestId), true);
        return;
    }
    if (m_ackCache.contains(requestId)) {
        emit logLine(QStringLiteral("RX"), QStringLiteral("重复命令 %1，重发缓存应答，不重复执行").arg(requestId), true);
        emit outboundMessage(m_ackCache.value(requestId));
        return;
    }

    m_pendingRequests.insert(requestId);
    if (m_commandDelayMs <= 0) {
        executeCommand(requestId, command, params);
        return;
    }

    auto *timer = new QTimer(this);
    timer->setSingleShot(true);
    m_pendingTimers.insert(requestId, timer);
    connect(timer, &QTimer::timeout, this, [this, timer, requestId, command, params]() {
        m_pendingTimers.remove(requestId);
        timer->deleteLater();
        executeCommand(requestId, command, params);
    });
    timer->start(m_commandDelayMs);
    emit logLine(QStringLiteral("SYS"), QStringLiteral("命令 %1 计划延迟 %2 ms 执行").arg(requestId).arg(m_commandDelayMs), false);
}

void SimulatorEngine::executeCommand(const QString &requestId, const QString &command, const QJsonObject &params)
{
    m_pendingRequests.remove(requestId);

    if (m_failMode == FailMode::Always || m_failMode == FailMode::Next) {
        if (m_failMode == FailMode::Next) {
            m_failMode = FailMode::None;
            emit failModeChanged(m_failMode);
        }
        sendAck(requestId, command, false, QStringLiteral("failed"),
                QStringLiteral("INJECTED_FAILURE"), QStringLiteral("故障注入：模拟设备执行命令失败"), QJsonObject());
        return;
    }

    QString errorCode;
    QString errorMessage;
    QString status = QStringLiteral("completed");
    bool success = true;
    QJsonObject result;

    if (command == QStringLiteral("set_mode")) {
        const QString requested = params.value(QStringLiteral("mode")).toString();
        if (requested != QStringLiteral("auto") && requested != QStringLiteral("manual")) {
            success = false;
            status = QStringLiteral("rejected");
            errorCode = QStringLiteral("INVALID_PARAMS");
            errorMessage = QStringLiteral("模式参数必须是 auto 或 manual");
        } else {
            m_mode = requested;
            result.insert(QStringLiteral("mode"), m_mode);
        }
    } else if (command == QStringLiteral("set_light") || command == QStringLiteral("set_motor")) {
        if (m_mode != QStringLiteral("manual")) {
            success = false;
            status = QStringLiteral("rejected");
            errorCode = QStringLiteral("MODE_CONFLICT");
            errorMessage = QStringLiteral("自动模式下禁止手动控制执行器，请先切换为手动模式");
        } else {
            const bool on = params.value(QStringLiteral("on")).toBool();
            if (command == QStringLiteral("set_light")) {
                m_lightOn = on;
                result.insert(QStringLiteral("light_on"), on);
            } else {
                m_motorOn = on;
                result.insert(QStringLiteral("motor_on"), on);
            }
        }
    } else if (command == QStringLiteral("set_thresholds")) {
        Thresholds updated;
        if (!Thresholds::fromJson(params.value(QStringLiteral("thresholds")).toObject(), &updated, &errorMessage)) {
            success = false;
            status = QStringLiteral("rejected");
            errorCode = QStringLiteral("INVALID_PARAMS");
        } else {
            m_thresholds = updated;
            result.insert(QStringLiteral("thresholds"), m_thresholds.toJson());
        }
    } else if (command == QStringLiteral("feed")) {
        const double weight = params.value(QStringLiteral("weight_g")).toDouble();
        const bool hasFeeder = snapshot().hasFeeder;
        if (!hasFeeder) {
            success = false;
            status = QStringLiteral("rejected");
            errorCode = QStringLiteral("NO_FEEDER");
            errorMessage = QStringLiteral("当前设备没有模拟投喂器");
        } else if (weight > m_capacityG + 1e-9) {
            success = false;
            status = QStringLiteral("rejected");
            errorCode = QStringLiteral("WEIGHT_EXCEEDS_CAPACITY");
            errorMessage = QStringLiteral("单次投喂重量超过投喂器容量");
        } else if (m_stockG + 1e-9 < weight) {
            success = false;
            status = QStringLiteral("rejected");
            errorCode = QStringLiteral("STOCK_INSUFFICIENT");
            errorMessage = QStringLiteral("模拟储粮余量不足：需要 %1 g，现有 %2 g").arg(weight, 0, 'f', 1).arg(m_stockG, 0, 'f', 1);
        } else {
            m_stockG = qMax(0.0, m_stockG - weight);
            result.insert(QStringLiteral("dispensed_g"), weight);
            result.insert(QStringLiteral("remaining_g"), m_stockG);
        }
    } else if (command == QStringLiteral("refill")) {
        const double amount = params.value(QStringLiteral("amount_g")).toDouble();
        if (m_stockG + amount > m_capacityG + 1e-6) {
            success = false;
            status = QStringLiteral("rejected");
            errorCode = QStringLiteral("CAPACITY_EXCEEDED");
            errorMessage = QStringLiteral("补充后超过储粮容量：容量 %1 g，现有 %2 g，补充 %3 g")
                               .arg(m_capacityG, 0, 'f', 1).arg(m_stockG, 0, 'f', 1).arg(amount, 0, 'f', 1);
        } else {
            m_stockG += amount;
            result.insert(QStringLiteral("added_g"), amount);
            result.insert(QStringLiteral("remaining_g"), m_stockG);
        }
    } else {
        success = false;
        status = QStringLiteral("rejected");
        errorCode = QStringLiteral("UNKNOWN_COMMAND");
        errorMessage = QStringLiteral("模拟设备不支持该命令");
    }

    if (success) {
        saveState();
        emit stateChanged();
        sendAck(requestId, command, true, status, QString(), QString(), result);
        sendStatus(QStringLiteral("CMD_%1").arg(command.toUpper()), QStringList{command});
    } else {
        sendAck(requestId, command, false, status, errorCode, errorMessage, result);
    }
}

QJsonObject SimulatorEngine::makeAck(const QString &requestId, const QString &command, bool success,
                                     const QString &status, const QString &errorCode,
                                     const QString &errorMessage, const QJsonObject &result,
                                     const QString &source)
{
    QJsonObject payload;
    payload.insert(QStringLiteral("command"), command);
    payload.insert(QStringLiteral("success"), success);
    payload.insert(QStringLiteral("status"), status);
    payload.insert(QStringLiteral("error_code"), errorCode);
    payload.insert(QStringLiteral("error_message"), errorMessage);
    payload.insert(QStringLiteral("result"), result);
    payload.insert(QStringLiteral("state"), snapshot().toJson());
    return makeMessage(QStringLiteral("ack"), payload, requestId, source);
}

void SimulatorEngine::sendAck(const QString &requestId, const QString &command, bool success,
                              const QString &status, const QString &errorCode,
                              const QString &errorMessage, const QJsonObject &result,
                              const QString &source)
{
    const QJsonObject ack = makeAck(requestId, command, success, status, errorCode, errorMessage, result, source);
    if (m_ackCache.size() > 512)
        m_ackCache.clear();
    m_ackCache.insert(requestId, ack);
    emit outboundMessage(ack);
    emit logLine(QStringLiteral("TX"), QStringLiteral("ack request_id=%1 command=%2 success=%3 status=%4 %5")
                                          .arg(requestId, command, success ? QStringLiteral("true") : QStringLiteral("false"),
                                               status, errorCode), !success);
}

void SimulatorEngine::setHeartbeatPaused(bool paused)
{
    if (m_heartbeatPaused == paused)
        return;
    m_heartbeatPaused = paused;
    emit heartbeatPausedChanged(paused);
    emit logLine(QStringLiteral("SYS"), paused ? QStringLiteral("故障注入：暂停心跳") : QStringLiteral("故障注入：恢复心跳"), false);
}

void SimulatorEngine::setCommandDelayMs(int delayMs)
{
    m_commandDelayMs = qMax(0, delayMs);
}

void SimulatorEngine::setFailMode(FailMode mode)
{
    if (m_failMode == mode)
        return;
    m_failMode = mode;
    emit failModeChanged(mode);
    emit logLine(QStringLiteral("SYS"), mode == FailMode::None ? QStringLiteral("故障注入：关闭命令失败")
                                          : mode == FailMode::Next ? QStringLiteral("故障注入：下一命令失败")
                                                                   : QStringLiteral("故障注入：所有命令失败"), false);
}

void SimulatorEngine::setAbnormalTelemetry(bool enabled)
{
    if (m_abnormalTelemetry == enabled)
        return;
    m_abnormalTelemetry = enabled;
    emit faultFlagChanged();
    QJsonObject payload;
    payload.insert(QStringLiteral("event"), QStringLiteral("sensor_anomaly"));
    payload.insert(QStringLiteral("active"), enabled);
    payload.insert(QStringLiteral("message"), enabled ? QStringLiteral("模拟传感器异常：遥测读数超出合理范围")
                                                     : QStringLiteral("模拟传感器恢复正常"));
    if (m_transportActive)
        emit outboundMessage(makeMessage(QStringLiteral("event"), payload));
    emit logLine(QStringLiteral("SYS"), enabled ? QStringLiteral("故障注入：异常遥测（温度 999）")
                                               : QStringLiteral("故障注入：恢复正常遥测"), enabled);
}

void SimulatorEngine::setOverrideEnabled(bool enabled)
{
    if (m_overrideEnabled == enabled)
        return;
    m_overrideEnabled = enabled;
    emit overrideEnabledChanged(enabled);
}

void SimulatorEngine::setOverrideValues(double temperatureC, double humidityPct, double lightLux)
{
    m_overrideTemp = temperatureC;
    m_overrideHumidity = humidityPct;
    m_overrideLight = lightLux;
}

void SimulatorEngine::setBaseValues(double temperatureC, double humidityPct, double lightLux)
{
    m_config.baseTemperatureC = temperatureC;
    m_config.baseHumidityPct = humidityPct;
    m_config.baseLightLux = lightLux;
    if (!m_overrideEnabled) {
        m_currentTemp = temperatureC;
        m_currentHumidity = humidityPct;
        m_currentLight = lightLux;
    }
}

void SimulatorEngine::resetRandom(quint32 seed)
{
    m_config.randomSeed = seed;
    m_rng.seed(seed);
    m_currentTemp = m_config.baseTemperatureC;
    m_currentHumidity = m_config.baseHumidityPct;
    m_currentLight = m_config.baseLightLux;
}

void SimulatorEngine::resetState()
{
    m_mode = QStringLiteral("auto");
    m_lightOn = false;
    m_motorOn = false;
    m_thresholds = Thresholds();
    m_capacityG = m_config.capacityG;
    m_stockG = m_config.initialStockG;
    m_currentTemp = m_config.baseTemperatureC;
    m_currentHumidity = m_config.baseHumidityPct;
    m_currentLight = m_config.baseLightLux;
    m_failMode = FailMode::None;
    m_heartbeatPaused = false;
    m_abnormalTelemetry = false;
    m_commandDelayMs = 0;
    emit failModeChanged(m_failMode);
    emit heartbeatPausedChanged(false);
    emit faultFlagChanged();
    saveState();
    emit stateChanged();
    emit logLine(QStringLiteral("SYS"), QStringLiteral("模拟设备状态已恢复默认：%1").arg(stateSummary()), false);
    if (m_transportActive)
        sendStatus(QStringLiteral("LOCAL_STATE_RESET"),
                   QStringList{QStringLiteral("mode"), QStringLiteral("light_on"), QStringLiteral("motor_on"),
                               QStringLiteral("thresholds"), QStringLiteral("feeder")});
}

bool SimulatorEngine::loadPersistedState()
{
    if (m_config.stateFilePath.isEmpty())
        return false;
    QFile file(m_config.stateFilePath);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    QJsonParseError error;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &error);
    if (error.error != QJsonParseError::NoError || !document.isObject())
        return false;
    const QJsonObject root = document.object();
    const QString mode = root.value(QStringLiteral("mode")).toString();
    if (mode == QStringLiteral("auto") || mode == QStringLiteral("manual"))
        m_mode = mode;
    m_lightOn = root.value(QStringLiteral("light_on")).toBool(m_lightOn);
    m_motorOn = root.value(QStringLiteral("motor_on")).toBool(m_motorOn);
    Thresholds thresholds;
    if (root.value(QStringLiteral("thresholds")).isObject()
        && Thresholds::fromJson(root.value(QStringLiteral("thresholds")).toObject(), &thresholds))
        m_thresholds = thresholds;
    const double capacity = root.value(QStringLiteral("capacity_g")).toDouble(m_capacityG);
    const double stock = root.value(QStringLiteral("stock_g")).toDouble(m_stockG);
    if (capacity > 0.0 && stock >= 0.0 && stock <= capacity + 1e-6) {
        m_capacityG = capacity;
        m_stockG = stock;
    }
    return true;
}

void SimulatorEngine::saveState()
{
    if (!m_config.persistState || m_config.stateFilePath.isEmpty())
        return;
    QJsonObject root;
    root.insert(QStringLiteral("mode"), m_mode);
    root.insert(QStringLiteral("light_on"), m_lightOn);
    root.insert(QStringLiteral("motor_on"), m_motorOn);
    root.insert(QStringLiteral("thresholds"), m_thresholds.toJson());
    root.insert(QStringLiteral("capacity_g"), m_capacityG);
    root.insert(QStringLiteral("stock_g"), m_stockG);
    QSaveFile file(m_config.stateFilePath);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.commit();
}

} // namespace smartpet
