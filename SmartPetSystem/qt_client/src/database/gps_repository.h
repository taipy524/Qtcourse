#pragma once

#include "database.h"
#include "domain.h"

namespace smartpet {

class GpsRepository
{
public:
    explicit GpsRepository(DatabaseManager *db);

    // Only valid samples are accepted; invalid/out-of-range samples are rejected.
    int addValidSample(const GpsSample &sample, QString *error = nullptr);
    bool latestValid(const QString &deviceId, GpsSample *out, QString *error = nullptr) const;
    // Returns valid points ordered by received_at ASC, id ASC for Leaflet polylines.
    QVector<GpsSample> queryTrack(const QString &deviceId, const QString &fromUtc, const QString &toUtc,
                                  int limit = 5000, QString *error = nullptr) const;
    int count(QString *error = nullptr) const;

private:
    DatabaseManager *m_db = nullptr;
};

} // namespace smartpet
