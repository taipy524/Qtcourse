#include "protocol_codec.h"

#include "protocol.h"
#include "time_utils.h"

#include <QJsonDocument>
#include <QJsonParseError>
#include <cmath>

namespace smartpet {

static DecodedMessage failure(const QString &code, const QString &message)
{
    DecodedMessage result;
    result.ok = false;
    result.errorCode = code;
    result.error = message;
    return result;
}

static bool readPositiveInteger(const QJsonValue &value, qint64 *out)
{
    if (!value.isDouble())
        return false;
    const double number = value.toDouble();
    if (!std::isfinite(number) || number < 1.0 || number > 9007199254740991.0)
        return false;
    if (std::floor(number) != number)
        return false;
    *out = static_cast<qint64>(number);
    return true;
}

DecodedMessage decodeFrame(const QByteArray &frame, bool fromDevice, bool gpsTrackerSession)
{
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(frame, &parseError);
    if (parseError.error != QJsonParseError::NoError)
        return failure(QStringLiteral("INVALID_JSON"),
                       QStringLiteral("JSON 解析失败: %1 (offset %2)").arg(parseError.errorString()).arg(parseError.offset));
    if (!document.isObject())
        return failure(QStringLiteral("NOT_OBJECT"), QStringLiteral("报文顶层必须是 JSON 对象"));
    return decodeObject(document.object(), fromDevice, gpsTrackerSession);
}

DecodedMessage decodeObject(const QJsonObject &object, bool fromDevice, bool gpsTrackerSession)
{
    if (object.value(QStringLiteral("protocol")).toString() != protocolVersion())
        return failure(QStringLiteral("UNSUPPORTED_PROTOCOL"),
                       QStringLiteral("不支持的协议版本: %1").arg(object.value(QStringLiteral("protocol")).toString()));

    const QJsonValue deviceIdValue = object.value(QStringLiteral("device_id"));
    if (!deviceIdValue.isString() || deviceIdValue.toString().trimmed().isEmpty())
        return failure(QStringLiteral("MISSING_FIELD"), QStringLiteral("缺少 device_id"));
    if (deviceIdValue.toString().size() > 128)
        return failure(QStringLiteral("INVALID_FIELD"), QStringLiteral("device_id 过长"));

    const QJsonValue typeValue = object.value(QStringLiteral("msg_type"));
    if (!typeValue.isString() || typeValue.toString().isEmpty())
        return failure(QStringLiteral("MISSING_FIELD"), QStringLiteral("缺少 msg_type"));
    const QString msgType = typeValue.toString();

    const QJsonValue timestampValue = object.value(QStringLiteral("timestamp"));
    const bool hasTimestampKey = object.contains(QStringLiteral("timestamp"));
    const bool hasTimeSynced = object.contains(QStringLiteral("time_synced"));
    const QJsonValue timeSyncedValue = object.value(QStringLiteral("time_synced"));
    if (hasTimeSynced && !timeSyncedValue.isBool())
        return failure(QStringLiteral("INVALID_FIELD"), QStringLiteral("time_synced 必须是布尔值"));

    bool unsynchronized = false;
    bool timeSynced = true;
    if (hasTimestampKey && timestampValue.isNull()) {
        // Explicit pre-UTC envelope: only a GPS tracker (hello role or registered GPS session)
        // may use timestamp=null + time_synced=false. Environment messages keep the legacy rule.
        if (!fromDevice || !hasTimeSynced || timeSyncedValue.toBool())
            return failure(QStringLiteral("INVALID_FIELD"),
                           QStringLiteral("UTC 未同步必须同时使用 timestamp:null 和 time_synced:false"));
        if (msgType != QStringLiteral("hello") && msgType != QStringLiteral("heartbeat")
            && msgType != QStringLiteral("gps"))
            return failure(QStringLiteral("INVALID_FIELD"),
                           QStringLiteral("仅 gps_tracker 的 hello/heartbeat/gps 允许 UTC 未同步时间戳"));
        if (!object.value(QStringLiteral("payload")).isObject())
            return failure(QStringLiteral("MISSING_FIELD"), QStringLiteral("缺少 payload 对象"));
        const QJsonObject rawPayload = object.value(QStringLiteral("payload")).toObject();
        if (msgType == QStringLiteral("hello")) {
            if (rawPayload.value(QStringLiteral("role")).toString() != QStringLiteral("gps_tracker"))
                return failure(QStringLiteral("INVALID_FIELD"),
                               QStringLiteral("仅 gps_tracker 允许 UTC 未同步时间戳"));
        } else if (!gpsTrackerSession) {
            return failure(QStringLiteral("INVALID_FIELD"),
                           QStringLiteral("仅已登记的 gps_tracker 会话允许 UTC 未同步时间戳"));
        }
        unsynchronized = true;
        timeSynced = false;
    } else {
        QDateTime timestamp;
        if (!timestampValue.isString() || !parseIsoTimestamp(timestampValue.toString(), &timestamp))
            return failure(QStringLiteral("INVALID_FIELD"), QStringLiteral("timestamp 缺失或不是带时区的 ISO-8601 时间"));
        if (hasTimeSynced && !timeSyncedValue.toBool())
            return failure(QStringLiteral("INVALID_FIELD"), QStringLiteral("time_synced=false 时 timestamp 必须为 null"));
    }

    if (!object.value(QStringLiteral("payload")).isObject())
        return failure(QStringLiteral("MISSING_FIELD"), QStringLiteral("缺少 payload 对象"));
    const QJsonObject payload = object.value(QStringLiteral("payload")).toObject();

    QString semanticError;
    if (fromDevice) {
        static const QStringList allowedTypes = {
            QStringLiteral("hello"), QStringLiteral("heartbeat"), QStringLiteral("telemetry"),
            QStringLiteral("gps"), QStringLiteral("ack"), QStringLiteral("status"), QStringLiteral("event")
        };
        if (!allowedTypes.contains(msgType))
            return failure(QStringLiteral("UNSUPPORTED_MESSAGE"), QStringLiteral("设备侧不允许的消息类型: %1").arg(msgType));

        qint64 seq = 0;
        if (!readPositiveInteger(object.value(QStringLiteral("seq")), &seq))
            return failure(QStringLiteral("INVALID_FIELD"), QStringLiteral("seq 缺失或不是正整数"));

        const QString source = object.value(QStringLiteral("source")).toString();
        if (!isKnownSource(source))
            return failure(QStringLiteral("INVALID_FIELD"), QStringLiteral("source 必须为 simulation 或 hardware"));

        if (msgType == QStringLiteral("hello")) {
            if (!validateHelloPayload(payload, &semanticError))
                return failure(QStringLiteral("INVALID_PAYLOAD"), semanticError);
        } else if (msgType == QStringLiteral("telemetry")) {
            if (!validateTelemetryPayload(payload, nullptr, &semanticError))
                return failure(QStringLiteral("INVALID_PAYLOAD"), semanticError);
        } else if (msgType == QStringLiteral("gps")) {
            if (!validateGpsPayload(payload, nullptr, &semanticError))
                return failure(QStringLiteral("INVALID_PAYLOAD"), semanticError);
            if (unsynchronized && payload.value(QStringLiteral("valid")).toBool())
                return failure(QStringLiteral("INVALID_PAYLOAD"),
                               QStringLiteral("UTC 未同步的 gps 消息只能报告 valid=false"));
        } else if (msgType == QStringLiteral("ack")) {
            if (!object.value(QStringLiteral("request_id")).isString()
                || object.value(QStringLiteral("request_id")).toString().isEmpty())
                return failure(QStringLiteral("MISSING_FIELD"), QStringLiteral("ack 缺少 request_id"));
            if (!validateAckPayload(payload, nullptr, &semanticError))
                return failure(QStringLiteral("INVALID_PAYLOAD"), semanticError);
        } else if (msgType == QStringLiteral("status")) {
            if (!validateStatusPayload(payload, nullptr, &semanticError))
                return failure(QStringLiteral("INVALID_PAYLOAD"), semanticError);
        } else if (msgType == QStringLiteral("event")) {
            if (!validateEventPayload(payload, &semanticError))
                return failure(QStringLiteral("INVALID_PAYLOAD"), semanticError);
        }
    } else {
        if (msgType != QStringLiteral("command"))
            return failure(QStringLiteral("UNSUPPORTED_MESSAGE"), QStringLiteral("Qt 只应向设备发送 command"));
        const QJsonValue requestValue = object.value(QStringLiteral("request_id"));
        if (!requestValue.isString() || requestValue.toString().isEmpty())
            return failure(QStringLiteral("MISSING_FIELD"), QStringLiteral("command 缺少 request_id"));
        if (requestValue.toString().size() > 128)
            return failure(QStringLiteral("INVALID_FIELD"), QStringLiteral("request_id 过长"));
        if (!validateCommandPayload(payload, &semanticError))
            return failure(QStringLiteral("INVALID_PAYLOAD"), semanticError);
    }

    DecodedMessage result;
    result.ok = true;
    result.timeSynced = timeSynced;
    result.root = object;
    result.payload = payload;
    return result;
}

QByteArray encodeJsonLine(const QJsonObject &object)
{
    QByteArray json = QJsonDocument(object).toJson(QJsonDocument::Compact);
    json.append('\n');
    return json;
}

} // namespace smartpet
