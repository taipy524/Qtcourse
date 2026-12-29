#include "database.h"

#include <QDir>
#include <QFileInfo>
#include <QSqlError>
#include <QSqlQuery>
#include <QUuid>
#include <QVariant>

namespace smartpet {

DatabaseManager::DatabaseManager(QObject *parent)
    : QObject(parent)
    , m_connectionName(QStringLiteral("smartpet_db_") + QUuid::createUuid().toString(QUuid::WithoutBraces))
{
}

DatabaseManager::~DatabaseManager()
{
    close();
}

bool DatabaseManager::open(const QString &filePath, QString *error)
{
    close();
    const QFileInfo info(filePath);
    if (!QDir().mkpath(info.absolutePath())) {
        m_lastError = QStringLiteral("无法创建数据库目录: %1").arg(info.absolutePath());
        if (error)
            *error = m_lastError;
        return false;
    }
    m_path = info.absoluteFilePath();
    {
        QSqlDatabase db = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_connectionName);
        db.setDatabaseName(m_path);
        if (!db.open()) {
            m_lastError = QStringLiteral("打开数据库失败: %1").arg(db.lastError().text());
            if (error)
                *error = m_lastError;
            QSqlDatabase::removeDatabase(m_connectionName);
            return false;
        }
        QSqlQuery pragma(db);
        if (!pragma.exec(QStringLiteral("PRAGMA foreign_keys = ON"))) {
            m_lastError = QStringLiteral("启用外键失败: %1").arg(pragma.lastError().text());
            if (error)
                *error = m_lastError;
            db.close();
        } else if (!pragma.exec(QStringLiteral("PRAGMA busy_timeout = 5000"))) {
            m_lastError = QStringLiteral("设置 busy_timeout 失败: %1").arg(pragma.lastError().text());
            if (error)
                *error = m_lastError;
            db.close();
        } else {
            pragma.exec(QStringLiteral("PRAGMA journal_mode = WAL"));
            pragma.exec(QStringLiteral("PRAGMA synchronous = NORMAL"));
            m_open = true;
        }
    }
    if (!m_open) {
        QSqlDatabase::removeDatabase(m_connectionName);
        return false;
    }
    return true;
}

void DatabaseManager::close()
{
    if (QSqlDatabase::contains(m_connectionName)) {
        {
            QSqlDatabase db = QSqlDatabase::database(m_connectionName, false);
            if (db.isOpen())
                db.close();
        }
        QSqlDatabase::removeDatabase(m_connectionName);
    }
    m_open = false;
}

bool DatabaseManager::isOpen() const
{
    if (!m_open || !QSqlDatabase::contains(m_connectionName))
        return false;
    return QSqlDatabase::database(m_connectionName, false).isOpen();
}

QSqlDatabase DatabaseManager::database() const
{
    return QSqlDatabase::database(m_connectionName, false);
}

void DatabaseManager::reportError(const QString &context, const QString &error)
{
    m_lastError = error;
    emit databaseError(context, error);
}

bool DatabaseManager::execStatement(const QString &sql, QString *error)
{
    QSqlQuery query(database());
    if (!query.exec(sql)) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_lastError = message;
        emit databaseError(QStringLiteral("schema"), message);
        return false;
    }
    return true;
}

bool DatabaseManager::initializeSchema(QString *error)
{
    if (!isOpen()) {
        if (error)
            *error = QStringLiteral("数据库尚未打开");
        return false;
    }
    QSqlDatabase db = database();
    if (!db.transaction()) {
        if (error)
            *error = db.lastError().text();
        return false;
    }

    const QStringList statements = {
        QStringLiteral(R"SQL(
            CREATE TABLE IF NOT EXISTS pet_info (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                name TEXT NOT NULL,
                species TEXT NOT NULL,
                breed TEXT NOT NULL DEFAULT '',
                age_years REAL NOT NULL,
                weight_kg REAL NOT NULL,
                notes TEXT NOT NULL DEFAULT '',
                created_at TEXT NOT NULL,
                updated_at TEXT NOT NULL
            )
        )SQL"),
        QStringLiteral(R"SQL(
            CREATE TABLE IF NOT EXISTS feeding_plan (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                pet_id INTEGER NOT NULL REFERENCES pet_info(id) ON DELETE CASCADE,
                plan_name TEXT NOT NULL,
                feed_time TEXT NOT NULL,
                amount_g REAL NOT NULL CHECK(amount_g > 0),
                enabled INTEGER NOT NULL DEFAULT 1,
                created_at TEXT NOT NULL,
                updated_at TEXT NOT NULL
            )
        )SQL"),
        QStringLiteral(R"SQL(
            CREATE TABLE IF NOT EXISTS feeding_record (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                pet_id INTEGER REFERENCES pet_info(id) ON DELETE SET NULL,
                pet_name TEXT NOT NULL,
                plan_id INTEGER REFERENCES feeding_plan(id) ON DELETE SET NULL,
                plan_name TEXT NOT NULL DEFAULT '',
                scheduled_date TEXT,
                trigger_type TEXT NOT NULL CHECK(trigger_type IN ('manual','scheduled')),
                request_id TEXT NOT NULL,
                planned_weight_g REAL NOT NULL,
                actual_weight_g REAL,
                status TEXT NOT NULL CHECK(status IN ('pending','executing','completed','failed','timeout')),
                source TEXT NOT NULL DEFAULT 'simulation',
                failure_code TEXT NOT NULL DEFAULT '',
                failure_message TEXT NOT NULL DEFAULT '',
                occurred_at TEXT NOT NULL,
                created_at TEXT NOT NULL,
                updated_at TEXT NOT NULL
            )
        )SQL"),
        QStringLiteral("CREATE UNIQUE INDEX IF NOT EXISTS ux_feed_schedule ON feeding_record(plan_id, scheduled_date) "
                       "WHERE trigger_type = 'scheduled' AND scheduled_date IS NOT NULL"),
        QStringLiteral("CREATE UNIQUE INDEX IF NOT EXISTS ux_feed_request ON feeding_record(request_id)"),
        QStringLiteral(R"SQL(
            CREATE TABLE IF NOT EXISTS feeder_state (
                device_id TEXT PRIMARY KEY,
                capacity_g REAL NOT NULL,
                stock_g REAL NOT NULL,
                source TEXT NOT NULL DEFAULT 'simulation',
                updated_at TEXT NOT NULL
            )
        )SQL"),
        QStringLiteral(R"SQL(
            CREATE TABLE IF NOT EXISTS environment_data (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                device_id TEXT NOT NULL,
                temperature_c REAL NOT NULL,
                humidity_pct REAL NOT NULL,
                light_lux REAL NOT NULL,
                device_timestamp TEXT NOT NULL,
                received_at TEXT NOT NULL,
                data_source TEXT NOT NULL CHECK(data_source IN ('simulation','hardware'))
            )
        )SQL"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS ix_env_received ON environment_data(received_at)"),
        QStringLiteral(R"SQL(
            CREATE TABLE IF NOT EXISTS device_state (
                device_id TEXT PRIMARY KEY,
                device_name TEXT NOT NULL,
                role TEXT NOT NULL,
                transport_connected INTEGER NOT NULL DEFAULT 0,
                online INTEGER NOT NULL DEFAULT 0,
                last_mode TEXT NOT NULL DEFAULT 'manual',
                light_on INTEGER NOT NULL DEFAULT 0,
                motor_on INTEGER NOT NULL DEFAULT 0,
                thresholds_json TEXT NOT NULL,
                feeder_capacity_g REAL NOT NULL DEFAULT 0,
                feeder_stock_g REAL NOT NULL DEFAULT 0,
                last_heartbeat_at TEXT,
                last_telemetry_at TEXT,
                last_error TEXT NOT NULL DEFAULT '',
                source TEXT NOT NULL DEFAULT 'simulation',
                updated_at TEXT NOT NULL
            )
        )SQL"),
        QStringLiteral(R"SQL(
            CREATE TABLE IF NOT EXISTS control_log (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                device_id TEXT NOT NULL,
                request_id TEXT,
                command TEXT NOT NULL,
                trigger_type TEXT NOT NULL,
                params_json TEXT NOT NULL DEFAULT '{}',
                reason_code TEXT NOT NULL DEFAULT '',
                status TEXT NOT NULL,
                result_json TEXT NOT NULL DEFAULT '{}',
                error_code TEXT NOT NULL DEFAULT '',
                error_message TEXT NOT NULL DEFAULT '',
                source TEXT NOT NULL DEFAULT 'simulation',
                created_at TEXT NOT NULL,
                completed_at TEXT
            )
        )SQL"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS ix_control_created ON control_log(created_at)"),
        QStringLiteral(R"SQL(
            CREATE TABLE IF NOT EXISTS device_log (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                device_id TEXT,
                direction TEXT NOT NULL,
                category TEXT NOT NULL,
                level TEXT NOT NULL DEFAULT 'info',
                msg_type TEXT NOT NULL DEFAULT '',
                request_id TEXT NOT NULL DEFAULT '',
                summary TEXT NOT NULL,
                raw_json TEXT NOT NULL DEFAULT '',
                created_at TEXT NOT NULL
            )
        )SQL"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS ix_device_log_created ON device_log(created_at)"),
        QStringLiteral(R"SQL(
            CREATE TABLE IF NOT EXISTS alarm_record (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                device_id TEXT,
                pet_id INTEGER REFERENCES pet_info(id) ON DELETE SET NULL,
                alarm_type TEXT NOT NULL,
                severity TEXT NOT NULL DEFAULT 'warning',
                title TEXT NOT NULL,
                message TEXT NOT NULL,
                dedupe_key TEXT,
                is_active INTEGER NOT NULL DEFAULT 1,
                process_status TEXT NOT NULL DEFAULT 'unhandled'
                    CHECK(process_status IN ('unhandled','acknowledged','processed')),
                occurred_at TEXT NOT NULL,
                recovered_at TEXT,
                acknowledged_at TEXT,
                processed_at TEXT,
                handle_note TEXT NOT NULL DEFAULT '',
                source TEXT NOT NULL DEFAULT 'simulation'
            )
        )SQL"),
        QStringLiteral("CREATE UNIQUE INDEX IF NOT EXISTS ux_alarm_active ON alarm_record(dedupe_key) "
                       "WHERE is_active = 1 AND dedupe_key IS NOT NULL"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS ix_alarm_occurred ON alarm_record(occurred_at)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS app_setting (key TEXT PRIMARY KEY, value TEXT NOT NULL)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS schema_version (version INTEGER PRIMARY KEY)"),
        QStringLiteral("INSERT OR IGNORE INTO schema_version(version) VALUES (1)")
    };

    for (const QString &statement : statements) {
        QString statementError;
        if (!execStatement(statement, &statementError)) {
            db.rollback();
            if (error)
                *error = statementError;
            return false;
        }
    }
    if (!db.commit()) {
        if (error)
            *error = db.lastError().text();
        db.rollback();
        return false;
    }
    return migrateSchema(error);
}

bool DatabaseManager::migrateSchema(QString *error)
{
    if (!isOpen()) {
        if (error)
            *error = QStringLiteral("数据库尚未打开");
        return false;
    }
    QSqlDatabase db = database();
    int currentVersion = 0;
    {
        QSqlQuery versionQuery(db);
        if (!versionQuery.exec(QStringLiteral("SELECT COALESCE(MAX(version), 0) FROM schema_version"))
            || !versionQuery.next()) {
            const QString message = versionQuery.lastError().text();
            if (error)
                *error = message;
            m_lastError = message;
            return false;
        }
        currentVersion = versionQuery.value(0).toInt();
    }
    if (currentVersion >= 2)
        return true;

    if (!db.transaction()) {
        const QString message = db.lastError().text();
        if (error)
            *error = message;
        m_lastError = message;
        return false;
    }

    const QStringList statements = {
        QStringLiteral(R"SQL(
            CREATE TABLE IF NOT EXISTS gps_location (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                device_id TEXT NOT NULL,
                valid INTEGER NOT NULL DEFAULT 1 CHECK(valid IN (0, 1)),
                latitude REAL NOT NULL CHECK(latitude >= -90.0 AND latitude <= 90.0),
                longitude REAL NOT NULL CHECK(longitude >= -180.0 AND longitude <= 180.0),
                device_timestamp TEXT,
                received_at TEXT NOT NULL,
                source TEXT NOT NULL CHECK(source IN ('simulation', 'hardware'))
            )
        )SQL"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS ix_gps_location_device_time "
                       "ON gps_location(device_id, received_at, id)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS ix_gps_location_time ON gps_location(received_at, id)"),
        QStringLiteral("INSERT OR IGNORE INTO schema_version(version) VALUES (2)")
    };
    for (const QString &statement : statements) {
        QString statementError;
        if (!execStatement(statement, &statementError)) {
            db.rollback();
            if (error)
                *error = statementError;
            return false;
        }
    }
    if (!db.commit()) {
        const QString message = db.lastError().text();
        db.rollback();
        if (error)
            *error = message;
        m_lastError = message;
        return false;
    }
    return true;
}

} // namespace smartpet
