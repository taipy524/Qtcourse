#include "device_service.h"

#include "time_utils.h"

#include <QJsonDocument>
#include <QJsonArray>

#include <functional>

namespace smartpet {

static QString compactJson(const QJsonObject &object, int maxChars = 4000)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact)).left(maxChars);
}

DeviceService::DeviceService(DeviceServer *server, DeviceRepository *repository, QObject *parent)
    : QObject(parent)
    , m_server(server)
    , m_repository(repository)
    , m_heartbeatTimer(new QTimer(this))
{
    connect(m_server, &DeviceServer::connectionOpened, this, &DeviceService::onConnectionOpened);
    connect(m_server, &DeviceServer::connectionClosed, this, &DeviceService::onConnectionClosed);
    connect(m_server, &DeviceServer::messageReceived, this, &DeviceService::onMessageReceived);
    connect(m_server, &DeviceServer::frameRejected, this, &DeviceService::onFrameRejected);
    connect(m_server, &DeviceServer::listeningChanged, this, &DeviceService::listeningChanged);

    m_heartbeatTimer->setInterval(250);
    connect(m_heartbeatTimer, &QTimer::timeout, this, &DeviceService::checkHeartbeats);
    m_heartbeatTimer->start();
}

void DeviceService::loadPersistedDevices()
{
    const QVector<PersistedDeviceState> rows = m_repository->loadDeviceStates();
    for (const PersistedDeviceState &row : rows) {
        DeviceState state;
        state.deviceId = row.deviceId;
        state.deviceName = row.deviceName;
        state.role = row.role;
        state.transportConnected = false;
        state.online = false;
        state.mode = row.snapshot.mode;
        state.lightOn = row.snapshot.lightOn;
        state.motorOn = row.snapshot.motorOn;
        state.thresholds = row.snapshot.thresholds;
        state.hasFeeder = row.snapshot.hasFeeder;
        state.feederCapacityG = row.snapshot.feederCapacityG;
        state.feederStockG = row.snapshot.feederStockG;
        state.feederAutoMode = row.snapshot.feederAutoMode;
        state.feederAutoThresholdG = row.snapshot.feederAutoThresholdG;
        state.feederAutoAddG = row.snapshot.feederAutoAddG;
        state.source = row.source;
        state.lastHeartbeatAt = row.lastHeartbeatAt;
        state.lastTelemetryAt = row.lastTelemetryAt;
        state.lastError = row.lastError;
        state.updatedAt = row.updatedAt;
        if (isGpsTrackerRole(state.role)) {
            state.hasFeeder = false;
            state.feederCapacityG = 0.0;
            state.feederStockG = 0.0;
            state.feederAutoMode = false;
            state.feederAutoThresholdG = 0.0;
            state.feederAutoAddG = 0.0;
        }
        m_states.insert(state.deviceId, state);
    }

    // Environment primary selection excludes gps_tracker; prefer hardware environment roles.
    QString preferredDeviceId;
    const auto pickFirst = [&rows](const std::function<bool(const PersistedDeviceState &)> &predicate) {
        for (const PersistedDeviceState &row : rows) {
            if (predicate(row))
                return row.deviceId;
        }
        return QString();
    };
    preferredDeviceId = pickFirst([](const PersistedDeviceState &row) {
        return row.role == QStringLiteral("environment_hub") && row.source == QStringLiteral("hardware");
    });
    if (preferredDeviceId.isEmpty()) {
        preferredDeviceId = pickFirst([](const PersistedDeviceState &row) {
            return row.role == QStringLiteral("all_in_one") && row.source == QStringLiteral("hardware");
        });
    }
    if (preferredDeviceId.isEmpty()) {
        preferredDeviceId = pickFirst([](const PersistedDeviceState &row) {
            return row.role == QStringLiteral("environment_hub");
        });
    }
    if (preferredDeviceId.isEmpty()) {
        preferredDeviceId = pickFirst([](const PersistedDeviceState &row) {
            return row.role == QStringLiteral("all_in_one");
        });
    }
    if (preferredDeviceId.isEmpty()) {
        preferredDeviceId = pickFirst([](const PersistedDeviceState &row) {
            return isEnvironmentRole(row.role) && row.source == QStringLiteral("hardware");
        });
    }
    if (preferredDeviceId.isEmpty()) {
        preferredDeviceId = pickFirst([](const PersistedDeviceState &row) {
            return isEnvironmentRole(row.role);
        });
    }
    if (m_primaryDeviceId != preferredDeviceId) {
        m_primaryDeviceId = preferredDeviceId;
        emit primaryDeviceChanged(m_primaryDeviceId);
    }
    if (!rows.isEmpty())
        emit devicesChanged();
}

bool DeviceService::isGpsDevice(const QString &deviceId) const
{
    return m_states.contains(deviceId) && isGpsTrackerRole(m_states.value(deviceId).role);
}

QStringList DeviceService::gpsDeviceIds() const
{
    QStringList ids;
    for (auto it = m_states.constBegin(); it != m_states.constEnd(); ++it) {
        if (isGpsTrackerRole(it.value().role))
            ids.append(it.key());
    }
    ids.sort();
    return ids;
}

QString DeviceService::reverseFindDevice(const QHash<QString, quint64> &deviceToConn, quint64 connId)
{
    for (auto it = deviceToConn.constBegin(); it != deviceToConn.constEnd(); ++it) {
        if (it.value() == connId)
            return it.key();
    }
    return QString();
}

bool DeviceService::isOnline(const QString &deviceId) const
{
    return m_states.contains(deviceId) && m_states.value(deviceId).online && m_states.value(deviceId).transportConnected;
}

bool DeviceService::isTransportConnected(const QString &deviceId) const
{
    return m_states.contains(deviceId) && m_states.value(deviceId).transportConnected;
}

void DeviceService::persistState(const QString &deviceId)
{
    if (!m_states.contains(deviceId))
        return;
    const DeviceState &s = m_states[deviceId];
    PersistedDeviceState row;
    row.deviceId = s.deviceId;
    row.deviceName = s.deviceName;
    row.role = s.role;
    row.transportConnected = s.transportConnected;
    row.online = s.online;
    row.snapshot.mode = s.mode;
    row.snapshot.lightOn = s.lightOn;
    row.snapshot.motorOn = s.motorOn;
    row.snapshot.thresholds = s.thresholds;
    row.snapshot.hasFeeder = s.hasFeeder;
    row.snapshot.feederCapacityG = s.feederCapacityG;
    row.snapshot.feederStockG = s.feederStockG;
    row.snapshot.feederAutoMode = s.feederAutoMode;
    row.snapshot.feederAutoThresholdG = s.feederAutoThresholdG;
    row.snapshot.feederAutoAddG = s.feederAutoAddG;
    row.lastHeartbeatAt = s.lastHeartbeatAt;
    row.lastTelemetryAt = s.lastTelemetryAt;
    row.lastError = s.lastError;
    row.source = s.source;
    row.updatedAt = s.updatedAt;
    QString error;
    if (!m_repository->saveDeviceState(row, &error))
        logSystem(QStringLiteral("system"), QStringLiteral("error"), QStringLiteral("保存设备状态失败: %1").arg(error), deviceId);
}

void DeviceService::insertLog(DeviceLogEntry entry)
{
    m_repository->insertDeviceLog(&entry);
    emit logsChanged();
}

void DeviceService::logSystem(const QString &category, const QString &level, const QString &summary,
                              const QString &deviceId)
{
    DeviceLogEntry entry;
    entry.deviceId = deviceId;
    entry.direction = QStringLiteral("system");
    entry.category = category;
    entry.level = level;
    entry.summary = summary;
    insertLog(entry);
}

void DeviceService::onConnectionOpened(quint64 connId, const QString &peer)
{
    Q_UNUSED(connId);
    logSystem(QStringLiteral("connection"), QStringLiteral("info"),
              QStringLiteral("TCP 连接建立，等待 hello 握手（%1）").arg(peer));
}

void DeviceService::onConnectionClosed(quint64 connId)
{
    const QString deviceId = m_connToDevice.take(connId);
    m_lastSeq.remove(connId);
    if (deviceId.isEmpty()) {
        logSystem(QStringLiteral("connection"), QStringLiteral("info"), QStringLiteral("TCP 连接关闭"));
        return;
    }

    logSystem(QStringLiteral("connection"), QStringLiteral("warn"), QStringLiteral("TCP 连接断开"), deviceId);
    if (m_deviceToConn.value(deviceId) != connId)
        return;

    m_deviceToConn.remove(deviceId);
    DeviceState &s = m_states[deviceId];
    const bool wasOnline = s.online;
    s.transportConnected = false;
    s.online = false;
    s.clientAddress.clear();
    s.lastError = QStringLiteral("TCP 连接断开");
    s.updatedAt = nowUtcIso();
    persistState(deviceId);
    emit deviceTransportLost(deviceId);
    if (wasOnline)
        emit deviceWentOffline(deviceId, QStringLiteral("TCP 连接断开"));
    emit deviceStateChanged(deviceId);
}

void DeviceService::onFrameRejected(quint64 connId, const QString &peer, const QByteArray &rawFrame,
                                    const QString &errorCode, const QString &error)
{
    Q_UNUSED(peer);
    const QString deviceId = m_connToDevice.value(connId);
    DeviceLogEntry entry;
    entry.deviceId = deviceId;
    entry.direction = QStringLiteral("rx");
    entry.category = QStringLiteral("protocol");
    entry.level = QStringLiteral("error");
    entry.summary = QStringLiteral("拒绝无效帧 [%1] %2").arg(errorCode, error);
    entry.rawJson = QString::fromUtf8(rawFrame).left(4000);
    insertLog(entry);
}

void DeviceService::onMessageReceived(quint64 connId, const QString &peer, const QJsonObject &root, const QByteArray &rawFrame)
{
    Q_UNUSED(peer);
    Q_UNUSED(rawFrame);
    const QString msgType = root.value(QStringLiteral("msg_type")).toString();
    const QString rootDeviceId = root.value(QStringLiteral("device_id")).toString();
    const QString source = root.value(QStringLiteral("source")).toString();
    const QString requestId = root.value(QStringLiteral("request_id")).toString();
    const QJsonObject payload = root.value(QStringLiteral("payload")).toObject();
    const qint64 seq = static_cast<qint64>(root.value(QStringLiteral("seq")).toDouble());

    QString deviceId = m_connToDevice.value(connId);

    DeviceLogEntry entry;
    entry.deviceId = deviceId.isEmpty() ? rootDeviceId : deviceId;
    entry.direction = QStringLiteral("rx");
    entry.category = msgType.isEmpty() ? QStringLiteral("protocol") : msgType;
    entry.level = QStringLiteral("info");
    entry.msgType = msgType;
    entry.requestId = requestId;
    entry.summary = QStringLiteral("收到 %1  seq=%2  source=%3").arg(msgType).arg(seq).arg(source);
    if (!requestId.isEmpty())
        entry.summary += QStringLiteral("  request_id=%1").arg(requestId);
    entry.rawJson = compactJson(root);
    insertLog(entry);

    if (deviceId.isEmpty()) {
        if (msgType == QStringLiteral("hello")) {
            handleHello(connId, root);
        } else {
            logSystem(QStringLiteral("protocol"), QStringLiteral("warn"),
                      QStringLiteral("连接尚未完成 hello 握手，忽略 %1 报文").arg(msgType));
        }
        return;
    }

    if (rootDeviceId != deviceId) {
        logSystem(QStringLiteral("protocol"), QStringLiteral("error"),
                  QStringLiteral("会话 device_id 不一致：期望 %1，收到 %2，已忽略").arg(deviceId, rootDeviceId), deviceId);
        return;
    }
    if (seq <= m_lastSeq.value(connId, 0)) {
        logSystem(QStringLiteral("protocol"), QStringLiteral("warn"),
                  QStringLiteral("重复或乱序消息序号 seq=%1（上次 %2），已忽略")
                      .arg(seq).arg(m_lastSeq.value(connId, 0)), deviceId);
        return;
    }
    m_lastSeq[connId] = seq;

    if (msgType == QStringLiteral("hello")) {
        logSystem(QStringLiteral("protocol"), QStringLiteral("warn"),
                  QStringLiteral("会话已握手，忽略重复 hello"), deviceId);
        return;
    }

    if (msgType == QStringLiteral("heartbeat")) {
        const QDateTime now = QDateTime::currentDateTimeUtc();
        DeviceState &s = m_states[deviceId];
        const bool wasOnline = s.online;
        m_lastHeartbeatReceived[deviceId] = now;
        s.lastHeartbeatAt = toUtcIso(now);
        s.lastError.clear();
        s.updatedAt = toUtcIso(now);
        s.online = true;
        s.transportConnected = true;
        persistState(deviceId);
        emit deviceStateChanged(deviceId);
        if (!wasOnline) {
            logSystem(QStringLiteral("heartbeat"), QStringLiteral("info"),
                      QStringLiteral("心跳有效，设备恢复在线"), deviceId);
            emit deviceWentOnline(deviceId);
        } else {
            logSystem(QStringLiteral("heartbeat"), QStringLiteral("info"), QStringLiteral("收到心跳"), deviceId);
        }
        return;
    }

    if (msgType == QStringLiteral("gps")) {
        if (!isGpsTrackerRole(m_states.value(deviceId).role)) {
            const QString error = QStringLiteral("非 gps_tracker 设备发送 gps 消息，已忽略");
            logSystem(QStringLiteral("protocol"), QStringLiteral("error"), error, deviceId);
            emit gpsMessageRejected(deviceId, error, source);
            return;
        }
        GpsData data;
        QString error;
        if (!validateGpsPayload(payload, &data, &error)) {
            logSystem(QStringLiteral("gps"), QStringLiteral("error"),
                      QStringLiteral("GPS 定位 payload 校验失败: %1").arg(error), deviceId);
            emit gpsMessageRejected(deviceId, error, source);
            return;
        }
        const QDateTime now = QDateTime::currentDateTimeUtc();
        const QString receivedAt = toUtcIso(now);
        DeviceState &s = m_states[deviceId];
        s.lastGpsAt = receivedAt;
        s.source = source;
        s.updatedAt = receivedAt;
        persistState(deviceId);
        emit gpsMessageReceived(deviceId, data, source, receivedAt,
                                root.value(QStringLiteral("timestamp")).toString());
        emit deviceStateChanged(deviceId);
        return;
    }

    if (isGpsTrackerRole(m_states.value(deviceId).role)) {
        logSystem(QStringLiteral("protocol"), QStringLiteral("warn"),
                  QStringLiteral("GPS 设备不支持 %1 消息，已忽略").arg(msgType), deviceId);
        return;
    }

    if (msgType == QStringLiteral("telemetry")) {
        TelemetryData data;
        QString error;
        if (!validateTelemetryPayload(payload, &data, &error)) {
            logSystem(QStringLiteral("protocol"), QStringLiteral("error"),
                      QStringLiteral("遥测校验失败: %1").arg(error), deviceId);
            emit telemetryRejected(deviceId, error, source);
            return;
        }
        const QDateTime now = QDateTime::currentDateTimeUtc();
        const QString receivedAt = toUtcIso(now);
        m_lastTelemetryReceived[deviceId] = now;
        DeviceState &s = m_states[deviceId];
        s.lastTelemetryAt = receivedAt;
        s.source = source;
        s.updatedAt = receivedAt;
        persistState(deviceId);
        emit telemetryAccepted(deviceId, data, root.value(QStringLiteral("timestamp")).toString(), source, receivedAt);
        emit deviceStateChanged(deviceId);
        return;
    }

    if (msgType == QStringLiteral("status")) {
        StatusData status;
        QString error;
        if (!validateStatusPayload(payload, &status, &error)) {
            logSystem(QStringLiteral("protocol"), QStringLiteral("error"),
                      QStringLiteral("状态快照校验失败: %1").arg(error), deviceId);
            return;
        }
        applySnapshot(deviceId, status.state, source, status.reasonCode, status.changed, true);
        return;
    }

    if (msgType == QStringLiteral("ack")) {
        emit ackReceived(deviceId, requestId, payload, source);
        return;
    }

    if (msgType == QStringLiteral("event")) {
        const QString event = payload.value(QStringLiteral("event")).toString();
        if (event == QStringLiteral("sensor_anomaly")) {
            const bool active = payload.value(QStringLiteral("active")).toBool(true);
            const QString message = payload.value(QStringLiteral("message")).toString(
                active ? QStringLiteral("设备报告传感器异常") : QStringLiteral("设备报告传感器恢复正常"));
            logSystem(QStringLiteral("event"), active ? QStringLiteral("warn") : QStringLiteral("info"),
                      QStringLiteral("设备事件 sensor_anomaly active=%1: %2").arg(active ? QStringLiteral("true") : QStringLiteral("false"), message),
                      deviceId);
            emit sensorAnomalyReported(deviceId, active, message, source);
        } else {
            logSystem(QStringLiteral("event"), QStringLiteral("info"),
                      QStringLiteral("设备事件 %1").arg(compactJson(payload, 500)), deviceId);
        }
        return;
    }
}

void DeviceService::handleHello(quint64 connId, const QJsonObject &root)
{
    const QJsonObject payload = root.value(QStringLiteral("payload")).toObject();
    QString error;
    if (!validateHelloPayload(payload, &error)) {
        logSystem(QStringLiteral("protocol"), QStringLiteral("error"), QStringLiteral("hello 校验失败: %1").arg(error));
        return;
    }
    DeviceSnapshot snapshot;
    if (!DeviceSnapshot::fromJson(payload.value(QStringLiteral("state")).toObject(), &snapshot, &error)) {
        logSystem(QStringLiteral("protocol"), QStringLiteral("error"), QStringLiteral("hello 状态解析失败: %1").arg(error));
        return;
    }

    const QString deviceId = root.value(QStringLiteral("device_id")).toString();
    if (deviceId.size() > 128) {
        logSystem(QStringLiteral("protocol"), QStringLiteral("error"), QStringLiteral("设备标识过长，拒绝握手"));
        return;
    }

    const quint64 oldConn = m_deviceToConn.value(deviceId, 0);
    if (oldConn != 0 && oldConn != connId) {
        m_connToDevice.remove(oldConn);
        m_lastSeq.remove(oldConn);
        m_server->closeConnection(oldConn);
        logSystem(QStringLiteral("connection"), QStringLiteral("warn"),
                  QStringLiteral("同一设备建立新连接，已关闭旧会话"), deviceId);
    }

    const bool isNew = !m_states.contains(deviceId);
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QString nowIso = toUtcIso(now);
    DeviceState &s = m_states[deviceId];
    s.deviceId = deviceId;
    s.deviceName = payload.value(QStringLiteral("device_name")).toString();
    s.role = payload.value(QStringLiteral("role")).toString();
    s.transportConnected = true;
    s.online = true;
    s.mode = snapshot.mode;
    s.lightOn = snapshot.lightOn;
    s.motorOn = snapshot.motorOn;
    s.thresholds = snapshot.thresholds;
    s.hasFeeder = snapshot.hasFeeder;
    s.feederCapacityG = snapshot.feederCapacityG;
    s.feederStockG = snapshot.feederStockG;
    s.feederAutoMode = snapshot.feederAutoMode;
    s.feederAutoThresholdG = snapshot.feederAutoThresholdG;
    s.feederAutoAddG = snapshot.feederAutoAddG;
    if (isGpsTrackerRole(s.role)) {
        // GPS hello carries a placeholder snapshot; never treat it as an environment/feeder device.
        s.hasFeeder = false;
        s.feederCapacityG = 0.0;
        s.feederStockG = 0.0;
        s.feederAutoMode = false;
        s.feederAutoThresholdG = 0.0;
        s.feederAutoAddG = 0.0;
    }
    s.source = root.value(QStringLiteral("source")).toString();
    s.lastHeartbeatAt = nowIso;
    s.lastError.clear();
    s.lastReason = QStringLiteral("HELLO");
    s.updatedAt = nowIso;
    s.clientAddress = m_server->peerFor(connId);

    m_connToDevice.insert(connId, deviceId);
    m_deviceToConn.insert(deviceId, connId);
    m_lastSeq.insert(connId, static_cast<qint64>(root.value(QStringLiteral("seq")).toDouble()));
    m_lastHeartbeatReceived.insert(deviceId, now);

    persistState(deviceId);
    logSystem(QStringLiteral("hello"), QStringLiteral("info"),
              QStringLiteral("设备握手成功：%1 (%2)，角色 %3，来源 %4")
                  .arg(s.deviceName, deviceId, s.role, s.source), deviceId);

    const bool hasPrimary = !m_primaryDeviceId.isEmpty() && m_states.contains(m_primaryDeviceId);
    const bool primaryIsEnvironment = hasPrimary && isEnvironmentRole(m_states.value(m_primaryDeviceId).role);
    if (isEnvironmentRole(s.role)) {
        const bool primaryIsHardware = hasPrimary && m_states.value(m_primaryDeviceId).source == QStringLiteral("hardware");
        const bool promoteHardware = s.source == QStringLiteral("hardware") && hasPrimary && !primaryIsHardware;
        if (!hasPrimary || !primaryIsEnvironment || promoteHardware) {
            m_primaryDeviceId = deviceId;
            emit primaryDeviceChanged(deviceId);
        }
    }
    if (isNew)
        emit devicesChanged();
    emit deviceStateChanged(deviceId);
    emit deviceWentOnline(deviceId);
}

void DeviceService::checkHeartbeats()
{
    const QDateTime now = QDateTime::currentDateTimeUtc();
    const QStringList ids = m_states.keys();
    for (const QString &deviceId : ids) {
        DeviceState &s = m_states[deviceId];
        if (!s.online || !s.transportConnected)
            continue;
        const QDateTime last = m_lastHeartbeatReceived.value(deviceId);
        if (!last.isValid() || last.msecsTo(now) <= m_heartbeatTimeoutMs)
            continue;
        s.online = false;
        s.lastError = QStringLiteral("心跳超时（%1 ms 未收到心跳）").arg(m_heartbeatTimeoutMs);
        s.updatedAt = toUtcIso(now);
        persistState(deviceId);
        logSystem(QStringLiteral("heartbeat"), QStringLiteral("warn"),
                  QStringLiteral("心跳超时，设备标记离线；TCP 会话暂保留，等待心跳恢复或断线重连"), deviceId);
        emit deviceStateChanged(deviceId);
        emit deviceWentOffline(deviceId, s.lastError);
    }
}

bool DeviceService::sendCommand(const QString &deviceId, const QString &requestId, const QString &command,
                                const QJsonObject &params, QString *error)
{
    if (!m_states.contains(deviceId)) {
        if (error)
            *error = QStringLiteral("尚未发现设备，无法发送命令");
        return false;
    }
    const DeviceState &s = m_states[deviceId];
    if (isGpsTrackerRole(s.role)) {
        if (error)
            *error = QStringLiteral("GPS 设备不支持控制命令");
        return false;
    }
    if (!s.online || !s.transportConnected) {
        if (error)
            *error = QStringLiteral("设备离线，命令被拒绝");
        return false;
    }
    const quint64 connId = m_deviceToConn.value(deviceId, 0);
    if (connId == 0) {
        if (error)
            *error = QStringLiteral("设备会话不存在，命令被拒绝");
        return false;
    }
    const QJsonObject root = makeCommandMessage(deviceId, requestId, command, params);
    if (!m_server->sendJson(connId, root)) {
        if (error)
            *error = QStringLiteral("TCP 写入失败，命令未发送");
        return false;
    }

    DeviceLogEntry entry;
    entry.deviceId = deviceId;
    entry.direction = QStringLiteral("tx");
    entry.category = QStringLiteral("command");
    entry.level = QStringLiteral("info");
    entry.msgType = QStringLiteral("command");
    entry.requestId = requestId;
    entry.summary = QStringLiteral("发送命令 %1 request_id=%2").arg(command, requestId);
    QJsonObject compactRoot = root;
    compactRoot.remove(QStringLiteral("protocol"));
    entry.rawJson = compactJson(root);
    insertLog(entry);
    emit commandFrameSent(deviceId, requestId, root);
    return true;
}

bool DeviceService::applySnapshot(const QString &deviceId, const DeviceSnapshot &snapshot, const QString &source,
                                  const QString &reasonCode, const QStringList &changed, bool externalStatusChange)
{
    if (!m_states.contains(deviceId))
        return false;
    DeviceState &s = m_states[deviceId];
    if (isGpsTrackerRole(s.role))
        return false;
    s.mode = snapshot.mode;
    s.lightOn = snapshot.lightOn;
    s.motorOn = snapshot.motorOn;
    s.thresholds = snapshot.thresholds;
    s.hasFeeder = snapshot.hasFeeder;
    s.feederCapacityG = snapshot.feederCapacityG;
    s.feederStockG = snapshot.feederStockG;
    s.feederAutoMode = snapshot.feederAutoMode;
    s.feederAutoThresholdG = snapshot.feederAutoThresholdG;
    s.feederAutoAddG = snapshot.feederAutoAddG;
    if (isKnownSource(source))
        s.source = source;
    s.lastReason = reasonCode;
    s.updatedAt = nowUtcIso();
    persistState(deviceId);
    emit deviceStateChanged(deviceId);
    if (externalStatusChange) {
        logSystem(QStringLiteral("status"), QStringLiteral("info"),
                  QStringLiteral("设备状态同步：%1 %2").arg(reasonCode, changed.join(QStringLiteral(","))), deviceId);
        emit stateChangedByDevice(deviceId, reasonCode, changed, source);
    }
    return true;
}

void DeviceService::setDeviceError(const QString &deviceId, const QString &error)
{
    if (!m_states.contains(deviceId))
        return;
    m_states[deviceId].lastError = error;
    m_states[deviceId].updatedAt = nowUtcIso();
    persistState(deviceId);
    emit deviceStateChanged(deviceId);
}

bool DeviceService::startListening(const QString &host, quint16 port, QString *error)
{
    QString listenError;
    if (!m_server->listen(host, port, &listenError)) {
        logSystem(QStringLiteral("system"), QStringLiteral("error"), listenError);
        if (error)
            *error = listenError;
        return false;
    }
    logSystem(QStringLiteral("system"), QStringLiteral("info"),
              QStringLiteral("Qt TCP 服务端开始监听 %1:%2").arg(m_server->host()).arg(m_server->port()));
    return true;
}

void DeviceService::stopListening()
{
    if (!m_server->isListening())
        return;
    logSystem(QStringLiteral("system"), QStringLiteral("info"), QStringLiteral("Qt TCP 服务端停止监听"));
    m_server->stop();
}

bool DeviceService::isListening() const
{
    return m_server->isListening();
}

QString DeviceService::listenEndpoint() const
{
    return QStringLiteral("%1:%2").arg(m_server->host()).arg(m_server->port());
}

QVector<DeviceLogEntry> DeviceService::listLogs(const DeviceLogFilter &filter, QString *error) const
{
    return m_repository->listDeviceLogs(filter, error);
}

QVector<ControlLogEntry> DeviceService::listControlLogs(int limit, QString *error) const
{
    return m_repository->listControlLogs(limit, error);
}

} // namespace smartpet
