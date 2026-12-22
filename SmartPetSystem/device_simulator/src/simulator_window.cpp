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

SimulatorWindow::SimulatorWindow(SimulatorEngine *engine, SimulatorConnection *connection, QWidget *parent)
    : QWidget(parent)
    , m_engine(engine)
    , m_connection(connection)
{
    setWindowTitle(QStringLiteral("智能宠物设备模拟器（独立进程）"));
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

    auto *middle = new QHBoxLayout();

    // Simulation data group
    auto *dataGroup = new QGroupBox(QStringLiteral("遥测数据源（固定种子，可重复）"), this);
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
    refreshStateLabels();
}

void SimulatorWindow::refreshStateLabels()
{
    m_modeLabel->setText(m_engine->mode() == QStringLiteral("auto") ? QStringLiteral("自动") : QStringLiteral("手动"));
    m_lightLabel->setText(m_engine->lightOn() ? QStringLiteral("开启") : QStringLiteral("关闭"));
    m_motorLabel->setText(m_engine->motorOn() ? QStringLiteral("开启") : QStringLiteral("关闭"));
    m_stockLabel->setText(QStringLiteral("%1 / %2 g（软件模拟）")
                              .arg(m_engine->stockG(), 0, 'f', 1)
                              .arg(m_engine->capacityG(), 0, 'f', 1));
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
