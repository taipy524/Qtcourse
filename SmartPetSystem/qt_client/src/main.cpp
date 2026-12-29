#include "app_context.h"
#include "main_window.h"

#include <QApplication>
#include <QCoreApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QMessageBox>
#include <QStandardPaths>
#include <QStyleFactory>

using namespace smartpet;

int main(int argc, char *argv[])
{
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    // Qt 5 needs explicit high-DPI opt-in so fonts and layouts scale with Windows DPI.
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#endif
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("SmartPet"));
    QCoreApplication::setApplicationName(QStringLiteral("SmartPetSystem"));
    QCoreApplication::setApplicationVersion(QStringLiteral("1.0.0-stage1"));

    QCommandLineParser parser;
    parser.setApplicationDescription(QStringLiteral("智能宠物喂养与环境监测系统 - Qt 桌面端（阶段一）"));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOption({QStringLiteral("data-dir"), QStringLiteral("应用数据目录（默认使用系统 AppData 目录）"), QStringLiteral("dir")});
    parser.addOption({QStringLiteral("host"), QStringLiteral("TCP 服务端监听地址，默认 192.168.43.4"), QStringLiteral("host")});
    parser.addOption({QStringLiteral("port"), QStringLiteral("TCP 服务端监听端口，默认 45678"), QStringLiteral("port")});
    parser.addOption({QStringLiteral("heartbeat-timeout"), QStringLiteral("心跳超时毫秒，默认 6000"), QStringLiteral("ms")});
    parser.addOption({QStringLiteral("control-timeout"), QStringLiteral("控制命令应答超时毫秒，默认 3000"), QStringLiteral("ms")});
    parser.addOption({QStringLiteral("feeding-timeout"), QStringLiteral("投喂/补充命令应答超时毫秒，默认 5000"), QStringLiteral("ms")});
    parser.addOption({QStringLiteral("telemetry-stale"), QStringLiteral("遥测实时性超时毫秒，默认 5000"), QStringLiteral("ms")});
    parser.addOption({QStringLiteral("no-listen"), QStringLiteral("启动时不自动监听 TCP 端口")});
    parser.addOption({QStringLiteral("no-scheduler"), QStringLiteral("启动时不启用定时喂食调度器")});
    parser.addOption({QStringLiteral("page"), QStringLiteral("启动页面：0 宠物档案 1 环境监测 2 环境调节 3 智能喂养 4 设备管理 5 报警记录 6 宠物定位"), QStringLiteral("index")});
    parser.addOption({QStringLiteral("tab"), QStringLiteral("智能喂养页签：0 喂养计划 1 模拟投喂与储粮 2 喂食记录与统计"), QStringLiteral("index")});
    parser.process(app);
    const int startPage = qBound(0, parser.isSet(QStringLiteral("page")) ? parser.value(QStringLiteral("page")).toInt() : 1, 6);
    const int startTab = qBound(0, parser.isSet(QStringLiteral("tab")) ? parser.value(QStringLiteral("tab")).toInt() : 0, 2);

    AppOptions options;
    options.dataDir = parser.isSet(QStringLiteral("data-dir"))
        ? parser.value(QStringLiteral("data-dir"))
        : QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (parser.isSet(QStringLiteral("host")))
        options.listenHost = parser.value(QStringLiteral("host"));
    if (parser.isSet(QStringLiteral("port")))
        options.listenPort = static_cast<quint16>(parser.value(QStringLiteral("port")).toUShort());
    if (parser.isSet(QStringLiteral("heartbeat-timeout")))
        options.heartbeatTimeoutMs = parser.value(QStringLiteral("heartbeat-timeout")).toInt();
    if (parser.isSet(QStringLiteral("control-timeout")))
        options.controlTimeoutMs = parser.value(QStringLiteral("control-timeout")).toInt();
    if (parser.isSet(QStringLiteral("feeding-timeout")))
        options.feedingTimeoutMs = parser.value(QStringLiteral("feeding-timeout")).toInt();
    if (parser.isSet(QStringLiteral("telemetry-stale")))
        options.telemetryStaleMs = parser.value(QStringLiteral("telemetry-stale")).toInt();
    options.autoListen = !parser.isSet(QStringLiteral("no-listen"));
    options.startScheduler = !parser.isSet(QStringLiteral("no-scheduler"));

    app.setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    QFile styleFile(QStringLiteral(":/style.qss"));
    if (styleFile.open(QIODevice::ReadOnly | QIODevice::Text))
        app.setStyleSheet(QString::fromUtf8(styleFile.readAll()));

    AppContext context(options);
    QString error;
    if (!context.initialize(&error)) {
        QMessageBox::critical(nullptr, QStringLiteral("启动失败"),
                              QStringLiteral("初始化应用失败：\n%1").arg(error));
        return 1;
    }

    MainWindow window(&context, startPage, startTab);
    window.show();
    if (!context.startupWarning().isEmpty()) {
        QMessageBox::warning(&window, QStringLiteral("TCP 监听未启动"),
                             QStringLiteral("%1\n\n请在“设备管理”页检查端口占用后点击“开始监听”。")
                                 .arg(context.startupWarning()));
    }
    return app.exec();
}
