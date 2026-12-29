#include "feeding_simulator_window.h"

#include "simulator_connection.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDoubleSpinBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSpinBox>
#include <QVBoxLayout>

namespace smartpet {

FeedingSimulatorWindow::FeedingSimulatorWindow(SimulatorEngine *engine, SimulatorConnection *connection, QWidget *parent)
    : QWidget(parent)
    , m_engine(engine)
    , m_connection(connection)
{
    setWindowTitle(QStringLiteral("智能投喂模拟器"));
    resize(900, 700);
    setMinimumSize(760, 580);

    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(14, 14, 14, 14);
    root->setSpacing(10);

    auto *connectionGroup = new QGroupBox(QStringLiteral("连接"), this);
    auto *connectionLayout = new QGridLayout(connectionGroup);
    connectionLayout->setContentsMargins(14, 18, 14, 12);
    connectionLayout->setHorizontalSpacing(12);
    connectionLayout->setVerticalSpacing(10);
    auto *hostCaption = new QLabel(QStringLiteral("服务端地址"), connectionGroup);
    hostCaption->setObjectName(QStringLiteral("hintLabel"));
    auto *portCaption = new QLabel(QStringLiteral("端口"), connectionGroup);
    portCaption->setObjectName(QStringLiteral("hintLabel"));
    auto *statusCaption = new QLabel(QStringLiteral("连接状态"), connectionGroup);
    statusCaption->setObjectName(QStringLiteral("hintLabel"));
    m_hostEdit = new QLineEdit(connection->host(), connectionGroup);
    m_hostEdit->setMinimumWidth(170);
    m_portSpin = new QSpinBox(connectionGroup);
    m_portSpin->setRange(1, 65535);
    m_portSpin->setValue(connection->port());
    m_onlineButton = new QPushButton(QStringLiteral("上线"), connectionGroup);
    m_onlineButton->setObjectName(QStringLiteral("primaryButton"));
    m_connectionLabel = new QLabel(QStringLiteral("已下线"), connectionGroup);
    m_connectionLabel->setObjectName(QStringLiteral("connectionStatus"));
    m_connectionLabel->setStyleSheet(QStringLiteral("color: #64748b; font-weight: 600;"));
    m_connectionLabel->setWordWrap(true);
    m_connectionLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    connectionLayout->addWidget(hostCaption, 0, 0);
    connectionLayout->addWidget(m_hostEdit, 0, 1);
    connectionLayout->addWidget(portCaption, 0, 2);
    connectionLayout->addWidget(m_portSpin, 0, 3);
    connectionLayout->addWidget(m_onlineButton, 0, 4);
    connectionLayout->addWidget(statusCaption, 1, 0);
    connectionLayout->addWidget(m_connectionLabel, 1, 1, 1, 4);
    connectionLayout->setColumnStretch(1, 1);
    connectionLayout->setColumnStretch(4, 0);
    root->addWidget(connectionGroup);

    auto *stateGroup = new QGroupBox(QStringLiteral("模拟投喂器状态"), this);
    auto *stateLayout = new QGridLayout(stateGroup);
    stateLayout->setContentsMargins(14, 18, 14, 12);
    stateLayout->setHorizontalSpacing(12);
    stateLayout->setVerticalSpacing(9);
    auto makeCaption = [](const QString &text, QWidget *parent) {
        auto *label = new QLabel(text, parent);
        label->setObjectName(QStringLiteral("hintLabel"));
        return label;
    };
    m_stockLabel = new QLabel(QStringLiteral("-- g"), stateGroup);
    m_stockLabel->setObjectName(QStringLiteral("bigNumber"));
    m_capacityLabel = new QLabel(QStringLiteral("容量 -- g"), stateGroup);
    m_feedCountLabel = new QLabel(QStringLiteral("0 次"), stateGroup);
    m_dispensedLabel = new QLabel(QStringLiteral("0.0 g"), stateGroup);
    m_autoLabel = new QLabel(QStringLiteral("自动补粮：关闭"), stateGroup);
    m_autoLabel->setWordWrap(true);
    m_autoLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_stockBar = new QProgressBar(stateGroup);
    m_stockBar->setTextVisible(false);
    m_stockBar->setFixedHeight(20);
    m_stockBar->setRange(0, 1000);

    stateLayout->setColumnMinimumWidth(0, 86);
    stateLayout->setColumnMinimumWidth(2, 92);
    stateLayout->setColumnStretch(1, 1);
    stateLayout->setColumnStretch(3, 1);
    stateLayout->addWidget(makeCaption(QStringLiteral("当前模拟余量"), stateGroup), 0, 0);
    stateLayout->addWidget(m_stockLabel, 0, 1);
    stateLayout->addWidget(m_capacityLabel, 0, 2, 1, 2);
    stateLayout->addWidget(m_stockBar, 1, 0, 1, 4);
    stateLayout->addWidget(makeCaption(QStringLiteral("累计投喂"), stateGroup), 2, 0);
    stateLayout->addWidget(m_dispensedLabel, 2, 1);
    stateLayout->addWidget(makeCaption(QStringLiteral("成功投喂次数"), stateGroup), 2, 2);
    stateLayout->addWidget(m_feedCountLabel, 2, 3);
    stateLayout->addWidget(makeCaption(QStringLiteral("自动补粮"), stateGroup), 3, 0, Qt::AlignTop);
    stateLayout->addWidget(m_autoLabel, 3, 1, 1, 3);
    root->addWidget(stateGroup);

    auto *controlsRow = new QHBoxLayout;
    controlsRow->setSpacing(10);

    auto *stockGroup = new QGroupBox(QStringLiteral("本地模拟设置"), this);
    auto *stockLayout = new QGridLayout(stockGroup);
    stockLayout->setContentsMargins(14, 18, 14, 12);
    stockLayout->setHorizontalSpacing(10);
    stockLayout->setVerticalSpacing(8);
    auto *stockCaption = new QLabel(QStringLiteral("当前余量"), stockGroup);
    stockCaption->setObjectName(QStringLiteral("hintLabel"));
    m_stockSpin = new QDoubleSpinBox(stockGroup);
    m_stockSpin->setRange(0.0, 5000.0);
    m_stockSpin->setDecimals(1);
    m_stockSpin->setSingleStep(10.0);
    m_stockSpin->setSuffix(QStringLiteral(" g"));
    m_stockSpin->setValue(engine->stockG());
    m_stockSpin->setMinimumWidth(120);
    m_setStockButton = new QPushButton(QStringLiteral("设置模拟余量"), stockGroup);
    stockLayout->addWidget(stockCaption, 0, 0);
    stockLayout->addWidget(m_stockSpin, 0, 1);
    stockLayout->addWidget(m_setStockButton, 1, 0, 1, 2);
    stockLayout->setColumnStretch(1, 1);
    controlsRow->addWidget(stockGroup, 1);

    auto *faultGroup = new QGroupBox(QStringLiteral("可控故障注入 / 重置"), this);
    auto *faultLayout = new QGridLayout(faultGroup);
    faultLayout->setContentsMargins(14, 18, 14, 12);
    faultLayout->setHorizontalSpacing(10);
    faultLayout->setVerticalSpacing(8);
    m_pauseHeartbeatCheck = new QCheckBox(QStringLiteral("暂停心跳（用于离线测试）"), faultGroup);
    m_delaySpin = new QSpinBox(faultGroup);
    m_delaySpin->setRange(0, 15000);
    m_delaySpin->setSingleStep(100);
    m_delaySpin->setSuffix(QStringLiteral(" ms"));
    m_failModeCombo = new QComboBox(faultGroup);
    m_failModeCombo->addItem(QStringLiteral("不注入命令失败"), static_cast<int>(SimulatorEngine::FailMode::None));
    m_failModeCombo->addItem(QStringLiteral("仅下一命令失败"), static_cast<int>(SimulatorEngine::FailMode::Next));
    m_failModeCombo->addItem(QStringLiteral("所有命令失败"), static_cast<int>(SimulatorEngine::FailMode::Always));
    m_resetButton = new QPushButton(QStringLiteral("恢复默认模拟状态"), faultGroup);
    faultLayout->addWidget(m_pauseHeartbeatCheck, 0, 0, 1, 2);
    faultLayout->addWidget(new QLabel(QStringLiteral("命令延迟"), faultGroup), 1, 0);
    faultLayout->addWidget(m_delaySpin, 1, 1);
    faultLayout->addWidget(new QLabel(QStringLiteral("命令失败"), faultGroup), 2, 0);
    faultLayout->addWidget(m_failModeCombo, 2, 1);
    faultLayout->addWidget(m_resetButton, 3, 0, 1, 2);
    faultLayout->setColumnStretch(1, 1);
    controlsRow->addWidget(faultGroup, 1);
    root->addLayout(controlsRow);

    auto *logGroup = new QGroupBox(QStringLiteral("投喂器运行日志"), this);
    auto *logLayout = new QVBoxLayout(logGroup);
    m_logView = new QPlainTextEdit(logGroup);
    m_logView->setReadOnly(true);
    m_logView->setMaximumBlockCount(3000);
    m_logView->setObjectName(QStringLiteral("logView"));
    logLayout->addWidget(m_logView);
    root->addWidget(logGroup, 1);

    connect(m_onlineButton, &QPushButton::clicked, this, &FeedingSimulatorWindow::toggleOnline);
    connect(connection, &SimulatorConnection::stateChanged, this, &FeedingSimulatorWindow::onConnectionStateChanged);
    connect(connection, &SimulatorConnection::logLine, this, &FeedingSimulatorWindow::appendLog);
    connect(engine, &SimulatorEngine::logLine, this, &FeedingSimulatorWindow::appendLog);
    connect(engine, &SimulatorEngine::stateChanged, this, &FeedingSimulatorWindow::refreshStateLabels);
    connect(engine, &SimulatorEngine::failModeChanged, this, &FeedingSimulatorWindow::onEngineFailModeChanged);
    connect(m_setStockButton, &QPushButton::clicked, this, &FeedingSimulatorWindow::onSetStock);
    connect(m_pauseHeartbeatCheck, &QCheckBox::toggled, engine, &SimulatorEngine::setHeartbeatPaused);
    connect(m_delaySpin, QOverload<int>::of(&QSpinBox::valueChanged), engine, &SimulatorEngine::setCommandDelayMs);
    connect(m_failModeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &FeedingSimulatorWindow::onFailModeChanged);
    connect(m_resetButton, &QPushButton::clicked, this, &FeedingSimulatorWindow::onResetState);

    refreshStateLabels();
}

void FeedingSimulatorWindow::toggleOnline()
{
    if (m_connection->wantsOnline()) {
        m_connection->setOnline(false);
    } else {
        m_connection->setEndpoint(m_hostEdit->text(), static_cast<quint16>(m_portSpin->value()));
        m_connection->setOnline(true);
    }
}

void FeedingSimulatorWindow::onConnectionStateChanged(bool connected, const QString &statusText)
{
    Q_UNUSED(statusText);
    m_connectionLabel->setText(connected ? QStringLiteral("已连接") : QStringLiteral("已下线"));
    m_connectionLabel->setStyleSheet(connected
                                         ? QStringLiteral("color: #15803d; font-weight: 600;")
                                         : QStringLiteral("color: #64748b; font-weight: 600;"));
    m_onlineButton->setText(m_connection->wantsOnline() ? QStringLiteral("下线") : QStringLiteral("上线"));
    const bool editable = !m_connection->wantsOnline();
    m_hostEdit->setEnabled(editable);
    m_portSpin->setEnabled(editable);
    refreshStateLabels();
}

void FeedingSimulatorWindow::onFailModeChanged(int index)
{
    const auto mode = static_cast<SimulatorEngine::FailMode>(m_failModeCombo->itemData(index).toInt());
    m_engine->setFailMode(mode);
}

void FeedingSimulatorWindow::onEngineFailModeChanged(SimulatorEngine::FailMode mode)
{
    const QSignalBlocker blocker(m_failModeCombo);
    const int index = m_failModeCombo->findData(static_cast<int>(mode));
    if (index >= 0)
        m_failModeCombo->setCurrentIndex(index);
}

void FeedingSimulatorWindow::onResetState()
{
    m_engine->resetState();
    const QSignalBlocker b1(m_pauseHeartbeatCheck);
    const QSignalBlocker b2(m_delaySpin);
    const QSignalBlocker b3(m_failModeCombo);
    const QSignalBlocker b4(m_stockSpin);
    m_pauseHeartbeatCheck->setChecked(false);
    m_delaySpin->setValue(0);
    const int index = m_failModeCombo->findData(static_cast<int>(SimulatorEngine::FailMode::None));
    if (index >= 0)
        m_failModeCombo->setCurrentIndex(index);
    m_stockSpin->setValue(m_engine->stockG());
    refreshStateLabels();
}

void FeedingSimulatorWindow::onSetStock()
{
    m_engine->setStockG(m_stockSpin->value());
    m_stockSpin->setValue(m_engine->stockG());
    refreshStateLabels();
}

void FeedingSimulatorWindow::refreshStateLabels()
{
    const double capacity = m_engine->capacityG();
    const double stock = m_engine->stockG();
    m_stockLabel->setText(QStringLiteral("%1 g").arg(stock, 0, 'f', 1));
    m_capacityLabel->setText(QStringLiteral("容量 %1 g").arg(capacity, 0, 'f', 1));
    m_feedCountLabel->setText(QStringLiteral("%1 次").arg(m_engine->feedCount()));
    m_dispensedLabel->setText(QStringLiteral("%1 g").arg(m_engine->totalDispensedG(), 0, 'f', 1));
    m_autoLabel->setText(QStringLiteral("%1 · 阈值 %2 g · 每次补粮 %3 g · 已触发 %4 次")
                             .arg(m_engine->feederAutoMode() ? QStringLiteral("开启") : QStringLiteral("关闭"))
                             .arg(m_engine->feederAutoThresholdG(), 0, 'f', 1)
                             .arg(m_engine->feederAutoAddG(), 0, 'f', 1)
                             .arg(m_engine->autoRefillCount()));
    m_stockBar->setRange(0, 1000);
    m_stockBar->setValue(capacity > 0.0 ? static_cast<int>(qBound(0.0, stock / capacity * 1000.0, 1000.0)) : 0);
    m_stockSpin->setMaximum(capacity);
}

void FeedingSimulatorWindow::appendLog(const QString &direction, const QString &text, bool isError)
{
    const QString line = QStringLiteral("[%1] [%2] %3")
                             .arg(QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz")), direction, text);
    if (isError)
        m_logView->appendHtml(QStringLiteral("<span style='color:#b42318;'>%1</span>").arg(line.toHtmlEscaped()));
    else
        m_logView->appendPlainText(line);
}

} // namespace smartpet
