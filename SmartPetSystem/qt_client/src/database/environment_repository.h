#pragma once

#include "database.h"
#include "domain.h"

namespace smartpet {

class EnvironmentRepository
{
public:
    explicit EnvironmentRepository(DatabaseManager *db);

    int addSample(const EnvSample &sample, QString *error = nullptr);
    QVector<EnvSample> queryRange(const QString &fromUtc, const QString &toUtc, int limit,
                                  QString *error = nullptr) const;
    int count(QString *error = nullptr) const;

private:
    DatabaseManager *m_db = nullptr;
};

} // namespace smartpet
