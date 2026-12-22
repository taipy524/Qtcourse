#include "time_utils.h"

#include <QRegularExpression>

namespace smartpet {

QString toUtcIso(const QDateTime &dateTime)
{
    return dateTime.toUTC().toString(Qt::ISODateWithMs);
}

QString nowUtcIso()
{
    return toUtcIso(QDateTime::currentDateTimeUtc());
}

bool parseIsoTimestamp(const QString &text, QDateTime *dateTime)
{
    static const QRegularExpression zoneSuffix(QStringLiteral("(Z|[+-]\\d{2}:\\d{2})$"));
    if (!zoneSuffix.match(text.trimmed()).hasMatch())
        return false;
    const QDateTime parsed = QDateTime::fromString(text.trimmed(), Qt::ISODateWithMs);
    if (!parsed.isValid())
        return false;
    if (dateTime)
        *dateTime = parsed.toUTC();
    return true;
}

QString toLocalDisplay(const QString &utcIso, const QString &format)
{
    QDateTime dt;
    if (!parseIsoTimestamp(utcIso, &dt))
        return utcIso;
    return dt.toLocalTime().toString(format);
}

QString localDateString(const QDate &date)
{
    return date.toString(QStringLiteral("yyyy-MM-dd"));
}

QDateTime startOfLocalDayUtc(const QDate &date)
{
    return QDateTime(date, QTime(0, 0, 0), Qt::LocalTime).toUTC();
}

QDateTime endOfLocalDayUtc(const QDate &date)
{
    return QDateTime(date.addDays(1), QTime(0, 0, 0), Qt::LocalTime).toUTC();
}

} // namespace smartpet
