#include "alarm_repository.h"

#include "time_utils.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace smartpet {

static const QString kAlarmSelect = QStringLiteral(
    "SELECT id, device_id, pet_id, alarm_type, severity, title, message, dedupe_key, is_active, process_status, "
    "occurred_at, recovered_at, acknowledged_at, processed_at, handle_note, source FROM alarm_record ");

AlarmRepository::AlarmRepository(DatabaseManager *db)
    : m_db(db)
{
}

AlarmRecord AlarmRepository::readAlarm(const QSqlQuery &query)
{
    AlarmRecord record;
    record.id = query.value(0).toInt();
    record.deviceId = query.value(1).toString();
    record.petId = query.value(2).isNull() ? 0 : query.value(2).toInt();
    record.alarmType = query.value(3).toString();
    record.severity = query.value(4).toString();
    record.title = query.value(5).toString();
    record.message = query.value(6).toString();
    record.dedupeKey = query.value(7).toString();
    record.isActive = query.value(8).toInt() != 0;
    record.processStatus = query.value(9).toString();
    record.occurredAt = query.value(10).toString();
    record.recoveredAt = query.value(11).toString();
    record.acknowledgedAt = query.value(12).toString();
    record.processedAt = query.value(13).toString();
    record.handleNote = query.value(14).toString();
    record.source = query.value(15).toString();
    return record;
}

int AlarmRepository::insert(const AlarmRecord &record, QString *error)
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral(
        "INSERT INTO alarm_record(device_id, pet_id, alarm_type, severity, title, message, dedupe_key, is_active, "
        "process_status, occurred_at, recovered_at, source) VALUES(?, ?, ?, ?, ?, ?, ?, ?, 'unhandled', ?, ?, ?)"));
    if (record.deviceId.isEmpty())
        query.addBindValue(QVariant(QVariant::String));
    else
        query.addBindValue(record.deviceId);
    if (record.petId > 0)
        query.addBindValue(record.petId);
    else
        query.addBindValue(QVariant(QVariant::Int));
    query.addBindValue(record.alarmType);
    query.addBindValue(record.severity);
    query.addBindValue(record.title);
    query.addBindValue(record.message);
    if (record.dedupeKey.isEmpty())
        query.addBindValue(QVariant(QVariant::String));
    else
        query.addBindValue(record.dedupeKey);
    query.addBindValue(record.isActive ? 1 : 0);
    query.addBindValue(record.occurredAt.isEmpty() ? nowUtcIso() : record.occurredAt);
    if (record.recoveredAt.isEmpty())
        query.addBindValue(QVariant(QVariant::String));
    else
        query.addBindValue(record.recoveredAt);
    query.addBindValue(record.source);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("AlarmRepository::insert"), message);
        return 0;
    }
    return query.lastInsertId().toInt();
}

bool AlarmRepository::get(int id, AlarmRecord *out, QString *error) const
{
    QSqlQuery query(m_db->database());
    query.prepare(kAlarmSelect + QStringLiteral("WHERE id = ?"));
    query.addBindValue(id);
    if (!query.exec() || !query.next()) {
        if (error)
            *error = query.lastError().isValid() ? query.lastError().text() : QStringLiteral("报警记录不存在");
        return false;
    }
    if (out)
        *out = readAlarm(query);
    return true;
}

bool AlarmRepository::existsActive(const QString &dedupeKey, QString *error) const
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("SELECT 1 FROM alarm_record WHERE dedupe_key = ? AND is_active = 1 LIMIT 1"));
    query.addBindValue(dedupeKey);
    if (!query.exec()) {
        if (error)
            *error = query.lastError().text();
        return false;
    }
    return query.next();
}

bool AlarmRepository::recoverActive(const QString &dedupeKey, const QString &recoveredAt, QString *error)
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("UPDATE alarm_record SET is_active = 0, recovered_at = ? WHERE dedupe_key = ? AND is_active = 1"));
    query.addBindValue(recoveredAt.isEmpty() ? nowUtcIso() : recoveredAt);
    query.addBindValue(dedupeKey);
    if (!query.exec()) {
        if (error)
            *error = query.lastError().text();
        m_db->reportError(QStringLiteral("AlarmRepository::recoverActive"), query.lastError().text());
        return false;
    }
    return true;
}

bool AlarmRepository::recoverAllActive(const QString &recoveredAt, QString *error)
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("UPDATE alarm_record SET is_active = 0, recovered_at = ? WHERE is_active = 1"));
    query.addBindValue(recoveredAt.isEmpty() ? nowUtcIso() : recoveredAt);
    if (!query.exec()) {
        if (error)
            *error = query.lastError().text();
        return false;
    }
    return true;
}

bool AlarmRepository::acknowledge(int id, const QString &acknowledgedAt, QString *error)
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("UPDATE alarm_record SET process_status = 'acknowledged', acknowledged_at = ? WHERE id = ? AND process_status = 'unhandled'"));
    query.addBindValue(acknowledgedAt.isEmpty() ? nowUtcIso() : acknowledgedAt);
    query.addBindValue(id);
    if (!query.exec()) {
        if (error)
            *error = query.lastError().text();
        return false;
    }
    if (query.numRowsAffected() == 0) {
        if (error)
            *error = QStringLiteral("报警不存在或已确认/已处理");
        return false;
    }
    return true;
}

bool AlarmRepository::process(int id, const QString &note, const QString &processedAt, QString *error)
{
    if (note.trimmed().isEmpty()) {
        if (error)
            *error = QStringLiteral("处理说明不能为空");
        return false;
    }
    const QString at = processedAt.isEmpty() ? nowUtcIso() : processedAt;
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral(
        "UPDATE alarm_record SET process_status = 'processed', processed_at = ?, acknowledged_at = COALESCE(acknowledged_at, ?), handle_note = ? "
        "WHERE id = ? AND process_status != 'processed'"));
    query.addBindValue(at);
    query.addBindValue(at);
    query.addBindValue(note.trimmed());
    query.addBindValue(id);
    if (!query.exec()) {
        if (error)
            *error = query.lastError().text();
        return false;
    }
    if (query.numRowsAffected() == 0) {
        if (error)
            *error = QStringLiteral("报警不存在或已处理");
        return false;
    }
    return true;
}

QVector<AlarmRecord> AlarmRepository::list(const AlarmFilter &filter, QString *error) const
{
    QVector<AlarmRecord> alarms;
    QString sql = kAlarmSelect + QStringLiteral("WHERE 1 = 1");
    QVariantList binds;
    if (!filter.alarmType.isEmpty()) {
        sql += QStringLiteral(" AND alarm_type = ?");
        binds << filter.alarmType;
    }
    if (!filter.processStatus.isEmpty()) {
        sql += QStringLiteral(" AND process_status = ?");
        binds << filter.processStatus;
    }
    if (filter.activeFilter >= 0) {
        sql += QStringLiteral(" AND is_active = ?");
        binds << (filter.activeFilter == 1 ? 1 : 0);
    }
    if (!filter.fromUtc.isEmpty()) {
        sql += QStringLiteral(" AND occurred_at >= ?");
        binds << filter.fromUtc;
    }
    if (!filter.toUtc.isEmpty()) {
        sql += QStringLiteral(" AND occurred_at < ?");
        binds << filter.toUtc;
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
        m_db->reportError(QStringLiteral("AlarmRepository::list"), message);
        return alarms;
    }
    while (query.next())
        alarms.append(readAlarm(query));
    return alarms;
}

int AlarmRepository::countActive(QString *error) const
{
    QSqlQuery query(m_db->database());
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM alarm_record WHERE is_active = 1")) || !query.next()) {
        if (error)
            *error = query.lastError().text();
        return 0;
    }
    return query.value(0).toInt();
}

} // namespace smartpet
