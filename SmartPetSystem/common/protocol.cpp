#include "protocol.h"

#include "time_utils.h"

#include <QJsonArray>
#include <QUuid>
#include <cmath>

namespace smartpet {

const QString &protocolVersion()
{
    static const QString value = QStringLiteral("smartpet/1.0");
    return value;
}

QString simulationSource()
{
    return QStringLiteral("simulation");
}

QString hardwareSource()
{
    return QStringLiteral("hardware");
}

bool isKnownSource(const QString &source)
{
    return source == simulationSource() || source == hardwareSource();
}

QString makeRequestId()
{
    return QStringLiteral("req-") + QUuid::createUuid().toString(QUuid::WithoutBraces);
}

static bool isFiniteNumber(const QJsonValue &value, double *out = nullptr)
{
    if (!value.isDouble())
        return false;
    const double number = value.toDouble();
    if (!std::isfinite(number))
        return false;
    if (out)
        *out = number;
    return true;
}

QJsonObject Thresholds::toJson() const
{
    QJsonObject object;
    object.insert(QStringLiteral("temp_low_c"), tempLowC);
    object.insert(QStringLiteral("temp_high_c"), tempHighC);
    object.insert(QStringLiteral("temp_hysteresis_c"), tempHysteresisC);
    object.insert(QStringLiteral("humidity_low_pct"), humidityLowPct);
    object.insert(QStringLiteral("humidity_high_pct"), humidityHighPct);
    object.insert(QStringLiteral("humidity_hysteresis_pct"), humidityHysteresisPct);
    object.insert(QStringLiteral("light_on_below_lux"), lightOnBelowLux);
    object.insert(QStringLiteral("light_off_above_lux"), lightOffAboveLux);
    return object;
}

bool Thresholds::fromJson(const QJsonObject &object, Thresholds *out, QString *error)
{
    Thresholds value;
    const bool ok = isFiniteNumber(object.value(QStringLiteral("temp_low_c")), &value.tempLowC)
        && isFiniteNumber(object.value(QStringLiteral("temp_high_c")), &value.tempHighC)
        && isFiniteNumber(object.value(QStringLiteral("temp_hysteresis_c")), &value.tempHysteresisC)
        && isFiniteNumber(object.value(QStringLiteral("humidity_low_pct")), &value.humidityLowPct)
        && isFiniteNumber(object.value(QStringLiteral("humidity_high_pct")), &value.humidityHighPct)
        && isFiniteNumber(object.value(QStringLiteral("humidity_hysteresis_pct")), &value.humidityHysteresisPct)
        && isFiniteNumber(object.value(QStringLiteral("light_on_below_lux")), &value.lightOnBelowLux)
        && isFiniteNumber(object.value(QStringLiteral("light_off_above_lux")), &value.lightOffAboveLux);
    if (!ok) {
        if (error)
            *error = QStringLiteral("阈值字段缺失或不是数值");
        return false;
    }
    if (!validate(value, error))
        return false;
    if (out)
        *out = value;
    return true;
}

bool Thresholds::validate(const Thresholds &v, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    if (!std::isfinite(v.tempLowC) || !std::isfinite(v.tempHighC) || !std::isfinite(v.tempHysteresisC)
        || !std::isfinite(v.humidityLowPct) || !std::isfinite(v.humidityHighPct) || !std::isfinite(v.humidityHysteresisPct)
        || !std::isfinite(v.lightOnBelowLux) || !std::isfinite(v.lightOffAboveLux))
        return fail(QStringLiteral("阈值必须是有限数值"));
    if (v.tempLowC < -40.0 || v.tempHighC > 80.0 || v.tempLowC >= v.tempHighC)
        return fail(QStringLiteral("温度阈值必须满足 -40 ≤ 下限 < 上限 ≤ 80"));
    if (v.tempHysteresisC < 0.0 || v.tempHysteresisC >= v.tempHighC - v.tempLowC)
        return fail(QStringLiteral("温度回差必须为不小于 0 且小于上限与下限之差"));
    if (v.humidityLowPct < 0.0 || v.humidityHighPct > 100.0 || v.humidityLowPct >= v.humidityHighPct)
        return fail(QStringLiteral("湿度阈值必须满足 0 ≤ 下限 < 上限 ≤ 100"));
    if (v.humidityHysteresisPct < 0.0 || v.humidityHysteresisPct >= v.humidityHighPct - v.humidityLowPct)
        return fail(QStringLiteral("湿度回差必须为不小于 0 且小于上限与下限之差"));
    if (v.lightOnBelowLux < 0.0 || v.lightOffAboveLux > 200000.0 || v.lightOnBelowLux >= v.lightOffAboveLux)
        return fail(QStringLiteral("光照阈值必须满足 0 ≤ 开灯阈值 < 关灯阈值 ≤ 200000"));
    if (v.lightOffAboveLux - v.lightOnBelowLux < 1.0)
        return fail(QStringLiteral("开灯阈值与关灯阈值之间至少保留 1 lx 回差"));
    return true;
}

QJsonObject DeviceSnapshot::toJson() const
{
    QJsonObject object;
    object.insert(QStringLiteral("mode"), mode);
    object.insert(QStringLiteral("light_on"), lightOn);
    object.insert(QStringLiteral("motor_on"), motorOn);
    object.insert(QStringLiteral("thresholds"), thresholds.toJson());
    QJsonObject feeder;
    feeder.insert(QStringLiteral("present"), hasFeeder);
    feeder.insert(QStringLiteral("capacity_g"), feederCapacityG);
    feeder.insert(QStringLiteral("stock_g"), feederStockG);
    if (hasFeeder) {
        feeder.insert(QStringLiteral("auto_mode"), feederAutoMode);
        feeder.insert(QStringLiteral("auto_threshold_g"), feederAutoThresholdG);
        feeder.insert(QStringLiteral("auto_add_g"), feederAutoAddG);
    }
    object.insert(QStringLiteral("feeder"), feeder);
    return object;
}

bool DeviceSnapshot::fromJson(const QJsonObject &object, DeviceSnapshot *out, QString *error)
{
    DeviceSnapshot value;
    const QJsonValue modeValue = object.value(QStringLiteral("mode"));
    if (!modeValue.isString())
        return false;
    value.mode = modeValue.toString();
    if (value.mode != QStringLiteral("auto") && value.mode != QStringLiteral("manual")) {
        if (error)
            *error = QStringLiteral("mode 只能是 auto 或 manual");
        return false;
    }
    if (!object.value(QStringLiteral("light_on")).isBool() || !object.value(QStringLiteral("motor_on")).isBool()) {
        if (error)
            *error = QStringLiteral("light_on / motor_on 必须是布尔值");
        return false;
    }
    value.lightOn = object.value(QStringLiteral("light_on")).toBool();
    value.motorOn = object.value(QStringLiteral("motor_on")).toBool();

    const QJsonValue thresholdsValue = object.value(QStringLiteral("thresholds"));
    if (!thresholdsValue.isObject()
        || !Thresholds::fromJson(thresholdsValue.toObject(), &value.thresholds, error))
        return false;

    const QJsonValue feederValue = object.value(QStringLiteral("feeder"));
    if (!feederValue.isObject()) {
        if (error)
            *error = QStringLiteral("缺少 feeder 对象");
        return false;
    }
    const QJsonObject feeder = feederValue.toObject();
    if (!feeder.value(QStringLiteral("present")).isBool()) {
        if (error)
            *error = QStringLiteral("feeder.present 必须是布尔值");
        return false;
    }
    value.hasFeeder = feeder.value(QStringLiteral("present")).toBool();
    if (!isFiniteNumber(feeder.value(QStringLiteral("capacity_g")), &value.feederCapacityG)
        || !isFiniteNumber(feeder.value(QStringLiteral("stock_g")), &value.feederStockG)) {
        if (error)
            *error = QStringLiteral("投喂器容量或余量不是数值");
        return false;
    }
    if (value.feederCapacityG < 0.0 || value.feederStockG < 0.0
        || (value.hasFeeder && value.feederCapacityG <= 0.0)
        || value.feederStockG > value.feederCapacityG + 1e-6) {
        if (error)
            *error = QStringLiteral("投喂器容量/余量超出合法范围");
        return false;
    }
    if (feeder.contains(QStringLiteral("auto_mode"))) {
        if (!feeder.value(QStringLiteral("auto_mode")).isBool()) {
            if (error)
                *error = QStringLiteral("feeder.auto_mode 必须是布尔值");
            return false;
        }
        value.feederAutoMode = feeder.value(QStringLiteral("auto_mode")).toBool();
    }
    if (feeder.contains(QStringLiteral("auto_threshold_g"))) {
        if (!isFiniteNumber(feeder.value(QStringLiteral("auto_threshold_g")), &value.feederAutoThresholdG)) {
            if (error)
                *error = QStringLiteral("feeder.auto_threshold_g 必须是数值");
            return false;
        }
    }
    if (feeder.contains(QStringLiteral("auto_add_g"))) {
        if (!isFiniteNumber(feeder.value(QStringLiteral("auto_add_g")), &value.feederAutoAddG)) {
            if (error)
                *error = QStringLiteral("feeder.auto_add_g 必须是数值");
            return false;
        }
    }
    if (value.feederAutoThresholdG < 0.0 || value.feederAutoAddG < 0.0
        || value.feederAutoThresholdG > 5000.0 || value.feederAutoAddG > 5000.0) {
        if (error)
            *error = QStringLiteral("自动补粮阈值/补粮量超出合法范围");
        return false;
    }
    if (value.feederAutoMode) {
        if (!value.hasFeeder || value.feederAutoThresholdG <= 0.0 || value.feederAutoAddG <= 0.0
            || value.feederAutoThresholdG > value.feederCapacityG + 1e-6
            || value.feederAutoAddG > value.feederCapacityG + 1e-6) {
            if (error)
                *error = QStringLiteral("自动补粮规则需要有效投喂器，且阈值/补粮量不超过容量");
            return false;
        }
    }
    if (out)
        *out = value;
    return true;
}

bool validateHelloPayload(const QJsonObject &payload, QString *error)
{
    const QStringList requiredStrings = {
        QStringLiteral("device_name"), QStringLiteral("role"), QStringLiteral("model"),
        QStringLiteral("firmware_version")
    };
    for (const QString &key : requiredStrings) {
        if (!payload.value(key).isString() || payload.value(key).toString().trimmed().isEmpty()) {
            if (error)
                *error = QStringLiteral("hello 缺少字符串字段 %1").arg(key);
            return false;
        }
    }
    const QString role = payload.value(QStringLiteral("role")).toString();
    if (role != QStringLiteral("all_in_one") && role != QStringLiteral("environment_hub")
        && role != QStringLiteral("feeder") && role != QStringLiteral("gps_tracker")) {
        if (error)
            *error = QStringLiteral("未知设备角色: %1").arg(role);
        return false;
    }
    if (!payload.value(QStringLiteral("state")).isObject()) {
        if (error)
            *error = QStringLiteral("hello 缺少 state 快照");
        return false;
    }
    DeviceSnapshot snapshot;
    if (!DeviceSnapshot::fromJson(payload.value(QStringLiteral("state")).toObject(), &snapshot, error))
        return false;
    if (payload.contains(QStringLiteral("heartbeat_interval_ms"))) {
        double interval = 0.0;
        if (!isFiniteNumber(payload.value(QStringLiteral("heartbeat_interval_ms")), &interval)
            || interval < 50.0 || interval > 3600000.0) {
            if (error)
                *error = QStringLiteral("heartbeat_interval_ms 非法");
            return false;
        }
    }
    return true;
}

bool validateTelemetryPayload(const QJsonObject &payload, TelemetryData *out, QString *error)
{
    TelemetryData value;
    if (!isFiniteNumber(payload.value(QStringLiteral("temperature_c")), &value.temperatureC)
        || !isFiniteNumber(payload.value(QStringLiteral("humidity_pct")), &value.humidityPct)
        || !isFiniteNumber(payload.value(QStringLiteral("light_lux")), &value.lightLux)) {
        if (error)
            *error = QStringLiteral("遥测字段缺失或不是有限数值");
        return false;
    }
    if (value.temperatureC < -40.0 || value.temperatureC > 80.0) {
        if (error)
            *error = QStringLiteral("温度超出合理范围 [-40, 80] ℃: %1").arg(value.temperatureC);
        return false;
    }
    if (value.humidityPct < 0.0 || value.humidityPct > 100.0) {
        if (error)
            *error = QStringLiteral("湿度超出合理范围 [0, 100] %: %1").arg(value.humidityPct);
        return false;
    }
    if (value.lightLux < 0.0 || value.lightLux > 200000.0) {
        if (error)
            *error = QStringLiteral("光照超出合理范围 [0, 200000] lx: %1").arg(value.lightLux);
        return false;
    }
    if (out)
        *out = value;
    return true;
}

bool validateGpsPayload(const QJsonObject &payload, GpsData *out, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    GpsData value;
    const QJsonValue validValue = payload.value(QStringLiteral("valid"));
    if (!validValue.isBool())
        return fail(QStringLiteral("gps.valid 必须是布尔值"));
    value.valid = validValue.toBool();

    const QJsonValue statusValue = payload.value(QStringLiteral("status"));
    if (!statusValue.isString())
        return fail(QStringLiteral("gps.status 必须是字符串"));
    value.status = statusValue.toString();

    const auto optionalNullOrAbsent = [&payload](const QString &key) {
        return !payload.contains(key) || payload.value(key).isNull();
    };

    if (value.valid) {
        if (value.status != QStringLiteral("fixed"))
            return fail(QStringLiteral("gps valid=true 时 status 必须为 fixed"));
        if (!isFiniteNumber(payload.value(QStringLiteral("latitude")), &value.latitude)
            || !isFiniteNumber(payload.value(QStringLiteral("longitude")), &value.longitude))
            return fail(QStringLiteral("gps 有效定位缺少有限的 latitude/longitude"));
        if (value.latitude < -90.0 || value.latitude > 90.0)
            return fail(QStringLiteral("gps.latitude 超出范围 [-90, 90]"));
        if (value.longitude < -180.0 || value.longitude > 180.0)
            return fail(QStringLiteral("gps.longitude 超出范围 [-180, 180]"));
        // (0,0) is a legal geographic coordinate; validity is determined by
        // the fix status/valid flag, never by coordinate zero checks.
    } else {
        if (value.status != QStringLiteral("searching") && value.status != QStringLiteral("no_fix")
            && value.status != QStringLiteral("unavailable"))
            return fail(QStringLiteral("gps valid=false 时 status 必须为 searching/no_fix/unavailable"));
        if (!optionalNullOrAbsent(QStringLiteral("latitude"))
            || !optionalNullOrAbsent(QStringLiteral("longitude")))
            return fail(QStringLiteral("gps valid=false 时不得携带数值 latitude/longitude"));
        if (!optionalNullOrAbsent(QStringLiteral("altitude_m"))
            || !optionalNullOrAbsent(QStringLiteral("satellites")))
            return fail(QStringLiteral("gps valid=false 时不得携带数值 altitude_m/satellites"));
    }

    if (!optionalNullOrAbsent(QStringLiteral("altitude_m"))) {
        if (!isFiniteNumber(payload.value(QStringLiteral("altitude_m")), &value.altitudeM))
            return fail(QStringLiteral("gps.altitude_m 必须是有限数值"));
        value.hasAltitudeM = true;
    }
    if (!optionalNullOrAbsent(QStringLiteral("satellites"))) {
        double satellitesValue = 0.0;
        if (!isFiniteNumber(payload.value(QStringLiteral("satellites")), &satellitesValue)
            || std::floor(satellitesValue) != satellitesValue
            || satellitesValue < 0.0 || satellitesValue > 1024.0)
            return fail(QStringLiteral("gps.satellites 必须是 [0, 1024] 内的整数"));
        value.hasSatellites = true;
        value.satellites = static_cast<int>(satellitesValue);
    }

    if (out)
        *out = value;
    return true;
}

bool validateAckPayload(const QJsonObject &payload, AckData *out, QString *error)
{
    AckData value;
    if (!payload.value(QStringLiteral("command")).isString() || !payload.value(QStringLiteral("success")).isBool()
        || !payload.value(QStringLiteral("status")).isString()) {
        if (error)
            *error = QStringLiteral("ack 缺少 command/success/status");
        return false;
    }
    value.command = payload.value(QStringLiteral("command")).toString();
    value.success = payload.value(QStringLiteral("success")).toBool();
    value.status = payload.value(QStringLiteral("status")).toString();
    value.errorCode = payload.value(QStringLiteral("error_code")).toString();
    value.errorMessage = payload.value(QStringLiteral("error_message")).toString();
    if (payload.contains(QStringLiteral("result"))) {
        if (!payload.value(QStringLiteral("result")).isObject()) {
            if (error)
                *error = QStringLiteral("ack.result 必须是对象");
            return false;
        }
        value.result = payload.value(QStringLiteral("result")).toObject();
    }
    const QJsonValue stateValue = payload.value(QStringLiteral("state"));
    if (!stateValue.isObject() || !DeviceSnapshot::fromJson(stateValue.toObject(), &value.state, error))
        return false;

    if (value.success) {
        if (value.status != QStringLiteral("completed")) {
            if (error)
                *error = QStringLiteral("ack 成功时 status 必须为 completed");
            return false;
        }
    } else {
        if (value.status != QStringLiteral("failed") && value.status != QStringLiteral("rejected")) {
            if (error)
                *error = QStringLiteral("ack 失败时 status 必须为 failed 或 rejected");
            return false;
        }
        if (value.errorCode.trimmed().isEmpty()) {
            if (error)
                *error = QStringLiteral("失败的 ack 必须包含 error_code");
            return false;
        }
    }
    if (out)
        *out = value;
    return true;
}

bool validateStatusPayload(const QJsonObject &payload, StatusData *out, QString *error)
{
    StatusData value;
    if (!payload.value(QStringLiteral("state")).isObject()
        || !DeviceSnapshot::fromJson(payload.value(QStringLiteral("state")).toObject(), &value.state, error))
        return false;
    if (payload.contains(QStringLiteral("reason_code"))) {
        if (!payload.value(QStringLiteral("reason_code")).isString()) {
            if (error)
                *error = QStringLiteral("status.reason_code 必须是字符串");
            return false;
        }
        value.reasonCode = payload.value(QStringLiteral("reason_code")).toString();
    }
    if (payload.contains(QStringLiteral("changed"))) {
        if (!payload.value(QStringLiteral("changed")).isArray()) {
            if (error)
                *error = QStringLiteral("status.changed 必须是数组");
            return false;
        }
        for (const QJsonValue &item : payload.value(QStringLiteral("changed")).toArray()) {
            if (!item.isString()) {
                if (error)
                    *error = QStringLiteral("status.changed 只能包含字符串");
                return false;
            }
            value.changed << item.toString();
        }
    }
    if (out)
        *out = value;
    return true;
}

bool validateEventPayload(const QJsonObject &payload, QString *error)
{
    if (!payload.value(QStringLiteral("event")).isString() || payload.value(QStringLiteral("event")).toString().isEmpty()) {
        if (error)
            *error = QStringLiteral("event 报文缺少 event 字段");
        return false;
    }
    if (payload.contains(QStringLiteral("active")) && !payload.value(QStringLiteral("active")).isBool()) {
        if (error)
            *error = QStringLiteral("event.active 必须是布尔值");
        return false;
    }
    return true;
}

bool validateCommandPayload(const QJsonObject &payload, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    const QJsonValue commandValue = payload.value(QStringLiteral("command"));
    if (!commandValue.isString())
        return fail(QStringLiteral("command 必须是字符串"));
    const QString command = commandValue.toString();
    const QJsonValue paramsValue = payload.value(QStringLiteral("params"));
    if (!paramsValue.isObject())
        return fail(QStringLiteral("command.params 必须是对象"));
    const QJsonObject params = paramsValue.toObject();

    if (command == QStringLiteral("set_light") || command == QStringLiteral("set_motor")) {
        if (!params.value(QStringLiteral("on")).isBool())
            return fail(QStringLiteral("%1 需要布尔参数 on").arg(command));
        return true;
    }
    if (command == QStringLiteral("set_mode")) {
        const QString mode = params.value(QStringLiteral("mode")).toString();
        if (mode != QStringLiteral("auto") && mode != QStringLiteral("manual"))
            return fail(QStringLiteral("set_mode 需要 mode=auto|manual"));
        return true;
    }
    if (command == QStringLiteral("set_thresholds")) {
        if (!params.value(QStringLiteral("thresholds")).isObject())
            return fail(QStringLiteral("set_thresholds 需要 thresholds 对象"));
        return Thresholds::fromJson(params.value(QStringLiteral("thresholds")).toObject(), nullptr, error);
    }
    if (command == QStringLiteral("feed")) {
        double weight = 0.0;
        if (!isFiniteNumber(params.value(QStringLiteral("weight_g")), &weight) || weight <= 0.0 || weight > 5000.0)
            return fail(QStringLiteral("feed.weight_g 必须是 (0, 5000] 内的数值"));
        return true;
    }
    if (command == QStringLiteral("refill")) {
        double amount = 0.0;
        if (!isFiniteNumber(params.value(QStringLiteral("amount_g")), &amount) || amount <= 0.0 || amount > 5000.0)
            return fail(QStringLiteral("refill.amount_g 必须是 (0, 5000] 内的数值"));
        return true;
    }
    if (command == QStringLiteral("set_feeder_auto")) {
        if (!params.value(QStringLiteral("enabled")).isBool())
            return fail(QStringLiteral("set_feeder_auto 需要布尔参数 enabled"));
        double threshold = 0.0;
        double add = 0.0;
        if (!isFiniteNumber(params.value(QStringLiteral("threshold_g")), &threshold)
            || threshold <= 0.0 || threshold > 5000.0)
            return fail(QStringLiteral("set_feeder_auto.threshold_g 必须是 (0, 5000] 内的数值"));
        if (!isFiniteNumber(params.value(QStringLiteral("add_g")), &add)
            || add <= 0.0 || add > 5000.0)
            return fail(QStringLiteral("set_feeder_auto.add_g 必须是 (0, 5000] 内的数值"));
        return true;
    }
    return fail(QStringLiteral("未知命令: %1").arg(command));
}

QJsonObject buildCommandPayload(const QString &command, const QJsonObject &params)
{
    QJsonObject payload;
    payload.insert(QStringLiteral("command"), command);
    payload.insert(QStringLiteral("params"), params);
    return payload;
}

QJsonObject makeDeviceMessage(const QString &deviceId, const QString &msgType, qint64 seq,
                              const QString &source, const QJsonObject &payload,
                              const QString &requestId, const QString &timestamp)
{
    QJsonObject root;
    root.insert(QStringLiteral("protocol"), protocolVersion());
    root.insert(QStringLiteral("device_id"), deviceId);
    root.insert(QStringLiteral("msg_type"), msgType);
    root.insert(QStringLiteral("seq"), static_cast<double>(seq));
    root.insert(QStringLiteral("timestamp"), timestamp.isEmpty() ? nowUtcIso() : timestamp);
    root.insert(QStringLiteral("source"), source);
    if (!requestId.isEmpty())
        root.insert(QStringLiteral("request_id"), requestId);
    root.insert(QStringLiteral("payload"), payload);
    return root;
}

QJsonObject makeCommandMessage(const QString &deviceId, const QString &requestId,
                               const QString &command, const QJsonObject &params,
                               const QString &timestamp)
{
    QJsonObject root;
    root.insert(QStringLiteral("protocol"), protocolVersion());
    root.insert(QStringLiteral("device_id"), deviceId);
    root.insert(QStringLiteral("msg_type"), QStringLiteral("command"));
    root.insert(QStringLiteral("request_id"), requestId);
    root.insert(QStringLiteral("timestamp"), timestamp.isEmpty() ? nowUtcIso() : timestamp);
    root.insert(QStringLiteral("payload"), buildCommandPayload(command, params));
    return root;
}

} // namespace smartpet
