#include "simulator_connection.h"
#include "simulator_engine.h"
#include "simulator_window.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QTimer>

using namespace smartpet;

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    // Simulator TCP connections are direct LAN/loopback connections; never route them through a system HTTP proxy.
    QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    QCoreApplication::setOrganizationName(QStringLiteral("SmartPet"));
    QCoreApplication::setApplicationName(QStringLiteral("SmartPetSimulator"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.0"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("智能宠物喂养与环境监测系统 - 独立设备模拟器"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({QStringLiteral("config"), QStringLiteral("模拟器 JSON 配置文件"), QStringLiteral("file")});
    parser.addOption({QStringLiteral("host"), QStringLiteral("Qt 服务端地址，默认 192.168.43.4"), QStringLiteral("host")});
    parser.addOption({QStringLiteral("port"), QStringLiteral("Qt 服务端端口，默认 45678"), QStringLiteral("port")});
    parser.addOption({QStringLiteral("device-id"), QStringLiteral("模拟设备标识"), QStringLiteral("id")});
    parser.addOption({QStringLiteral("role"), QStringLiteral("模拟设备角色：all_in_one/environment_hub/feeder/gps_tracker，默认 all_in_one"),
                      QStringLiteral("role"), QStringLiteral("all_in_one")});
    parser.addOption({QStringLiteral("data-dir"), QStringLiteral("模拟器状态文件目录"), QStringLiteral("dir")});
    parser.addOption({QStringLiteral("no-persist"), QStringLiteral("不保存模拟器运行状态")});
    parser.addOption({QStringLiteral("auto-connect"), QStringLiteral("启动后自动上线并连接 Qt 服务端")});
    parser.process(app);

    SimulatorConfig config;
    QString host = QStringLiteral("192.168.43.4");
    quint16 port = 45678;
    bool persist = true;
    bool deviceIdSet = false;
    bool deviceNameSet = false;
    bool modelSet = false;
    bool firmwareVersionSet = false;

    if (parser.isSet(QStringLiteral("config"))) {
        QFile file(parser.value(QStringLiteral("config")));
        if (file.open(QIODevice::ReadOnly)) {
            const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
            host = root.value(QStringLiteral("host")).toString(host);
            port = static_cast<quint16>(root.value(QStringLiteral("port")).toInt(port));
            if (root.contains(QStringLiteral("device_id"))) {
                config.deviceId = root.value(QStringLiteral("device_id")).toString(config.deviceId);
                deviceIdSet = true;
            }
            if (root.contains(QStringLiteral("device_name"))) {
                config.deviceName = root.value(QStringLiteral("device_name")).toString(config.deviceName);
                deviceNameSet = true;
            }
            if (root.contains(QStringLiteral("role")))
                config.role = root.value(QStringLiteral("role")).toString(config.role);
            if (root.contains(QStringLiteral("model"))) {
                config.model = root.value(QStringLiteral("model")).toString(config.model);
                modelSet = true;
            }
            if (root.contains(QStringLiteral("firmware_version"))) {
                config.firmwareVersion = root.value(QStringLiteral("firmware_version")).toString(config.firmwareVersion);
                firmwareVersionSet = true;
            }
            config.telemetryIntervalMs = root.value(QStringLiteral("telemetry_interval_ms")).toInt(config.telemetryIntervalMs);
            config.heartbeatIntervalMs = root.value(QStringLiteral("heartbeat_interval_ms")).toInt(config.heartbeatIntervalMs);
            config.capacityG = root.value(QStringLiteral("capacity_g")).toDouble(config.capacityG);
            config.initialStockG = root.value(QStringLiteral("initial_stock_g")).toDouble(config.initialStockG);
            config.baseTemperatureC = root.value(QStringLiteral("base_temperature_c")).toDouble(config.baseTemperatureC);
            config.baseHumidityPct = root.value(QStringLiteral("base_humidity_pct")).toDouble(config.baseHumidityPct);
            config.baseLightLux = root.value(QStringLiteral("base_light_lux")).toDouble(config.baseLightLux);
            config.randomSeed = static_cast<quint32>(root.value(QStringLiteral("seed")).toDouble(config.randomSeed));
            config.gpsIntervalMs = root.value(QStringLiteral("gps_interval_ms")).toInt(config.gpsIntervalMs);
            config.gpsStatus = root.value(QStringLiteral("gps_status")).toString(config.gpsStatus);
            config.gpsLatitude = root.value(QStringLiteral("gps_latitude")).toDouble(config.gpsLatitude);
            config.gpsLongitude = root.value(QStringLiteral("gps_longitude")).toDouble(config.gpsLongitude);
            if (root.contains(QStringLiteral("gps_auto_update")))
                config.gpsAutoUpdate = root.value(QStringLiteral("gps_auto_update")).toBool(config.gpsAutoUpdate);
            config.gpsStepLatitude = root.value(QStringLiteral("gps_step_latitude")).toDouble(config.gpsStepLatitude);
            config.gpsStepLongitude = root.value(QStringLiteral("gps_step_longitude")).toDouble(config.gpsStepLongitude);
            if (root.contains(QStringLiteral("persist")))
                persist = root.value(QStringLiteral("persist")).toBool(persist);
        } else {
            qWarning("无法读取配置文件: %s", qPrintable(file.errorString()));
        }
    }

    if (parser.isSet(QStringLiteral("host")))
        host = parser.value(QStringLiteral("host"));
    if (parser.isSet(QStringLiteral("port")))
        port = static_cast<quint16>(parser.value(QStringLiteral("port")).toUShort());
    if (parser.isSet(QStringLiteral("device-id"))) {
        config.deviceId = parser.value(QStringLiteral("device-id"));
        deviceIdSet = true;
    }
    if (parser.isSet(QStringLiteral("role")))
        config.role = parser.value(QStringLiteral("role")).trimmed();
    if (parser.isSet(QStringLiteral("no-persist")))
        persist = false;

    // Simulator-originated data must always be distinguishable from real hardware.
    config.source = simulationSource();
    if (config.role == QStringLiteral("gps_tracker")) {
        if (!deviceIdSet)
            config.deviceId = QStringLiteral("sim-gps-001");
        if (!deviceNameSet)
            config.deviceName = QStringLiteral("GPS 模拟宠物项圈");
        if (!modelSet)
            config.model = QStringLiteral("Virtual GPS Tracker (Stage 5 Simulator)");
        if (!firmwareVersionSet)
            config.firmwareVersion = QStringLiteral("0.1.0-sim-gps");
    }

    QString dataDir;
    if (parser.isSet(QStringLiteral("data-dir")))
        dataDir = parser.value(QStringLiteral("data-dir"));
    else
        dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dataDir);
    config.persistState = persist;
    config.stateFilePath = QDir(dataDir).filePath(QStringLiteral("simulator_state.json"));

    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    app.setStyleSheet(QStringLiteral(
        "QWidget { font-family: 'Microsoft YaHei UI', 'SimSun'; font-size: 13px; color: #1f2937; }"
        "QGroupBox { font-weight: 600; border: 1px solid #d0d7e2; border-radius: 6px; margin-top: 10px; padding-top: 10px; background: #ffffff; }"
        "QGroupBox::title { subcontrol-origin: margin; left: 12px; padding: 0 6px; }"
        "QPushButton { padding: 6px 14px; border: 1px solid #b8c2d1; border-radius: 4px; background: #ffffff; }"
        "QPushButton:hover { background: #eef4ff; }"
        "QPushButton#primaryButton { background: #2563eb; border-color: #2563eb; color: #ffffff; font-weight: 600; }"
        "QLabel#connectionStatus { color: #1d4ed8; font-weight: 600; }"
        "QPlainTextEdit#logView { font-family: Consolas, 'Microsoft YaHei UI'; font-size: 12px; background: #0f172a; color: #e2e8f0; border-radius: 4px; }"
    ));

    SimulatorEngine engine(config);
    SimulatorConnection connection(&engine);
    connection.setEndpoint(host, port);

    SimulatorWindow window(&engine, &connection);
    window.show();
    if (parser.isSet(QStringLiteral("auto-connect"))) {
        QTimer::singleShot(300, &window, [&window]() {
            QMetaObject::invokeMethod(&window, "toggleOnline", Qt::QueuedConnection);
        });
    }
    return app.exec();
}
