#include "gps_repository.h"

#include "protocol.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>
#include <cmath>

namespace smartpet {

GpsRepository::GpsRepository(DatabaseManager *db)
    : m_db(db)
{
}

int GpsRepository::addValidSample(const GpsSample &sample, QString *error)
{
    auto fail = [this, error](const QString &message) {
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("GpsRepository::addValidSample"), message);
        return 0;
    };

    if (!sample.valid)
        return fail(QStringLiteral("无效定位样本不能写入 GPS 轨迹表"));
    if (sample.deviceId.isEmpty() || sample.deviceId.size() > 128)
        return fail(QStringLiteral("GPS 设备标识无效"));
    if (!std::isfinite(sample.latitude) || sample.latitude < -90.0 || sample.latitude > 90.0)
        return fail(QStringLiteral("GPS 纬度超出范围 [-90, 90]"));
    if (!std::isfinite(sample.longitude) || sample.longitude < -180.0 || sample.longitude > 180.0)
        return fail(QStringLiteral("GPS 经度超出范围 [-180, 180]"));
    if (sample.receivedAt.isEmpty())
        return fail(QStringLiteral("GPS 接收时间不能为空"));
    if (!isKnownSource(sample.source))
        return fail(QStringLiteral("GPS 数据来源无效: %1").arg(sample.source));

    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral(
        "INSERT INTO gps_location(device_id, valid, latitude, longitude, device_timestamp, received_at, source) "
        "VALUES(?, 1, ?, ?, ?, ?, ?)"));
    query.addBindValue(sample.deviceId);
    query.addBindValue(sample.latitude);
    query.addBindValue(sample.longitude);
    if (sample.deviceTimestamp.isEmpty())
        query.addBindValue(QVariant(QVariant::String));
    else
        query.addBindValue(sample.deviceTimestamp);
    query.addBindValue(sample.receivedAt);
    query.addBindValue(sample.source);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("GpsRepository::addValidSample"), message);
        return 0;
    }
    return query.lastInsertId().toInt();
}

bool GpsRepository::latestValid(const QString &deviceId, GpsSample *out, QString *error) const
{
    if (deviceId.isEmpty())
        return false;
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral(
        "SELECT id, device_id, valid, latitude, longitude, COALESCE(device_timestamp, ''), received_at, source "
        "FROM gps_location WHERE device_id = ? AND valid = 1 "
        "ORDER BY received_at DESC, id DESC LIMIT 1"));
    query.addBindValue(deviceId);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("GpsRepository::latestValid"), message);
        return false;
    }
    if (!query.next())
        return false;
    if (out) {
        out->id = query.value(0).toInt();
        out->deviceId = query.value(1).toString();
        out->valid = query.value(2).toInt() != 0;
        out->latitude = query.value(3).toDouble();
        out->longitude = query.value(4).toDouble();
        out->deviceTimestamp = query.value(5).toString();
        out->receivedAt = query.value(6).toString();
        out->source = query.value(7).toString();
    }
    return true;
}

QVector<GpsSample> GpsRepository::queryTrack(const QString &deviceId, const QString &fromUtc,
                                             const QString &toUtc, int limit, QString *error) const
{
    QVector<GpsSample> samples;
    if (deviceId.isEmpty())
        return samples;

    QString sql = QStringLiteral(
        "SELECT id, device_id, valid, latitude, longitude, COALESCE(device_timestamp, ''), received_at, source "
        "FROM gps_location WHERE device_id = ? AND valid = 1");
    QVariantList binds;
    binds << deviceId;
    if (!fromUtc.isEmpty()) {
        sql += QStringLiteral(" AND received_at >= ?");
        binds << fromUtc;
    }
    if (!toUtc.isEmpty()) {
        sql += QStringLiteral(" AND received_at <= ?");
        binds << toUtc;
    }
    sql += QStringLiteral(" ORDER BY received_at ASC, id ASC LIMIT ?");
    const int effectiveLimit = qMin(limit > 0 ? limit : 5000, 5000);
    binds << effectiveLimit;

    QSqlQuery query(m_db->database());
    query.prepare(sql);
    for (const QVariant &value : binds)
        query.addBindValue(value);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("GpsRepository::queryTrack"), message);
        return samples;
    }
    while (query.next()) {
        GpsSample sample;
        sample.id = query.value(0).toInt();
        sample.deviceId = query.value(1).toString();
        sample.valid = query.value(2).toInt() != 0;
        sample.latitude = query.value(3).toDouble();
        sample.longitude = query.value(4).toDouble();
        sample.deviceTimestamp = query.value(5).toString();
        sample.receivedAt = query.value(6).toString();
        sample.source = query.value(7).toString();
        samples.append(sample);
    }
    return samples;
}

int GpsRepository::count(QString *error) const
{
    QSqlQuery query(m_db->database());
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM gps_location WHERE valid = 1")) || !query.next()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("GpsRepository::count"), message);
        return 0;
    }
    return query.value(0).toInt();
}

} // namespace smartpet
