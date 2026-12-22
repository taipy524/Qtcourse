#include "environment_repository.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace smartpet {

EnvironmentRepository::EnvironmentRepository(DatabaseManager *db)
    : m_db(db)
{
}

int EnvironmentRepository::addSample(const EnvSample &sample, QString *error)
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("INSERT INTO environment_data(device_id, temperature_c, humidity_pct, light_lux, "
                                 "device_timestamp, received_at, data_source) VALUES(?, ?, ?, ?, ?, ?, ?)"));
    query.addBindValue(sample.deviceId);
    query.addBindValue(sample.temperatureC);
    query.addBindValue(sample.humidityPct);
    query.addBindValue(sample.lightLux);
    query.addBindValue(sample.deviceTimestamp);
    query.addBindValue(sample.receivedAt);
    query.addBindValue(sample.source);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("EnvironmentRepository::addSample"), message);
        return 0;
    }
    return query.lastInsertId().toInt();
}

QVector<EnvSample> EnvironmentRepository::queryRange(const QString &fromUtc, const QString &toUtc,
                                                     int limit, QString *error) const
{
    QVector<EnvSample> samples;
    QString sql = QStringLiteral("SELECT id, device_id, temperature_c, humidity_pct, light_lux, device_timestamp, received_at, data_source "
                                 "FROM environment_data WHERE 1 = 1");
    QVariantList binds;
    if (!fromUtc.isEmpty()) {
        sql += QStringLiteral(" AND received_at >= ?");
        binds << fromUtc;
    }
    if (!toUtc.isEmpty()) {
        sql += QStringLiteral(" AND received_at <= ?");
        binds << toUtc;
    }
    sql += QStringLiteral(" ORDER BY received_at DESC, id DESC LIMIT ?");
    binds << qMax(1, limit);

    QSqlQuery query(m_db->database());
    query.prepare(sql);
    for (const QVariant &value : binds)
        query.addBindValue(value);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("EnvironmentRepository::queryRange"), message);
        return samples;
    }
    while (query.next()) {
        EnvSample sample;
        sample.id = query.value(0).toInt();
        sample.deviceId = query.value(1).toString();
        sample.temperatureC = query.value(2).toDouble();
        sample.humidityPct = query.value(3).toDouble();
        sample.lightLux = query.value(4).toDouble();
        sample.deviceTimestamp = query.value(5).toString();
        sample.receivedAt = query.value(6).toString();
        sample.source = query.value(7).toString();
        samples.append(sample);
    }
    return samples;
}

int EnvironmentRepository::count(QString *error) const
{
    QSqlQuery query(m_db->database());
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM environment_data")) || !query.next()) {
        if (error)
            *error = query.lastError().text();
        return 0;
    }
    return query.value(0).toInt();
}

} // namespace smartpet
