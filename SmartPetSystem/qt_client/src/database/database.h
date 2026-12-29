#pragma once

#include <QObject>
#include <QSqlDatabase>
#include <QString>

namespace smartpet {

class DatabaseManager : public QObject
{
    Q_OBJECT
public:
    explicit DatabaseManager(QObject *parent = nullptr);
    ~DatabaseManager() override;

    bool open(const QString &filePath, QString *error = nullptr);
    void close();
    bool isOpen() const;
    QString databasePath() const { return m_path; }
    QSqlDatabase database() const;
    QString lastError() const { return m_lastError; }

    bool initializeSchema(QString *error = nullptr);
    // Forward-only, transactional migrations (current target: schema version 2 / gps_location).
    bool migrateSchema(QString *error = nullptr);
    void reportError(const QString &context, const QString &error);

signals:
    void databaseError(const QString &context, const QString &error);

private:
    bool execStatement(const QString &sql, QString *error);

    QString m_connectionName;
    QString m_path;
    QString m_lastError;
    bool m_open = false;
};

} // namespace smartpet
