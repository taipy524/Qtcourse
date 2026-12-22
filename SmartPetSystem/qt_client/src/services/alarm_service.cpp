#include "alarm_service.h"

#include "time_utils.h"

namespace smartpet {

AlarmService::AlarmService(AlarmRepository *repository, QObject *parent)
    : QObject(parent)
    , m_repository(repository)
{
}

void AlarmService::notifyChanged()
{
    emit activeCountChanged(activeCount());
    emit alarmsChanged();
}

int AlarmService::raiseCondition(const QString &dedupeKey, const QString &alarmType, const QString &title,
                                 const QString &message, const QString &deviceId, const QString &source,
                                 int petId, const QString &severity)
{
    QString error;
    if (m_repository->existsActive(dedupeKey, &error))
        return 0;
    AlarmRecord record;
    record.dedupeKey = dedupeKey;
    record.alarmType = alarmType;
    record.title = title;
    record.message = message;
    record.deviceId = deviceId;
    record.source = source;
    record.petId = petId;
    record.severity = severity;
    record.isActive = true;
    record.processStatus = QStringLiteral("unhandled");
    record.occurredAt = nowUtcIso();
    const int id = m_repository->insert(record, &error);
    if (id > 0)
        notifyChanged();
    return id;
}

bool AlarmService::recoverCondition(const QString &dedupeKey, const QString &recoveredAt)
{
    const bool wasActive = m_repository->existsActive(dedupeKey);
    if (!wasActive)
        return true;
    QString error;
    const bool ok = m_repository->recoverActive(dedupeKey, recoveredAt.isEmpty() ? nowUtcIso() : recoveredAt, &error);
    if (ok)
        notifyChanged();
    return ok;
}

int AlarmService::reportEvent(const QString &alarmType, const QString &title, const QString &message,
                              const QString &deviceId, const QString &source, int petId,
                              const QString &severity)
{
    AlarmRecord record;
    record.alarmType = alarmType;
    record.title = title;
    record.message = message;
    record.deviceId = deviceId;
    record.source = source;
    record.petId = petId;
    record.severity = severity;
    record.isActive = false;
    record.recoveredAt = nowUtcIso();
    record.occurredAt = record.recoveredAt;
    record.processStatus = QStringLiteral("unhandled");
    QString error;
    const int id = m_repository->insert(record, &error);
    if (id > 0)
        notifyChanged();
    return id;
}

void AlarmService::closeConditionsFromPreviousSession()
{
    const int before = activeCount();
    if (before == 0)
        return;
    QString error;
    m_repository->recoverAllActive(nowUtcIso(), &error);
    if (activeCount() != before)
        notifyChanged();
}

bool AlarmService::acknowledge(int id, QString *error)
{
    const bool ok = m_repository->acknowledge(id, nowUtcIso(), error);
    if (ok)
        notifyChanged();
    return ok;
}

bool AlarmService::process(int id, const QString &note, QString *error)
{
    if (note.trimmed().isEmpty()) {
        if (error)
            *error = QStringLiteral("处理说明不能为空");
        return false;
    }
    const bool ok = m_repository->process(id, note, nowUtcIso(), error);
    if (ok)
        notifyChanged();
    return ok;
}

bool AlarmService::get(int id, AlarmRecord *out, QString *error) const
{
    return m_repository->get(id, out, error);
}

QVector<AlarmRecord> AlarmService::list(const AlarmFilter &filter, QString *error) const
{
    return m_repository->list(filter, error);
}

int AlarmService::activeCount() const
{
    return m_repository->countActive();
}

bool AlarmService::isActive(const QString &dedupeKey) const
{
    return m_repository->existsActive(dedupeKey);
}

} // namespace smartpet
