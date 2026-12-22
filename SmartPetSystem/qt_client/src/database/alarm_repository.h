#pragma once

#include "database.h"
#include "domain.h"

class QSqlQuery;

namespace smartpet {

class AlarmRepository
{
public:
    explicit AlarmRepository(DatabaseManager *db);

    int insert(const AlarmRecord &record, QString *error = nullptr);
    bool get(int id, AlarmRecord *out, QString *error = nullptr) const;
    bool existsActive(const QString &dedupeKey, QString *error = nullptr) const;
    bool recoverActive(const QString &dedupeKey, const QString &recoveredAt, QString *error = nullptr);
    bool recoverAllActive(const QString &recoveredAt, QString *error = nullptr);
    bool acknowledge(int id, const QString &acknowledgedAt, QString *error = nullptr);
    bool process(int id, const QString &note, const QString &processedAt, QString *error = nullptr);
    QVector<AlarmRecord> list(const AlarmFilter &filter, QString *error = nullptr) const;
    int countActive(QString *error = nullptr) const;

private:
    static AlarmRecord readAlarm(const QSqlQuery &query);
    DatabaseManager *m_db = nullptr;
};

} // namespace smartpet
