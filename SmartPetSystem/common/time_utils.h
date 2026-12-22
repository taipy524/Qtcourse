#pragma once

#include <QDateTime>
#include <QString>

namespace smartpet {

// Canonical storage / wire format: UTC ISO-8601 with milliseconds, e.g. 2026-12-22T08:00:00.000Z
QString toUtcIso(const QDateTime &dateTime);
QString nowUtcIso();
// Parses an ISO-8601 timestamp that must carry an explicit UTC offset or Z.
bool parseIsoTimestamp(const QString &text, QDateTime *dateTime);
// Converts a UTC ISO string to local display text.
QString toLocalDisplay(const QString &utcIso, const QString &format = QStringLiteral("yyyy-MM-dd HH:mm:ss"));
QString localDateString(const QDate &date);
QDateTime startOfLocalDayUtc(const QDate &date);
QDateTime endOfLocalDayUtc(const QDate &date);

} // namespace smartpet
