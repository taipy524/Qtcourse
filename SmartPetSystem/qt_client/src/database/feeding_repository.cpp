#include "feeding_repository.h"

#include "protocol.h"
#include "time_utils.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace smartpet {

static const QString kPlanSelect = QStringLiteral(
    "SELECT p.id, p.pet_id, COALESCE(pet.name, ''), p.plan_name, p.feed_time, p.amount_g, p.enabled, p.created_at, p.updated_at "
    "FROM feeding_plan p LEFT JOIN pet_info pet ON pet.id = p.pet_id ");

static const QString kRecordSelect = QStringLiteral(
    "SELECT id, pet_id, pet_name, plan_id, plan_name, scheduled_date, trigger_type, request_id, planned_weight_g, "
    "actual_weight_g, status, source, failure_code, failure_message, occurred_at, created_at, updated_at "
    "FROM feeding_record ");

static FeedingPlan readPlan(const QSqlQuery &query)
{
    FeedingPlan plan;
    plan.id = query.value(0).toInt();
    plan.petId = query.value(1).toInt();
    plan.petName = query.value(2).toString();
    plan.planName = query.value(3).toString();
    plan.feedTime = query.value(4).toString();
    plan.amountG = query.value(5).toDouble();
    plan.enabled = query.value(6).toInt() != 0;
    plan.createdAt = query.value(7).toString();
    plan.updatedAt = query.value(8).toString();
    return plan;
}

static FeedingRecord readRecord(const QSqlQuery &query)
{
    FeedingRecord record;
    record.id = query.value(0).toInt();
    record.hasPet = !query.value(1).isNull();
    record.petId = record.hasPet ? query.value(1).toInt() : 0;
    record.petName = query.value(2).toString();
    record.hasPlan = !query.value(3).isNull();
    record.planId = record.hasPlan ? query.value(3).toInt() : 0;
    record.planName = query.value(4).toString();
    record.scheduledDate = query.value(5).toString();
    record.triggerType = query.value(6).toString();
    record.requestId = query.value(7).toString();
    record.plannedWeightG = query.value(8).toDouble();
    record.hasActualWeight = !query.value(9).isNull();
    record.actualWeightG = record.hasActualWeight ? query.value(9).toDouble() : 0.0;
    record.status = query.value(10).toString();
    record.source = query.value(11).toString();
    record.failureCode = query.value(12).toString();
    record.failureMessage = query.value(13).toString();
    record.occurredAt = query.value(14).toString();
    record.createdAt = query.value(15).toString();
    record.updatedAt = query.value(16).toString();
    return record;
}

FeedingRepository::FeedingRepository(DatabaseManager *db)
    : m_db(db)
{
}

QVector<FeedingPlan> FeedingRepository::queryPlans(const QString &suffix, QString *error) const
{
    QVector<FeedingPlan> plans;
    QSqlQuery query(m_db->database());
    if (!query.exec(kPlanSelect + suffix)) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("FeedingRepository::plans"), message);
        return plans;
    }
    while (query.next())
        plans.append(readPlan(query));
    return plans;
}

QVector<FeedingPlan> FeedingRepository::listPlans(QString *error) const
{
    return queryPlans(QStringLiteral("ORDER BY p.feed_time ASC, p.id ASC"), error);
}

QVector<FeedingPlan> FeedingRepository::enabledPlans(QString *error) const
{
    return queryPlans(QStringLiteral("WHERE p.enabled = 1 ORDER BY p.feed_time ASC, p.id ASC"), error);
}

bool FeedingRepository::getPlan(int id, FeedingPlan *out, QString *error) const
{
    QSqlQuery query(m_db->database());
    query.prepare(kPlanSelect + QStringLiteral("WHERE p.id = ?"));
    query.addBindValue(id);
    if (!query.exec() || !query.next()) {
        if (error)
            *error = query.lastError().isValid() ? query.lastError().text() : QStringLiteral("喂养计划不存在");
        return false;
    }
    if (out)
        *out = readPlan(query);
    return true;
}

int FeedingRepository::addPlan(const FeedingPlan &plan, QString *error)
{
    const QString now = nowUtcIso();
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("INSERT INTO feeding_plan(pet_id, plan_name, feed_time, amount_g, enabled, created_at, updated_at) "
                                 "VALUES(?, ?, ?, ?, ?, ?, ?)"));
    query.addBindValue(plan.petId);
    query.addBindValue(plan.planName);
    query.addBindValue(plan.feedTime);
    query.addBindValue(plan.amountG);
    query.addBindValue(plan.enabled ? 1 : 0);
    query.addBindValue(now);
    query.addBindValue(now);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("FeedingRepository::addPlan"), message);
        return 0;
    }
    return query.lastInsertId().toInt();
}

bool FeedingRepository::updatePlan(const FeedingPlan &plan, QString *error)
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("UPDATE feeding_plan SET pet_id = ?, plan_name = ?, feed_time = ?, amount_g = ?, enabled = ?, updated_at = ? WHERE id = ?"));
    query.addBindValue(plan.petId);
    query.addBindValue(plan.planName);
    query.addBindValue(plan.feedTime);
    query.addBindValue(plan.amountG);
    query.addBindValue(plan.enabled ? 1 : 0);
    query.addBindValue(nowUtcIso());
    query.addBindValue(plan.id);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("FeedingRepository::updatePlan"), message);
        return false;
    }
    if (query.numRowsAffected() == 0) {
        if (error)
            *error = QStringLiteral("喂养计划不存在");
        return false;
    }
    return true;
}

bool FeedingRepository::removePlan(int id, QString *error)
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("DELETE FROM feeding_plan WHERE id = ?"));
    query.addBindValue(id);
    if (!query.exec() || query.numRowsAffected() == 0) {
        if (error)
            *error = query.lastError().isValid() ? query.lastError().text() : QStringLiteral("喂养计划不存在");
        return false;
    }
    return true;
}

bool FeedingRepository::setPlanEnabled(int id, bool enabled, QString *error)
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("UPDATE feeding_plan SET enabled = ?, updated_at = ? WHERE id = ?"));
    query.addBindValue(enabled ? 1 : 0);
    query.addBindValue(nowUtcIso());
    query.addBindValue(id);
    if (!query.exec() || query.numRowsAffected() == 0) {
        if (error)
            *error = query.lastError().isValid() ? query.lastError().text() : QStringLiteral("喂养计划不存在");
        return false;
    }
    return true;
}

int FeedingRepository::createRecord(const FeedingRecord &record, QString *error)
{
    const QString now = nowUtcIso();
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral(
        "INSERT INTO feeding_record(pet_id, pet_name, plan_id, plan_name, scheduled_date, trigger_type, request_id, "
        "planned_weight_g, actual_weight_g, status, source, failure_code, failure_message, occurred_at, created_at, updated_at) "
        "VALUES(?, COALESCE(?, ''), ?, COALESCE(?, ''), ?, COALESCE(?, ''), ?, ?, NULL, ?, COALESCE(?, 'simulation'), "
        "COALESCE(?, ''), COALESCE(?, ''), ?, ?, ?)"));
    if (record.hasPet && record.petId > 0)
        query.addBindValue(record.petId);
    else
        query.addBindValue(QVariant(QVariant::Int));
    query.addBindValue(record.petName);
    if (record.hasPlan && record.planId > 0)
        query.addBindValue(record.planId);
    else
        query.addBindValue(QVariant(QVariant::Int));
    query.addBindValue(record.planName);
    if (record.scheduledDate.isEmpty())
        query.addBindValue(QVariant(QVariant::String));
    else
        query.addBindValue(record.scheduledDate);
    query.addBindValue(record.triggerType);
    query.addBindValue(record.requestId);
    query.addBindValue(record.plannedWeightG);
    query.addBindValue(record.status.isEmpty() ? QStringLiteral("pending") : record.status);
    query.addBindValue(record.source.isEmpty() ? simulationSource() : record.source);
    query.addBindValue(record.failureCode);
    query.addBindValue(record.failureMessage);
    query.addBindValue(record.occurredAt.isEmpty() ? now : record.occurredAt);
    query.addBindValue(now);
    query.addBindValue(now);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("FeedingRepository::createRecord"), message);
        return 0;
    }
    return query.lastInsertId().toInt();
}

bool FeedingRepository::claimScheduledRecord(const FeedingPlan &plan, const QString &localDate,
                                             const QString &requestId, const QString &source,
                                             const QString &occurredAt, int *recordId,
                                             bool *claimed, QString *error)
{
    if (claimed)
        *claimed = false;
    FeedingRecord record;
    record.hasPet = true;
    record.petId = plan.petId;
    record.petName = plan.petName;
    record.hasPlan = true;
    record.planId = plan.id;
    record.planName = plan.planName;
    record.scheduledDate = localDate;
    record.triggerType = QStringLiteral("scheduled");
    record.requestId = requestId;
    record.plannedWeightG = plan.amountG;
    record.status = QStringLiteral("pending");
    record.source = source;
    record.occurredAt = occurredAt;

    const QString now = nowUtcIso();
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral(
        "INSERT INTO feeding_record(pet_id, pet_name, plan_id, plan_name, scheduled_date, trigger_type, request_id, "
        "planned_weight_g, status, source, occurred_at, created_at, updated_at) "
        "VALUES(?, COALESCE(?, ''), ?, COALESCE(?, ''), ?, 'scheduled', ?, ?, 'pending', COALESCE(?, 'simulation'), ?, ?, ?)"));
    query.addBindValue(plan.petId);
    query.addBindValue(plan.petName);
    query.addBindValue(plan.id);
    query.addBindValue(plan.planName);
    query.addBindValue(localDate);
    query.addBindValue(requestId);
    query.addBindValue(plan.amountG);
    query.addBindValue(source);
    query.addBindValue(occurredAt);
    query.addBindValue(now);
    query.addBindValue(now);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (message.contains(QStringLiteral("UNIQUE constraint failed"), Qt::CaseInsensitive)) {
            if (claimed)
                *claimed = false;
            return true;
        }
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("FeedingRepository::claimScheduledRecord"), message);
        return false;
    }
    if (claimed)
        *claimed = true;
    if (recordId)
        *recordId = query.lastInsertId().toInt();
    return true;
}

bool FeedingRepository::markRecordExecuting(int id, QString *error)
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("UPDATE feeding_record SET status = 'executing', updated_at = ? WHERE id = ? AND status = 'pending'"));
    query.addBindValue(nowUtcIso());
    query.addBindValue(id);
    if (!query.exec() || query.numRowsAffected() == 0) {
        if (error)
            *error = query.lastError().isValid() ? query.lastError().text() : QStringLiteral("喂食记录不存在或状态不可变更");
        return false;
    }
    return true;
}

bool FeedingRepository::completeRecord(int id, double actualWeightG, const QString &occurredAt, QString *error)
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("UPDATE feeding_record SET status = 'completed', actual_weight_g = ?, failure_code = '', failure_message = '', occurred_at = ?, updated_at = ? WHERE id = ?"));
    query.addBindValue(actualWeightG);
    query.addBindValue(occurredAt.isEmpty() ? nowUtcIso() : occurredAt);
    query.addBindValue(nowUtcIso());
    query.addBindValue(id);
    if (!query.exec() || query.numRowsAffected() == 0) {
        if (error)
            *error = query.lastError().isValid() ? query.lastError().text() : QStringLiteral("喂食记录不存在");
        return false;
    }
    return true;
}

bool FeedingRepository::failRecord(int id, const QString &status, const QString &failureCode,
                                   const QString &failureMessage, QString *error)
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("UPDATE feeding_record SET status = ?, failure_code = COALESCE(?, ''), failure_message = COALESCE(?, ''), actual_weight_g = NULL, updated_at = ? WHERE id = ?"));
    query.addBindValue(status == QStringLiteral("timeout") ? QStringLiteral("timeout") : QStringLiteral("failed"));
    query.addBindValue(failureCode);
    query.addBindValue(failureMessage);
    query.addBindValue(nowUtcIso());
    query.addBindValue(id);
    if (!query.exec() || query.numRowsAffected() == 0) {
        if (error)
            *error = query.lastError().isValid() ? query.lastError().text() : QStringLiteral("喂食记录不存在");
        return false;
    }
    return true;
}

bool FeedingRepository::getRecord(int id, FeedingRecord *out, QString *error) const
{
    QSqlQuery query(m_db->database());
    query.prepare(kRecordSelect + QStringLiteral("WHERE id = ?"));
    query.addBindValue(id);
    if (!query.exec() || !query.next()) {
        if (error)
            *error = query.lastError().isValid() ? query.lastError().text() : QStringLiteral("喂食记录不存在");
        return false;
    }
    if (out)
        *out = readRecord(query);
    return true;
}

QVector<FeedingRecord> FeedingRepository::listRecords(const QString &fromUtc, const QString &toUtc, int petId,
                                                      int limit, QString *error) const
{
    QVector<FeedingRecord> records;
    QString sql = kRecordSelect + QStringLiteral("WHERE 1 = 1");
    QVariantList binds;
    if (!fromUtc.isEmpty()) {
        sql += QStringLiteral(" AND occurred_at >= ?");
        binds << fromUtc;
    }
    if (!toUtc.isEmpty()) {
        sql += QStringLiteral(" AND occurred_at < ?");
        binds << toUtc;
    }
    if (petId > 0) {
        sql += QStringLiteral(" AND pet_id = ?");
        binds << petId;
    }
    sql += QStringLiteral(" ORDER BY occurred_at DESC, id DESC LIMIT ?");
    binds << qMax(1, limit);

    QSqlQuery query(m_db->database());
    query.prepare(sql);
    for (const QVariant &value : binds)
        query.addBindValue(value);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("FeedingRepository::listRecords"), message);
        return records;
    }
    while (query.next())
        records.append(readRecord(query));
    return records;
}

bool FeedingRepository::saveFeederState(const QString &deviceId, double capacityG, double stockG,
                                        const QString &source, const QString &updatedAt, QString *error)
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO feeder_state(device_id, capacity_g, stock_g, source, updated_at) VALUES(?, ?, ?, ?, ?)"));
    query.addBindValue(deviceId);
    query.addBindValue(capacityG);
    query.addBindValue(stockG);
    query.addBindValue(source);
    query.addBindValue(updatedAt.isEmpty() ? nowUtcIso() : updatedAt);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("FeedingRepository::saveFeederState"), message);
        return false;
    }
    return true;
}

bool FeedingRepository::feederState(const QString &deviceId, FeederState *out, QString *error) const
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("SELECT device_id, capacity_g, stock_g, source, updated_at FROM feeder_state WHERE device_id = ?"));
    query.addBindValue(deviceId);
    if (!query.exec()) {
        if (error)
            *error = query.lastError().text();
        return false;
    }
    if (!query.next()) {
        if (error)
            *error = QStringLiteral("暂无投喂器状态");
        return false;
    }
    if (out) {
        out->deviceId = query.value(0).toString();
        out->capacityG = query.value(1).toDouble();
        out->stockG = query.value(2).toDouble();
        out->source = query.value(3).toString();
        out->updatedAt = query.value(4).toString();
    }
    return true;
}

} // namespace smartpet
