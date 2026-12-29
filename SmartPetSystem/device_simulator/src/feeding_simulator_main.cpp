#include "feeding_simulator_window.h"
#include "simulator_connection.h"
#include "simulator_engine.h"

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
    QCoreApplication::setApplicationName(QStringLiteral("SmartPetFeedingSimulator"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.0-sim-feeder"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("智能宠物系统 - 独立智能投喂器模拟器（feeder，source=simulation）"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({QStringLiteral("config"), QStringLiteral("投喂器模拟器 JSON 配置文件"), QStringLiteral("file")});
    parser.addOption({QStringLiteral("host"), QStringLiteral("Qt 服务端地址，默认 192.168.43.4"), QStringLiteral("host")});
    parser.addOption({QStringLiteral("port"), QStringLiteral("Qt 服务端端口，默认 45678"), QStringLiteral("port")});
    parser.addOption({QStringLiteral("device-id"), QStringLiteral("模拟投喂器设备标识，默认 sim-feeder-001"), QStringLiteral("id")});
    parser.addOption({QStringLiteral("data-dir"), QStringLiteral("模拟器状态文件目录"), QStringLiteral("dir")});
    parser.addOption({QStringLiteral("no-persist"), QStringLiteral("不保存模拟器运行状态")});
    parser.addOption({QStringLiteral("auto-connect"), QStringLiteral("启动后自动上线并连接 Qt 服务端（默认已开启，保留兼容）")});
    parser.addOption({QStringLiteral("no-auto-connect"), QStringLiteral("启动后不自动连接，需手动点击上线")});
    parser.process(app);

    SimulatorConfig config;
    config.role = QStringLiteral("feeder");
    config.deviceId = QStringLiteral("sim-feeder-001");
    config.deviceName = QStringLiteral("智能投喂器模拟器");
    config.model = QStringLiteral("Virtual Smart Feeder (Stage 1 Simulator)");
    config.firmwareVersion = QStringLiteral("1.0.0-sim-feeder");
    config.source = simulationSource();
    config.capacityG = 500.0;
    config.initialStockG = 350.0;
    config.heartbeatIntervalMs = 2000;

    QString host = QStringLiteral("192.168.43.4");
    quint16 port = 45678;
    bool persist = true;
    bool deviceIdSet = false;

    if (parser.isSet(QStringLiteral("config"))) {
        QFile file(parser.value(QStringLiteral("config")));
        if (file.open(QIODevice::ReadOnly)) {
            QByteArray raw = file.readAll();
            if (raw.startsWith("\xEF\xBB\xBF"))
                raw.remove(0, 3);
            const QJsonObject root = QJsonDocument::fromJson(raw).object();
            host = root.value(QStringLiteral("host")).toString(host);
            port = static_cast<quint16>(root.value(QStringLiteral("port")).toInt(port));
            if (root.contains(QStringLiteral("device_id"))) {
                config.deviceId = root.value(QStringLiteral("device_id")).toString(config.deviceId);
                deviceIdSet = true;
            }
            if (root.contains(QStringLiteral("device_name")))
                config.deviceName = root.value(QStringLiteral("device_name")).toString(config.deviceName);
            if (root.contains(QStringLiteral("model")))
                config.model = root.value(QStringLiteral("model")).toString(config.model);
            if (root.contains(QStringLiteral("firmware_version")))
                config.firmwareVersion = root.value(QStringLiteral("firmware_version")).toString(config.firmwareVersion);
            config.capacityG = root.value(QStringLiteral("capacity_g")).toDouble(config.capacityG);
            config.initialStockG = root.value(QStringLiteral("initial_stock_g")).toDouble(config.initialStockG);
            config.heartbeatIntervalMs = root.value(QStringLiteral("heartbeat_interval_ms")).toInt(config.heartbeatIntervalMs);
            config.feederAutoThresholdG = root.value(QStringLiteral("auto_threshold_g")).toDouble(config.feederAutoThresholdG);
            config.feederAutoAddG = root.value(QStringLiteral("auto_add_g")).toDouble(config.feederAutoAddG);
            config.feederAutoCheckIntervalMs = root.value(QStringLiteral("auto_check_interval_ms")).toInt(config.feederAutoCheckIntervalMs);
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
    if (parser.isSet(QStringLiteral("no-persist")))
        persist = false;
    Q_UNUSED(deviceIdSet);

    // Always simulation; never allow a simulator config to impersonate real hardware.
    config.role = QStringLiteral("feeder");
    config.source = simulationSource();
    if (!(config.capacityG > 0.0))
        config.capacityG = 500.0;
    config.initialStockG = qBound(0.0, config.initialStockG, config.capacityG);
    config.heartbeatIntervalMs = qBound(50, config.heartbeatIntervalMs, 3600000);

    QString dataDir;
    if (parser.isSet(QStringLiteral("data-dir")))
        dataDir = parser.value(QStringLiteral("data-dir"));
    else
        dataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dataDir);
    config.persistState = persist;
    config.stateFilePath = QDir(dataDir).filePath(QStringLiteral("feeding_simulator_state.json"));

    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    app.setStyleSheet(QStringLiteral(
        "QWidget { font-family: 'Microsoft YaHei UI', 'SimSun'; font-size: 13px; color: #1f2937; }"
        "QGroupBox { font-weight: 600; border: 1px solid #d0d7e2; border-radius: 6px; margin-top: 26px; padding-top: 10px; padding-left: 8px; padding-right: 8px; background: #ffffff; }"
        "QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; left: 12px; padding: 0 6px; }"
        "QPushButton { padding: 6px 14px; border: 1px solid #b8c2d1; border-radius: 4px; background: #ffffff; min-height: 20px; }"
        "QPushButton:hover { background: #eef4ff; }"
        "QPushButton#primaryButton { background: #2563eb; border-color: #2563eb; color: #ffffff; font-weight: 600; }"
        "QLabel#connectionStatus { color: #1d4ed8; font-weight: 600; }"
        "QLabel#bigNumber { font-size: 24px; font-weight: 700; color: #0f172a; }"
        "QLabel#hintLabel { color: #64748b; font-size: 12px; }"
        "QProgressBar { background: #e2e8f0; border: none; border-radius: 6px; }"
        "QProgressBar::chunk { background: #2563eb; border-radius: 6px; }"
        "QPlainTextEdit#logView { font-family: Consolas, 'Microsoft YaHei UI'; font-size: 12px; background: #0f172a; color: #e2e8f0; border-radius: 4px; }"
    ));

    SimulatorEngine engine(config);
    SimulatorConnection connection(&engine);
    connection.setEndpoint(host, port);

    FeedingSimulatorWindow window(&engine, &connection);
    window.show();
    // Default to auto-connect so the stock setting immediately reaches Qt; --no-auto-connect disables it.
    if (!parser.isSet(QStringLiteral("no-auto-connect"))) {
        QTimer::singleShot(300, &window, [&window]() {
            QMetaObject::invokeMethod(&window, "toggleOnline", Qt::QueuedConnection);
        });
    }
    return app.exec();
}
