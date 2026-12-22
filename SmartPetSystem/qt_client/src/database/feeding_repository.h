#pragma once

#include "database.h"
#include "domain.h"

namespace smartpet {

class FeedingRepository
{
public:
    explicit FeedingRepository(DatabaseManager *db);

    QVector<FeedingPlan> listPlans(QString *error = nullptr) const;
    QVector<FeedingPlan> enabledPlans(QString *error = nullptr) const;
    bool getPlan(int id, FeedingPlan *out, QString *error = nullptr) const;
    int addPlan(const FeedingPlan &plan, QString *error = nullptr);
    bool updatePlan(const FeedingPlan &plan, QString *error = nullptr);
    bool removePlan(int id, QString *error = nullptr);
    bool setPlanEnabled(int id, bool enabled, QString *error = nullptr);

    int createRecord(const FeedingRecord &record, QString *error = nullptr);
    bool claimScheduledRecord(const FeedingPlan &plan, const QString &localDate, const QString &requestId,
                              const QString &source, const QString &occurredAt,
                              int *recordId, bool *claimed, QString *error = nullptr);
    bool markRecordExecuting(int id, QString *error = nullptr);
    bool completeRecord(int id, double actualWeightG, const QString &occurredAt, QString *error = nullptr);
    bool failRecord(int id, const QString &status, const QString &failureCode,
                    const QString &failureMessage, QString *error = nullptr);
    bool getRecord(int id, FeedingRecord *out, QString *error = nullptr) const;
    QVector<FeedingRecord> listRecords(const QString &fromUtc, const QString &toUtc, int petId,
                                       int limit, QString *error = nullptr) const;

    bool saveFeederState(const QString &deviceId, double capacityG, double stockG,
                         const QString &source, const QString &updatedAt, QString *error = nullptr);
    bool feederState(const QString &deviceId, FeederState *out, QString *error = nullptr) const;

private:
    QVector<FeedingPlan> queryPlans(const QString &where, QString *error) const;
    DatabaseManager *m_db = nullptr;
};

} // namespace smartpet
