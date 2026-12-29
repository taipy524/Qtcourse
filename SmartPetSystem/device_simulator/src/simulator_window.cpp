#include "simulator_window.h"

#include "simulator_connection.h"
#include "simulator_engine.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

namespace smartpet {

namespace {

QString gpsStatusDisplay(const QString &status)
{
    if (status == QStringLiteral("fixed")) return QStringLiteral("已定位");
    if (status == QStringLiteral("searching")) return QStringLiteral("搜索卫星");
    if (status == QStringLiteral("no_fix")) return QStringLiteral("暂无有效定位");
    if (status == QStringLiteral("unavailable")) return QStringLiteral("定位不可用");
    return status;
}

} // namespace

SimulatorWindow::SimulatorWindow(SimulatorEngine *engine, SimulatorConnection *connection, QWidget *parent)
    : QWidget(parent)
    , m_engine(engine)
    , m_connection(connection)
{
    const bool gpsMode = engine->isGpsMode();
    setWindowTitle(gpsMode ? QStringLiteral("智能宠物设备模拟器（GPS 模拟模式，source=simulation）")
                           : QStringLiteral("智能宠物设备模拟器（独立进程）"));
    resize(980, 760);

    auto *root = new QVBoxLayout(this);

    // Connection group
    auto *connectionGroup = new QGroupBox(QStringLiteral("连接（Qt 客户端为 TCP 服务端，本程序为设备客户端）"), this);
    auto *connectionLayout = new QGridLayout(connectionGroup);
    m_hostEdit = new QLineEdit(connection->host(), connectionGroup);
    m_hostEdit->setMaximumWidth(160);
    m_portSpin = new QSpinBox(connectionGroup);
    m_portSpin->setRange(1, 65535);
    m_portSpin->setValue(connection->port());
    m_onlineButton = new QPushButton(QStringLiteral("上线并连接"), connectionGroup);
    m_onlineButton->setObjectName(QStringLiteral("primaryButton"));
    m_connectionLabel = new QLabel(connection->statusText(), connectionGroup);
    m_connectionLabel->setObjectName(QStringLiteral("connectionStatus"));
    connectionLayout->addWidget(new QLabel(QStringLiteral("服务端地址"), connectionGroup), 0, 0);
    connectionLayout->addWidget(m_hostEdit, 0, 1);
    connectionLayout->addWidget(new QLabel(QStringLiteral("端口"), connectionGroup), 0, 2);
    connectionLayout->addWidget(m_portSpin, 0, 3);
    connectionLayout->addWidget(m_onlineButton, 0, 4);
    connectionLayout->addWidget(new QLabel(QStringLiteral("连接状态"), connectionGroup), 0, 5);
    connectionLayout->addWidget(m_connectionLabel, 0, 6);
    connectionLayout->setColumnStretch(6, 1);
    root->addWidget(connectionGroup);

    // State group
    auto *stateGroup = new QGroupBox(QStringLiteral("模拟设备状态（设备端权威状态）"), this);
    m_envStateGroup = stateGroup;
    auto *stateLayout = new QGridLayout(stateGroup);
    m_modeLabel = new QLabel(stateGroup);
    m_lightLabel = new QLabel(stateGroup);
    m_motorLabel = new QLabel(stateGroup);
    m_stockLabel = new QLabel(stateGroup);
    m_envLabel = new QLabel(stateGroup);
    m_envLabel->setWordWrap(true);
    stateLayout->addWidget(new QLabel(QStringLiteral("运行模式："), stateGroup), 0, 0);
    stateLayout->addWidget(m_modeLabel, 0, 1);
    stateLayout->addWidget(new QLabel(QStringLiteral("补光灯："), stateGroup), 0, 2);
    stateLayout->addWidget(m_lightLabel, 0, 3);
    stateLayout->addWidget(new QLabel(QStringLiteral("电机："), stateGroup), 0, 4);
    stateLayout->addWidget(m_motorLabel, 0, 5);
    stateLayout->addWidget(new QLabel(QStringLiteral("模拟储粮："), stateGroup), 1, 0);
    stateLayout->addWidget(m_stockLabel, 1, 1);
    stateLayout->addWidget(new QLabel(QStringLiteral("最近遥测："), stateGroup), 1, 2);
    stateLayout->addWidget(m_envLabel, 1, 3, 1, 4);
    stateLayout->setColumnStretch(3, 1);
    root->addWidget(stateGroup);

    // Optional GPS simulator group (visible only when role == gps_tracker).
    m_gpsGroup = new QGroupBox(QStringLiteral("GPS 模拟设备（独立 gps_tracker 角色，source=simulation）"), this);
    auto *gpsLayout = new QGridLayout(m_gpsGroup);
    m_gpsStatusLabel = new QLabel(m_gpsGroup);
    m_gpsStatusLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #0f172a;"));
    m_gpsCoordLabel = new QLabel(m_gpsGroup);
    m_gpsSourceLabel = new QLabel(QStringLiteral("数据来源固定为 simulation，不伪装 hardware"), m_gpsGroup);
    m_gpsSourceLabel->setStyleSheet(QStringLiteral("color: #64748b; font-size: 12px;"));
    m_gpsStatusCombo = new QComboBox(m_gpsGroup);
    m_gpsStatusCombo->addItem(QStringLiteral("已定位 (fixed)"), QStringLiteral("fixed"));
    m_gpsStatusCombo->addItem(QStringLiteral("搜索卫星 (searching)"), QStringLiteral("searching"));
    m_gpsStatusCombo->addItem(QStringLiteral("暂无有效定位 (no_fix)"), QStringLiteral("no_fix"));
    m_gpsStatusCombo->addItem(QStringLiteral("定位不可用 (unavailable)"), QStringLiteral("unavailable"));
    const int statusIndex = m_gpsStatusCombo->findData(engine->gpsFixStatus());
    m_gpsStatusCombo->setCurrentIndex(statusIndex >= 0 ? statusIndex : 1);
    m_gpsLatSpin = new QDoubleSpinBox(m_gpsGroup);
    m_gpsLatSpin->setRange(-90.0, 90.0);
    m_gpsLatSpin->setDecimals(6);
    m_gpsLatSpin->setSingleStep(0.0001);
    m_gpsLatSpin->setSuffix(QStringLiteral("°"));
    m_gpsLatSpin->setValue(engine->gpsLatitude());
    m_gpsLonSpin = new QDoubleSpinBox(m_gpsGroup);
    m_gpsLonSpin->setRange(-180.0, 180.0);
    m_gpsLonSpin->setDecimals(6);
    m_gpsLonSpin->setSingleStep(0.0001);
    m_gpsLonSpin->setSuffix(QStringLiteral("°"));
    m_gpsLonSpin->setValue(engine->gpsLongitude());
    m_gpsAutoCheck = new QCheckBox(QStringLiteral("固定模式下自动移动位置（连续轨迹）"), m_gpsGroup);
    m_gpsAutoCheck->setChecked(engine->gpsAutoUpdate());
    m_gpsAutoCheck->setToolTip(QStringLiteral("勾选后，fixed 状态下每个 GPS 周期按配置步长更新经纬度；取消后重复发送固定坐标"));
    m_gpsSendButton = new QPushButton(QStringLiteral("立即发送 GPS 状态"), m_gpsGroup);
    m_gpsSendButton->setObjectName(QStringLiteral("primaryButton"));
    gpsLayout->addWidget(m_gpsStatusLabel, 0, 0, 1, 4);
    gpsLayout->addWidget(m_gpsCoordLabel, 1, 0, 1, 4);
    gpsLayout->addWidget(m_gpsSourceLabel, 2, 0, 1, 4);
    gpsLayout->addWidget(new QLabel(QStringLiteral("定位状态"), m_gpsGroup), 3, 0);
    gpsLayout->addWidget(m_gpsStatusCombo, 3, 1);
    gpsLayout->addWidget(new QLabel(QStringLiteral("纬度"), m_gpsGroup), 3, 2);
    gpsLayout->addWidget(m_gpsLatSpin, 3, 3);
    gpsLayout->addWidget(new QLabel(QStringLiteral("经度"), m_gpsGroup), 4, 0);
    gpsLayout->addWidget(m_gpsLonSpin, 4, 1);
    gpsLayout->addWidget(m_gpsAutoCheck, 4, 2, 1, 2);
    gpsLayout->addWidget(m_gpsSendButton, 5, 0, 1, 2);
    gpsLayout->setColumnStretch(3, 1);
    m_gpsGroup->setVisible(gpsMode);
    root->addWidget(m_gpsGroup);
    stateGroup->setVisible(!gpsMode);

    auto *middle = new QHBoxLayout();

    // Simulation data group
    auto *dataGroup = new QGroupBox(QStringLiteral("遥测数据源（固定种子，可重复）"), this);
    m_envDataGroup = dataGroup;
    auto *dataLayout = new QGridLayout(dataGroup);
    m_overrideCheck = new QCheckBox(QStringLiteral("手动固定遥测值"), dataGroup);
    m_overrideCheck->setToolTip(QStringLiteral("勾选后按下方固定值发送，适合验证阈值与回差；不勾选则围绕基准值小范围随机波动"));
    m_tempSpin = new QDoubleSpinBox(dataGroup);
    m_tempSpin->setRange(-40.0, 80.0);
    m_tempSpin->setDecimals(1);
    m_tempSpin->setSuffix(QStringLiteral(" ℃"));
    m_tempSpin->setValue(engine->config().baseTemperatureC);
    m_humiditySpin = new QDoubleSpinBox(dataGroup);
    m_humiditySpin->setRange(0.0, 100.0);
    m_humiditySpin->setDecimals(1);
    m_humiditySpin->setSuffix(QStringLiteral(" %RH"));
    m_humiditySpin->setValue(engine->config().baseHumidityPct);
    m_lightSpin = new QDoubleSpinBox(dataGroup);
    m_lightSpin->setRange(0.0, 200000.0);
    m_lightSpin->setDecimals(0);
    m_lightSpin->setSuffix(QStringLiteral(" lx"));
    m_lightSpin->setValue(engine->config().baseLightLux);
    m_sendTelemetryButton = new QPushButton(QStringLiteral("立即发送一次遥测"), dataGroup);
    dataLayout->addWidget(m_overrideCheck, 0, 0, 1, 2);
    dataLayout->addWidget(new QLabel(QStringLiteral("温度"), dataGroup), 1, 0);
    dataLayout->addWidget(m_tempSpin, 1, 1);
    dataLayout->addWidget(new QLabel(QStringLiteral("湿度"), dataGroup), 2, 0);
    dataLayout->addWidget(m_humiditySpin, 2, 1);
    dataLayout->addWidget(new QLabel(QStringLiteral("光照"), dataGroup), 3, 0);
    dataLayout->addWidget(m_lightSpin, 3, 1);
    dataLayout->addWidget(m_sendTelemetryButton, 4, 0, 1, 2);
    middle->addWidget(dataGroup, 1);
    dataGroup->setVisible(!gpsMode);

    // Fault injection group
    auto *faultGroup = new QGroupBox(QStringLiteral("可控故障注入"), this);
    auto *faultLayout = new QGridLayout(faultGroup);
    m_pauseHeartbeatCheck = new QCheckBox(QStringLiteral("暂停心跳（用于心跳超时测试）"), faultGroup);
    m_delaySpin = new QSpinBox(faultGroup);
    m_delaySpin->setRange(0, 15000);
    m_delaySpin->setSingleStep(100);
    m_delaySpin->setSuffix(QStringLiteral(" ms"));
    m_failModeCombo = new QComboBox(faultGroup);
    m_failModeCombo->addItem(QStringLiteral("不注入命令失败"), static_cast<int>(SimulatorEngine::FailMode::None));
    m_failModeCombo->addItem(QStringLiteral("仅下一命令失败"), static_cast<int>(SimulatorEngine::FailMode::Next));
    m_failModeCombo->addItem(QStringLiteral("所有命令失败"), static_cast<int>(SimulatorEngine::FailMode::Always));
    m_abnormalCheck = new QCheckBox(QStringLiteral("异常遥测（温度 999，触发校验拒绝）"), faultGroup);
    m_invalidFrameButton = new QPushButton(QStringLiteral("发送非法 JSON 帧"), faultGroup);
    m_resetButton = new QPushButton(QStringLiteral("恢复默认设备状态"), faultGroup);
    faultLayout->addWidget(m_pauseHeartbeatCheck, 0, 0, 1, 2);
    faultLayout->addWidget(new QLabel(QStringLiteral("命令延迟"), faultGroup), 1, 0);
    faultLayout->addWidget(m_delaySpin, 1, 1);
    faultLayout->addWidget(new QLabel(QStringLiteral("命令失败"), faultGroup), 2, 0);
    faultLayout->addWidget(m_failModeCombo, 2, 1);
    faultLayout->addWidget(m_abnormalCheck, 3, 0, 1, 2);
    faultLayout->addWidget(m_invalidFrameButton, 4, 0, 1, 2);
    faultLayout->addWidget(m_resetButton, 5, 0, 1, 2);
    faultLayout->setColumnStretch(1, 1);
    middle->addWidget(faultGroup, 1);

    root->addLayout(middle);

    auto *logGroup = new QGroupBox(QStringLiteral("模拟器运行日志（收发原文摘要）"), this);
    auto *logLayout = new QVBoxLayout(logGroup);
    m_logView = new QPlainTextEdit(logGroup);
    m_logView->setReadOnly(true);
    m_logView->setMaximumBlockCount(3000);
    m_logView->setObjectName(QStringLiteral("logView"));
    logLayout->addWidget(m_logView);
    root->addWidget(logGroup, 1);

    // signals
    connect(m_onlineButton, &QPushButton::clicked, this, &SimulatorWindow::toggleOnline);
    connect(connection, &SimulatorConnection::stateChanged, this, &SimulatorWindow::onConnectionStateChanged);
    connect(connection, &SimulatorConnection::logLine, this, &SimulatorWindow::appendLog);
    connect(engine, &SimulatorEngine::logLine, this, &SimulatorWindow::appendLog);
    connect(engine, &SimulatorEngine::stateChanged, this, &SimulatorWindow::refreshStateLabels);
    connect(engine, &SimulatorEngine::telemetryGenerated, this, &SimulatorWindow::onTelemetryGenerated);
    connect(engine, &SimulatorEngine::failModeChanged, this, &SimulatorWindow::onEngineFailModeChanged);
    connect(m_overrideCheck, &QCheckBox::toggled, this, &SimulatorWindow::onOverrideToggled);
    connect(m_tempSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &SimulatorWindow::onSimValuesChanged);
    connect(m_humiditySpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &SimulatorWindow::onSimValuesChanged);
    connect(m_lightSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &SimulatorWindow::onSimValuesChanged);
    connect(m_sendTelemetryButton, &QPushButton::clicked, this, &SimulatorWindow::onSendTelemetryNow);
    connect(m_pauseHeartbeatCheck, &QCheckBox::toggled, engine, &SimulatorEngine::setHeartbeatPaused);
    connect(m_delaySpin, QOverload<int>::of(&QSpinBox::valueChanged), engine, &SimulatorEngine::setCommandDelayMs);
    connect(m_failModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &SimulatorWindow::onFailModeChanged);
    connect(m_abnormalCheck, &QCheckBox::toggled, engine, &SimulatorEngine::setAbnormalTelemetry);
    connect(m_invalidFrameButton, &QPushButton::clicked, this, &SimulatorWindow::onSendInvalidFrame);
    connect(m_resetButton, &QPushButton::clicked, this, &SimulatorWindow::onResetState);
    connect(m_gpsStatusCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &SimulatorWindow::onGpsStatusChanged);
    connect(m_gpsLatSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &SimulatorWindow::onGpsPositionChanged);
    connect(m_gpsLonSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &SimulatorWindow::onGpsPositionChanged);
    connect(m_gpsAutoCheck, &QCheckBox::toggled, this, &SimulatorWindow::onGpsAutoToggled);
    connect(m_gpsSendButton, &QPushButton::clicked, this, &SimulatorWindow::onGpsSendNow);

    refreshStateLabels();
    onTelemetryGenerated(engine->config().baseTemperatureC, engine->config().baseHumidityPct,
                         engine->config().baseLightLux, false);
}

void SimulatorWindow::toggleOnline()
{
    if (m_connection->wantsOnline()) {
        m_connection->setOnline(false);
    } else {
        bool ok = false;
        const int port = m_portSpin->value();
        Q_UNUSED(ok);
        m_connection->setEndpoint(m_hostEdit->text(), static_cast<quint16>(port));
        m_hostEdit->setEnabled(false);
        m_portSpin->setEnabled(false);
        m_connection->setOnline(true);
    }
}

void SimulatorWindow::onConnectionStateChanged(bool connected, const QString &statusText)
{
    Q_UNUSED(connected);
    m_connectionLabel->setText(statusText);
    m_onlineButton->setText(m_connection->wantsOnline() ? QStringLiteral("下线（断开 TCP）") : QStringLiteral("上线并连接"));
    if (!m_connection->wantsOnline()) {
        m_hostEdit->setEnabled(true);
        m_portSpin->setEnabled(true);
    }
}

void SimulatorWindow::onOverrideToggled(bool enabled)
{
    m_engine->setOverrideEnabled(enabled);
    onSimValuesChanged();
}

void SimulatorWindow::onSimValuesChanged()
{
    m_engine->setOverrideValues(m_tempSpin->value(), m_humiditySpin->value(), m_lightSpin->value());
    if (!m_overrideCheck->isChecked())
        m_engine->setBaseValues(m_tempSpin->value(), m_humiditySpin->value(), m_lightSpin->value());
}

void SimulatorWindow::onSendTelemetryNow()
{
    m_engine->sendTelemetryNow();
}

void SimulatorWindow::onFailModeChanged(int index)
{
    const auto mode = static_cast<SimulatorEngine::FailMode>(m_failModeCombo->itemData(index).toInt());
    m_engine->setFailMode(mode);
}

void SimulatorWindow::onEngineFailModeChanged(SimulatorEngine::FailMode mode)
{
    const QSignalBlocker blocker(m_failModeCombo);
    const int index = m_failModeCombo->findData(static_cast<int>(mode));
    if (index >= 0)
        m_failModeCombo->setCurrentIndex(index);
}

void SimulatorWindow::onSendInvalidFrame()
{
    m_connection->sendRawLine(QByteArrayLiteral("{this is not valid json"));
}

void SimulatorWindow::onResetState()
{
    m_engine->resetState();
    const QSignalBlocker b1(m_overrideCheck);
    const QSignalBlocker b2(m_tempSpin);
    const QSignalBlocker b3(m_humiditySpin);
    const QSignalBlocker b4(m_lightSpin);
    const QSignalBlocker b5(m_pauseHeartbeatCheck);
    const QSignalBlocker b6(m_abnormalCheck);
    const QSignalBlocker b7(m_delaySpin);
    m_overrideCheck->setChecked(false);
    m_pauseHeartbeatCheck->setChecked(false);
    m_abnormalCheck->setChecked(false);
    m_delaySpin->setValue(0);
    m_tempSpin->setValue(m_engine->config().baseTemperatureC);
    m_humiditySpin->setValue(m_engine->config().baseHumidityPct);
    m_lightSpin->setValue(m_engine->config().baseLightLux);
    if (m_engine->isGpsMode()) {
        const QSignalBlocker b8(m_gpsStatusCombo);
        const QSignalBlocker b9(m_gpsLatSpin);
        const QSignalBlocker b10(m_gpsLonSpin);
        const QSignalBlocker b11(m_gpsAutoCheck);
        const int index = m_gpsStatusCombo->findData(m_engine->gpsFixStatus());
        m_gpsStatusCombo->setCurrentIndex(index >= 0 ? index : 1);
        m_gpsLatSpin->setValue(m_engine->gpsLatitude());
        m_gpsLonSpin->setValue(m_engine->gpsLongitude());
        m_gpsAutoCheck->setChecked(m_engine->gpsAutoUpdate());
    }
    refreshStateLabels();
}

void SimulatorWindow::onGpsStatusChanged(int index)
{
    if (!m_engine->isGpsMode() || index < 0)
        return;
    m_engine->setGpsFixStatus(m_gpsStatusCombo->itemData(index).toString());
    m_engine->sendGpsNow();
    refreshStateLabels();
}

void SimulatorWindow::onGpsPositionChanged()
{
    if (!m_engine->isGpsMode())
        return;
    m_engine->setGpsPosition(m_gpsLatSpin->value(), m_gpsLonSpin->value());
    refreshStateLabels();
}

void SimulatorWindow::onGpsAutoToggled(bool enabled)
{
    if (!m_engine->isGpsMode())
        return;
    m_engine->setGpsAutoUpdate(enabled);
}

void SimulatorWindow::onGpsSendNow()
{
    m_engine->sendGpsNow();
}

void SimulatorWindow::refreshStateLabels()
{
    m_modeLabel->setText(m_engine->mode() == QStringLiteral("auto") ? QStringLiteral("自动") : QStringLiteral("手动"));
    m_lightLabel->setText(m_engine->lightOn() ? QStringLiteral("开启") : QStringLiteral("关闭"));
    m_motorLabel->setText(m_engine->motorOn() ? QStringLiteral("开启") : QStringLiteral("关闭"));
    m_stockLabel->setText(QStringLiteral("%1 / %2 g（软件模拟）")
                              .arg(m_engine->stockG(), 0, 'f', 1)
                              .arg(m_engine->capacityG(), 0, 'f', 1));
    if (m_engine->isGpsMode() && m_gpsStatusLabel) {
        const QString status = m_engine->gpsFixStatus();
        m_gpsStatusLabel->setText(QStringLiteral("定位状态：%1 (%2)  ·  周期 %3 ms")
                                      .arg(gpsStatusDisplay(status), status)
                                      .arg(m_engine->config().gpsIntervalMs));
        m_gpsCoordLabel->setText(QStringLiteral("当前模拟坐标：纬度 %1°，经度 %2°")
                                     .arg(m_engine->gpsLatitude(), 0, 'f', 6)
                                     .arg(m_engine->gpsLongitude(), 0, 'f', 6));
    }
}

void SimulatorWindow::onTelemetryGenerated(double temperatureC, double humidityPct, double lightLux, bool abnormal)
{
    m_envLabel->setText(QStringLiteral("%1 ℃ / %2 %RH / %3 lx%4")
                            .arg(temperatureC, 0, 'f', 1)
                            .arg(humidityPct, 0, 'f', 1)
                            .arg(lightLux, 0, 'f', 0)
                            .arg(abnormal ? QStringLiteral("  [异常注入]") : QString()));
}

void SimulatorWindow::appendLog(const QString &direction, const QString &text, bool isError)
{
    const QString line = QStringLiteral("[%1] [%2] %3")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")), direction, text);
    if (isError)
        m_logView->appendHtml(QStringLiteral("<span style='color:#b42318;'>%1</span>").arg(line.toHtmlEscaped()));
    else
        m_logView->appendPlainText(line);
}

} // namespace smartpet
