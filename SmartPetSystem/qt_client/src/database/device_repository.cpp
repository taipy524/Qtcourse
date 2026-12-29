#include "device_repository.h"

#include "protocol.h"
#include "time_utils.h"

#include <QJsonDocument>
#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace smartpet {

DeviceRepository::DeviceRepository(DatabaseManager *db)
    : m_db(db)
{
}

bool DeviceRepository::saveDeviceState(const PersistedDeviceState &state, QString *error)
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral(
        "INSERT OR REPLACE INTO device_state(device_id, device_name, role, transport_connected, online, last_mode, "
        "light_on, motor_on, thresholds_json, feeder_capacity_g, feeder_stock_g, last_heartbeat_at, last_telemetry_at, "
        "last_error, source, updated_at) VALUES(?, COALESCE(?, ''), COALESCE(?, ''), ?, ?, ?, ?, ?, COALESCE(?, '{}'), ?, ?, ?, ?, COALESCE(?, ''), COALESCE(?, 'simulation'), ?)"));
    query.addBindValue(state.deviceId);
    query.addBindValue(state.deviceName);
    query.addBindValue(state.role);
    query.addBindValue(state.transportConnected ? 1 : 0);
    query.addBindValue(state.online ? 1 : 0);
    query.addBindValue(state.snapshot.mode);
    query.addBindValue(state.snapshot.lightOn ? 1 : 0);
    query.addBindValue(state.snapshot.motorOn ? 1 : 0);
    query.addBindValue(QString::fromUtf8(QJsonDocument(state.snapshot.thresholds.toJson()).toJson(QJsonDocument::Compact)));
    query.addBindValue(state.snapshot.feederCapacityG);
    query.addBindValue(state.snapshot.feederStockG);
    if (state.lastHeartbeatAt.isEmpty())
        query.addBindValue(QVariant(QVariant::String));
    else
        query.addBindValue(state.lastHeartbeatAt);
    if (state.lastTelemetryAt.isEmpty())
        query.addBindValue(QVariant(QVariant::String));
    else
        query.addBindValue(state.lastTelemetryAt);
    query.addBindValue(state.lastError);
    query.addBindValue(state.source);
    query.addBindValue(state.updatedAt.isEmpty() ? nowUtcIso() : state.updatedAt);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("DeviceRepository::saveDeviceState"), message);
        return false;
    }
    return true;
}

QVector<PersistedDeviceState> DeviceRepository::loadDeviceStates(QString *error) const
{
    QVector<PersistedDeviceState> states;
    QSqlQuery query(m_db->database());
    if (!query.exec(QStringLiteral(
            "SELECT device_id, device_name, role, transport_connected, online, last_mode, light_on, motor_on, thresholds_json, "
            "feeder_capacity_g, feeder_stock_g, last_heartbeat_at, last_telemetry_at, last_error, source, updated_at "
            "FROM device_state ORDER BY updated_at DESC"))) {
        if (error)
            *error = query.lastError().text();
        return states;
    }
    while (query.next()) {
        PersistedDeviceState state;
        state.deviceId = query.value(0).toString();
        state.deviceName = query.value(1).toString();
        state.role = query.value(2).toString();
        // A persisted row is never proof of a live connection after restart.
        state.transportConnected = false;
        state.online = false;
        state.snapshot.mode = query.value(5).toString();
        state.snapshot.lightOn = query.value(6).toInt() != 0;
        state.snapshot.motorOn = query.value(7).toInt() != 0;
        Thresholds thresholds;
        const QJsonDocument thresholdsDoc = QJsonDocument::fromJson(query.value(8).toString().toUtf8());
        if (thresholdsDoc.isObject() && Thresholds::fromJson(thresholdsDoc.object(), &thresholds))
            state.snapshot.thresholds = thresholds;
        state.snapshot.feederCapacityG = query.value(9).toDouble();
        state.snapshot.feederStockG = query.value(10).toDouble();
        // GPS devices never own a feeder; preserve legacy behavior for old environment/feeder roles.
        const bool gpsDevice = isGpsTrackerRole(state.role);
        state.snapshot.hasFeeder = !gpsDevice
            && (state.snapshot.feederCapacityG > 0.0
                || state.role == QStringLiteral("all_in_one")
                || state.role == QStringLiteral("feeder"));
        if (gpsDevice) {
            state.snapshot.feederCapacityG = 0.0;
            state.snapshot.feederStockG = 0.0;
        }
        state.lastHeartbeatAt = query.value(11).toString();
        state.lastTelemetryAt = query.value(12).toString();
        state.lastError = query.value(13).toString();
        state.source = query.value(14).toString();
        state.updatedAt = query.value(15).toString();
        states.append(state);
    }
    return states;
}

int DeviceRepository::insertDeviceLog(DeviceLogEntry *entry, QString *error)
{
    if (entry->createdAt.isEmpty())
        entry->createdAt = nowUtcIso();
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("INSERT INTO device_log(device_id, direction, category, level, msg_type, request_id, summary, raw_json, created_at) "
                                 "VALUES(?, COALESCE(?, ''), COALESCE(?, ''), COALESCE(?, ''), COALESCE(?, ''), COALESCE(?, ''), COALESCE(?, ''), COALESCE(?, ''), ?)"));
    if (entry->deviceId.isEmpty())
        query.addBindValue(QVariant(QVariant::String));
    else
        query.addBindValue(entry->deviceId);
    query.addBindValue(entry->direction);
    query.addBindValue(entry->category);
    query.addBindValue(entry->level);
    query.addBindValue(entry->msgType);
    query.addBindValue(entry->requestId);
    query.addBindValue(entry->summary);
    query.addBindValue(entry->rawJson);
    query.addBindValue(entry->createdAt);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("DeviceRepository::insertDeviceLog"), message);
        return 0;
    }
    entry->id = query.lastInsertId().toInt();
    return entry->id;
}

QVector<DeviceLogEntry> DeviceRepository::listDeviceLogs(const DeviceLogFilter &filter, QString *error) const
{
    QVector<DeviceLogEntry> logs;
    QString sql = QStringLiteral("SELECT id, device_id, direction, category, level, msg_type, request_id, summary, raw_json, created_at "
                                 "FROM device_log WHERE 1 = 1");
    QVariantList binds;
    if (!filter.category.isEmpty()) {
        sql += QStringLiteral(" AND category = ?");
        binds << filter.category;
    }
    if (!filter.level.isEmpty()) {
        sql += QStringLiteral(" AND level = ?");
        binds << filter.level;
    }
    sql += QStringLiteral(" ORDER BY id DESC LIMIT ?");
    binds << qMax(1, filter.limit);

    QSqlQuery query(m_db->database());
    query.prepare(sql);
    for (const QVariant &value : binds)
        query.addBindValue(value);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("DeviceRepository::listDeviceLogs"), message);
        return logs;
    }
    while (query.next()) {
        DeviceLogEntry entry;
        entry.id = query.value(0).toInt();
        entry.deviceId = query.value(1).toString();
        entry.direction = query.value(2).toString();
        entry.category = query.value(3).toString();
        entry.level = query.value(4).toString();
        entry.msgType = query.value(5).toString();
        entry.requestId = query.value(6).toString();
        entry.summary = query.value(7).toString();
        entry.rawJson = query.value(8).toString();
        entry.createdAt = query.value(9).toString();
        logs.append(entry);
    }
    return logs;
}

int DeviceRepository::insertControlLog(ControlLogEntry *entry, QString *error)
{
    if (entry->createdAt.isEmpty())
        entry->createdAt = nowUtcIso();
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral(
        "INSERT INTO control_log(device_id, request_id, command, trigger_type, params_json, reason_code, status, "
        "result_json, error_code, error_message, source, created_at, completed_at) "
        "VALUES(?, ?, ?, ?, COALESCE(?, '{}'), COALESCE(?, ''), ?, COALESCE(?, '{}'), COALESCE(?, ''), COALESCE(?, ''), COALESCE(?, ''), ?, ?)"));
    query.addBindValue(entry->deviceId);
    if (entry->requestId.isEmpty())
        query.addBindValue(QVariant(QVariant::String));
    else
        query.addBindValue(entry->requestId);
    query.addBindValue(entry->command);
    query.addBindValue(entry->triggerType);
    query.addBindValue(entry->paramsJson);
    query.addBindValue(entry->reasonCode);
    query.addBindValue(entry->status);
    query.addBindValue(entry->resultJson);
    query.addBindValue(entry->errorCode);
    query.addBindValue(entry->errorMessage);
    query.addBindValue(entry->source);
    query.addBindValue(entry->createdAt);
    if (entry->completedAt.isEmpty())
        query.addBindValue(QVariant(QVariant::String));
    else
        query.addBindValue(entry->completedAt);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("DeviceRepository::insertControlLog"), message);
        return 0;
    }
    entry->id = query.lastInsertId().toInt();
    return entry->id;
}

bool DeviceRepository::updateControlLog(int id, const QString &status, const QString &resultJson,
                                        const QString &errorCode, const QString &errorMessage,
                                        const QString &completedAt, const QString &reasonCode, QString *error)
{
    QSqlQuery query(m_db->database());
    if (reasonCode.isEmpty()) {
        query.prepare(QStringLiteral("UPDATE control_log SET status = ?, result_json = COALESCE(?, '{}'), error_code = COALESCE(?, ''), error_message = COALESCE(?, ''), completed_at = ? WHERE id = ?"));
    } else {
        query.prepare(QStringLiteral("UPDATE control_log SET status = ?, result_json = COALESCE(?, '{}'), error_code = COALESCE(?, ''), error_message = COALESCE(?, ''), completed_at = ?, reason_code = COALESCE(?, '') WHERE id = ?"));
    }
    query.addBindValue(status);
    query.addBindValue(resultJson);
    query.addBindValue(errorCode);
    query.addBindValue(errorMessage);
    if (completedAt.isEmpty())
        query.addBindValue(QVariant(QVariant::String));
    else
        query.addBindValue(completedAt);
    if (!reasonCode.isEmpty())
        query.addBindValue(reasonCode);
    query.addBindValue(id);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("DeviceRepository::updateControlLog"), message);
        return false;
    }
    return true;
}

QVector<ControlLogEntry> DeviceRepository::listControlLogs(int limit, QString *error) const
{
    QVector<ControlLogEntry> entries;
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("SELECT id, device_id, request_id, command, trigger_type, params_json, reason_code, status, "
                                 "result_json, error_code, error_message, source, created_at, completed_at "
                                 "FROM control_log ORDER BY id DESC LIMIT ?"));
    query.addBindValue(qMax(1, limit));
    if (!query.exec()) {
        if (error)
            *error = query.lastError().text();
        return entries;
    }
    while (query.next()) {
        ControlLogEntry entry;
        entry.id = query.value(0).toInt();
        entry.deviceId = query.value(1).toString();
        entry.requestId = query.value(2).toString();
        entry.command = query.value(3).toString();
        entry.triggerType = query.value(4).toString();
        entry.paramsJson = query.value(5).toString();
        entry.reasonCode = query.value(6).toString();
        entry.status = query.value(7).toString();
        entry.resultJson = query.value(8).toString();
        entry.errorCode = query.value(9).toString();
        entry.errorMessage = query.value(10).toString();
        entry.source = query.value(11).toString();
        entry.createdAt = query.value(12).toString();
        entry.completedAt = query.value(13).toString();
        entries.append(entry);
    }
    return entries;
}

} // namespace smartpet
