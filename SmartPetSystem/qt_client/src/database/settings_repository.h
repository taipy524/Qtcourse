#pragma once

#include "database.h"

namespace smartpet {

class SettingsRepository
{
public:
    explicit SettingsRepository(DatabaseManager *db);

    QString value(const QString &key, const QString &defaultValue = QString(), QString *error = nullptr) const;
    bool setValue(const QString &key, const QString &value, QString *error = nullptr);
    double doubleValue(const QString &key, double defaultValue, QString *error = nullptr) const;
    bool setDoubleValue(const QString &key, double value, QString *error = nullptr);

    static QString lowStockThresholdKey();

private:
    DatabaseManager *m_db = nullptr;
};

} // namespace smartpet
