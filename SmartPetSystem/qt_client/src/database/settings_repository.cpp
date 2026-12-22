#include "settings_repository.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace smartpet {

SettingsRepository::SettingsRepository(DatabaseManager *db)
    : m_db(db)
{
}

QString SettingsRepository::lowStockThresholdKey()
{
    return QStringLiteral("low_stock_threshold_g");
}

QString SettingsRepository::value(const QString &key, const QString &defaultValue, QString *error) const
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("SELECT value FROM app_setting WHERE key = ?"));
    query.addBindValue(key);
    if (!query.exec()) {
        if (error)
            *error = query.lastError().text();
        return defaultValue;
    }
    if (!query.next())
        return defaultValue;
    return query.value(0).toString();
}

bool SettingsRepository::setValue(const QString &key, const QString &value, QString *error)
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("INSERT OR REPLACE INTO app_setting(key, value) VALUES(?, ?)"));
    query.addBindValue(key);
    query.addBindValue(value);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("SettingsRepository::setValue"), message);
        return false;
    }
    return true;
}

double SettingsRepository::doubleValue(const QString &key, double defaultValue, QString *error) const
{
    const QString raw = value(key, QString(), error);
    if (raw.isEmpty())
        return defaultValue;
    bool ok = false;
    const double parsed = raw.toDouble(&ok);
    return ok ? parsed : defaultValue;
}

bool SettingsRepository::setDoubleValue(const QString &key, double value, QString *error)
{
    return setValue(key, QString::number(value, 'g', 12), error);
}

} // namespace smartpet
