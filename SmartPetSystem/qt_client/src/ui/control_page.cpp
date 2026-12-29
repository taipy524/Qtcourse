#include "control_page.h"

#include "time_utils.h"
#include "ui_helpers.h"

#include <QDoubleSpinBox>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QSizePolicy>
#include <QSplitter>
#include <QTableView>
#include <QTimer>
#include <QVBoxLayout>

namespace smartpet {

ControlPage::ControlPage(ControlService *controlService, DeviceService *deviceService, QWidget *parent)
    : QWidget(parent)
    , m_controlService(controlService)
    , m_deviceService(deviceService)
    , m_logModel(new RecordTableModel(this))
{
    m_logModel->setTable({QStringLiteral("时间"), QStringLiteral("命令/事件"), QStringLiteral("触发"),
                          QStringLiteral("状态"), QStringLiteral("结果 / 错误")}, {});
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(18, 16, 18, 16);
    root->setSpacing(12);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(QStringLiteral("环境自动调节与远程控制"), this);
    title->setObjectName(QStringLiteral("pageTitle"));
    auto *subtitle = new QLabel(QStringLiteral("自动/手动策略由设备侧执行；Qt 的界面状态只由设备 hello、ACK 和 status 快照驱动。"), this);
    subtitle->setObjectName(QStringLiteral("pageSubtitle"));
    subtitle->setWordWrap(true);
    subtitle->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_connectionLabel = new QLabel(this);
    m_connectionLabel->setObjectName(QStringLiteral("hintLabel"));
    m_connectionLabel->setWordWrap(true);
    m_connectionLabel->setMinimumWidth(165);
    m_connectionLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    header->setSpacing(16);
    header->addWidget(title);
    header->addWidget(subtitle, 1);
    header->addWidget(m_connectionLabel);
    root->addLayout(header);

    auto *statusGroup = new QGroupBox(QStringLiteral("设备当前状态（权威状态来自设备）"), this);
    auto *statusLayout = new QVBoxLayout(statusGroup);
    statusLayout->setContentsMargins(14, 16, 14, 12);
    statusLayout->setSpacing(10);

    auto *statusRow = new QHBoxLayout;
    statusRow->setSpacing(24);
    const auto addStatusItem = [&](const QString &captionText, QLabel **valueLabel) {
        auto *box = new QWidget(statusGroup);
        auto *boxLayout = new QVBoxLayout(box);
        boxLayout->setContentsMargins(0, 0, 0, 0);
        boxLayout->setSpacing(4);
        auto *caption = new QLabel(captionText, box);
        caption->setObjectName(QStringLiteral("hintLabel"));
        auto *value = new QLabel(QStringLiteral("--"), box);
        value->setObjectName(QStringLiteral("stateValue"));
        value->setWordWrap(true);
        value->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
        boxLayout->addWidget(caption);
        boxLayout->addWidget(value);
        statusRow->addWidget(box, 1);
        *valueLabel = value;
    };
    addStatusItem(QStringLiteral("当前模式"), &m_modeValue);
    addStatusItem(QStringLiteral("补光灯"), &m_lightValue);
    addStatusItem(QStringLiteral("电机"), &m_motorValue);
    statusLayout->addLayout(statusRow);

    auto *statusFooter = new QGridLayout;
    statusFooter->setContentsMargins(0, 0, 0, 0);
    statusFooter->setHorizontalSpacing(12);
    statusFooter->setVerticalSpacing(8);
    auto *reasonCaption = new QLabel(QStringLiteral("最近控制原因"), statusGroup);
    reasonCaption->setObjectName(QStringLiteral("hintLabel"));
    reasonCaption->setMinimumWidth(92);
    m_reasonValue = new QLabel(QStringLiteral("--"), statusGroup);
    m_reasonValue->setObjectName(QStringLiteral("stateValue"));
    m_reasonValue->setWordWrap(true);
    m_reasonValue->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    auto *updatedCaption = new QLabel(QStringLiteral("状态更新时间"), statusGroup);
    updatedCaption->setObjectName(QStringLiteral("hintLabel"));
    updatedCaption->setMinimumWidth(92);
    m_updatedValue = new QLabel(QStringLiteral("--"), statusGroup);
    m_updatedValue->setObjectName(QStringLiteral("stateValue"));
    m_updatedValue->setWordWrap(true);
    statusFooter->addWidget(reasonCaption, 0, 0, Qt::AlignTop);
    statusFooter->addWidget(m_reasonValue, 0, 1);
    statusFooter->addWidget(updatedCaption, 1, 0, Qt::AlignTop);
    statusFooter->addWidget(m_updatedValue, 1, 1);
    statusFooter->setColumnStretch(1, 1);
    statusLayout->addLayout(statusFooter);
    root->addWidget(statusGroup);

    m_feedbackLabel = new QLabel(QStringLiteral("等待设备连接"), this);
    m_feedbackLabel->setObjectName(QStringLiteral("feedbackLabel"));
    m_feedbackLabel->setWordWrap(true);
    root->addWidget(m_feedbackLabel);

    m_splitter = new QSplitter(Qt::Horizontal, this);
    m_splitter->setChildrenCollapsible(false);
    auto *leftScroll = new QScrollArea(m_splitter);
    leftScroll->setWidgetResizable(true);
    leftScroll->setFrameShape(QFrame::NoFrame);
    leftScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    leftScroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));
    leftScroll->viewport()->setAutoFillBackground(false);
    auto *leftPanel = new QWidget;
    leftPanel->setAutoFillBackground(false);
    auto *leftLayout = new QVBoxLayout(leftPanel);
    leftLayout->setContentsMargins(0, 0, 8, 0);
    leftLayout->setSpacing(10);

    // Mode group
    auto *modeGroup = new QGroupBox(QStringLiteral("运行模式"), leftPanel);
    auto *modeLayout = new QVBoxLayout(modeGroup);
    auto *modeButtons = new QHBoxLayout;
    modeButtons->setSpacing(8);
    m_autoButton = new QPushButton(QStringLiteral("切换为自动模式"), modeGroup);
    m_autoButton->setObjectName(QStringLiteral("primaryButton"));
    m_manualButton = new QPushButton(QStringLiteral("切换为手动模式"), modeGroup);
    modeButtons->addWidget(m_autoButton, 1);
    modeButtons->addWidget(m_manualButton, 1);
    modeLayout->addLayout(modeButtons);
    auto *modeHint = new QLabel(QStringLiteral("自动模式：设备根据阈值与回差自动控制补光灯和电机，手动执行器按钮不可用。\n手动模式：设备不执行自动规则，只接受 Qt 的手动开关命令；切换模式不会自动改变当前执行器状态。"), modeGroup);
    modeHint->setObjectName(QStringLiteral("hintLabel"));
    modeHint->setWordWrap(true);
    modeLayout->addWidget(modeHint);
    leftLayout->addWidget(modeGroup);

    // Manual actuators
    auto *manualGroup = new QGroupBox(QStringLiteral("手动控制执行器（仅手动模式可用）"), leftPanel);
    auto *manualLayout = new QVBoxLayout(manualGroup);
    auto *actuatorRow = new QGridLayout;
    actuatorRow->setHorizontalSpacing(8);
    actuatorRow->setVerticalSpacing(8);
    m_lightOnButton = new QPushButton(QStringLiteral("打开补光灯"), manualGroup);
    m_lightOffButton = new QPushButton(QStringLiteral("关闭补光灯"), manualGroup);
    m_motorOnButton = new QPushButton(QStringLiteral("开启电机"), manualGroup);
    m_motorOffButton = new QPushButton(QStringLiteral("关闭电机"), manualGroup);
    actuatorRow->addWidget(m_lightOnButton, 0, 0);
    actuatorRow->addWidget(m_lightOffButton, 0, 1);
    actuatorRow->addWidget(m_motorOnButton, 1, 0);
    actuatorRow->addWidget(m_motorOffButton, 1, 1);
    actuatorRow->setColumnStretch(0, 1);
    actuatorRow->setColumnStretch(1, 1);
    manualLayout->addLayout(actuatorRow);
    auto *manualHint = new QLabel(QStringLiteral("每个开关按钮是一条真实 TCP 命令；发送后进入“等待设备应答”，收到匹配 ACK 才更新状态。手动模式下自动规则不会覆盖用户操作。"), manualGroup);
    manualHint->setObjectName(QStringLiteral("hintLabel"));
    manualHint->setWordWrap(true);
    manualLayout->addWidget(manualHint);
    leftLayout->addWidget(manualGroup);

    // Thresholds
    auto *thresholdGroup = new QGroupBox(QStringLiteral("阈值与回差（随命令保存到模拟设备/后续 BearPi）"), leftPanel);
    auto *thresholdLayout = new QVBoxLayout(thresholdGroup);
    thresholdLayout->setSpacing(10);
    auto *thresholdGrid = new QGridLayout;
    thresholdGrid->setContentsMargins(0, 0, 0, 0);
    thresholdGrid->setHorizontalSpacing(8);
    thresholdGrid->setVerticalSpacing(10);
    auto makeSpin = [this](QWidget *parent, double minValue, double maxValue, double step, int decimals, const QString &suffix) {
        auto *spin = new QDoubleSpinBox(parent);
        spin->setRange(minValue, maxValue);
        spin->setSingleStep(step);
        spin->setDecimals(decimals);
        spin->setSuffix(suffix);
        spin->setMinimumWidth(104);
        spin->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, &ControlPage::onThresholdEdited);
        return spin;
    };
    m_tempLow = makeSpin(thresholdGroup, -40.0, 80.0, 0.5, 1, QStringLiteral(" ℃"));
    m_tempHigh = makeSpin(thresholdGroup, -40.0, 80.0, 0.5, 1, QStringLiteral(" ℃"));
    m_tempHyst = makeSpin(thresholdGroup, 0.0, 30.0, 0.5, 1, QStringLiteral(" ℃"));
    m_humLow = makeSpin(thresholdGroup, 0.0, 100.0, 1.0, 1, QStringLiteral(" %RH"));
    m_humHigh = makeSpin(thresholdGroup, 0.0, 100.0, 1.0, 1, QStringLiteral(" %RH"));
    m_humHyst = makeSpin(thresholdGroup, 0.0, 50.0, 1.0, 1, QStringLiteral(" %RH"));
    m_lightOn = makeSpin(thresholdGroup, 0.0, 200000.0, 10.0, 0, QStringLiteral(" lx"));
    m_lightOff = makeSpin(thresholdGroup, 0.0, 200000.0, 10.0, 0, QStringLiteral(" lx"));

    const auto addThresholdCaption = [&](int row, int column, const QString &text) {
        auto *caption = new QLabel(text, thresholdGroup);
        caption->setObjectName(QStringLiteral("hintLabel"));
        caption->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        thresholdGrid->addWidget(caption, row, column);
    };
    const auto addRowTitle = [&](int row, const QString &text) {
        auto *title = new QLabel(text, thresholdGroup);
        title->setMinimumWidth(76);
        title->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        thresholdGrid->addWidget(title, row, 0);
    };
    addRowTitle(0, QStringLiteral("温度阈值"));
    addThresholdCaption(0, 1, QStringLiteral("下限"));
    thresholdGrid->addWidget(m_tempLow, 0, 2);
    addThresholdCaption(0, 3, QStringLiteral("上限"));
    thresholdGrid->addWidget(m_tempHigh, 0, 4);
    addThresholdCaption(0, 5, QStringLiteral("回差"));
    thresholdGrid->addWidget(m_tempHyst, 0, 6);

    addRowTitle(1, QStringLiteral("湿度阈值"));
    addThresholdCaption(1, 1, QStringLiteral("下限"));
    thresholdGrid->addWidget(m_humLow, 1, 2);
    addThresholdCaption(1, 3, QStringLiteral("上限"));
    thresholdGrid->addWidget(m_humHigh, 1, 4);
    addThresholdCaption(1, 5, QStringLiteral("回差"));
    thresholdGrid->addWidget(m_humHyst, 1, 6);

    addRowTitle(2, QStringLiteral("光照阈值"));
    addThresholdCaption(2, 1, QStringLiteral("低于"));
    thresholdGrid->addWidget(m_lightOn, 2, 2);
    addThresholdCaption(2, 3, QStringLiteral("开灯；达到"));
    thresholdGrid->addWidget(m_lightOff, 2, 4);
    addThresholdCaption(2, 5, QStringLiteral("关灯"));
    thresholdGrid->setColumnStretch(2, 1);
    thresholdGrid->setColumnStretch(4, 1);
    thresholdGrid->setColumnStretch(6, 1);
    thresholdLayout->addLayout(thresholdGrid);

    m_thresholdHint = new QLabel(QStringLiteral("规则：光照低于开灯阈值时开灯，达到关灯阈值才关灯；温度或湿度超过上限时开启电机，两项都回落到“上限减回差”以内才关闭。"), thresholdGroup);
    m_thresholdHint->setWordWrap(true);
    m_thresholdHint->setObjectName(QStringLiteral("hintLabel"));
    thresholdLayout->addWidget(m_thresholdHint);
    auto *thresholdButtons = new QHBoxLayout;
    m_applyThresholdsButton = new QPushButton(QStringLiteral("下发阈值到设备"), thresholdGroup);
    m_applyThresholdsButton->setObjectName(QStringLiteral("primaryButton"));
    m_resetThresholdsButton = new QPushButton(QStringLiteral("恢复为设备当前值"), thresholdGroup);
    thresholdButtons->addWidget(m_applyThresholdsButton);
    thresholdButtons->addWidget(m_resetThresholdsButton);
    thresholdButtons->addStretch();
    thresholdLayout->addLayout(thresholdButtons);
    leftLayout->addWidget(thresholdGroup, 1);

    // Logs
    auto *logPanel = new QGroupBox(QStringLiteral("控制日志（手动命令、自动调节、设备本地变化）"), m_splitter);
    auto *logLayout = new QVBoxLayout(logPanel);
    m_logTable = new QTableView(logPanel);
    m_logTable->setModel(m_logModel);
    configureTableView(m_logTable);
    m_logTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_logTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    m_logTable->setColumnWidth(0, 132);
    m_logTable->setColumnWidth(1, 90);
    m_logTable->setColumnWidth(2, 62);
    m_logTable->setColumnWidth(3, 84);
    logLayout->addWidget(m_logTable);
    auto *logHint = new QLabel(QStringLiteral("日志包含命令参数、发送状态、执行结果、错误原因；自动调节与本地事件也一并记录。"), logPanel);
    logHint->setObjectName(QStringLiteral("hintLabel"));
    logHint->setWordWrap(true);
    logLayout->addWidget(logHint);

    leftScroll->setWidget(leftPanel);
    m_splitter->addWidget(leftScroll);
    m_splitter->addWidget(logPanel);
    m_splitter->setStretchFactor(0, 5);
    m_splitter->setStretchFactor(1, 4);
    m_splitter->setSizes({600, 540});
    root->addWidget(m_splitter, 1);

    connect(m_autoButton, &QPushButton::clicked, this, [this]() { applyMode(QStringLiteral("auto")); });
    connect(m_manualButton, &QPushButton::clicked, this, [this]() { applyMode(QStringLiteral("manual")); });
    connect(m_lightOnButton, &QPushButton::clicked, this, [this]() { applyLight(true); });
    connect(m_lightOffButton, &QPushButton::clicked, this, [this]() { applyLight(false); });
    connect(m_motorOnButton, &QPushButton::clicked, this, [this]() { applyMotor(true); });
    connect(m_motorOffButton, &QPushButton::clicked, this, [this]() { applyMotor(false); });
    connect(m_applyThresholdsButton, &QPushButton::clicked, this, &ControlPage::applyThresholds);
    connect(m_resetThresholdsButton, &QPushButton::clicked, this, &ControlPage::resetThresholdEditors);
    connect(m_controlService, &ControlService::commandFinished, this, &ControlPage::onCommandFinished);
    connect(m_controlService, &ControlService::controlLogsChanged, this, &ControlPage::reloadLogs);
    connect(m_deviceService, &DeviceService::deviceStateChanged, this, [this](const QString &) { refreshState(); });
    connect(m_deviceService, &DeviceService::primaryDeviceChanged, this, [this](const QString &) { refreshState(); });

    auto *timer = new QTimer(this);
    timer->setInterval(2000);
    connect(timer, &QTimer::timeout, this, [this]() {
        if (isVisible())
            reloadLogs();
    });
    timer->start();

    refreshState();
    reloadLogs();
}

void ControlPage::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (!m_splitter)
        return;
    const bool stacked = width() < 1100;
    if (stacked == m_stacked)
        return;
    m_stacked = stacked;
    m_splitter->setOrientation(stacked ? Qt::Vertical : Qt::Horizontal);
    if (stacked)
        m_splitter->setSizes({280, 200});
    else
        m_splitter->setSizes({600, 540});
}

void ControlPage::setFeedback(const QString &text, const QString &color)
{
    m_feedbackLabel->setText(text);
    m_feedbackLabel->setStyleSheet(QStringLiteral("color: %1;").arg(color));
}

void ControlPage::onThresholdEdited()
{
    if (m_populating)
        return;
    m_thresholdsDirty = true;
    m_thresholdHint->setText(QStringLiteral("阈值已修改但尚未下发，点击“下发阈值到设备”后才会生效。"));
    m_thresholdHint->setStyleSheet(QStringLiteral("color: #b45309;"));
}

void ControlPage::populateThresholds(const Thresholds &t)
{
    m_populating = true;
    m_tempLow->setValue(t.tempLowC);
    m_tempHigh->setValue(t.tempHighC);
    m_tempHyst->setValue(t.tempHysteresisC);
    m_humLow->setValue(t.humidityLowPct);
    m_humHigh->setValue(t.humidityHighPct);
    m_humHyst->setValue(t.humidityHysteresisPct);
    m_lightOn->setValue(t.lightOnBelowLux);
    m_lightOff->setValue(t.lightOffAboveLux);
    m_populating = false;
}

Thresholds ControlPage::editorThresholds() const
{
    Thresholds t;
    t.tempLowC = m_tempLow->value();
    t.tempHighC = m_tempHigh->value();
    t.tempHysteresisC = m_tempHyst->value();
    t.humidityLowPct = m_humLow->value();
    t.humidityHighPct = m_humHigh->value();
    t.humidityHysteresisPct = m_humHyst->value();
    t.lightOnBelowLux = m_lightOn->value();
    t.lightOffAboveLux = m_lightOff->value();
    return t;
}

void ControlPage::refreshState()
{
    const QString deviceId = m_deviceService->primaryDeviceId();
    const bool hasDevice = !deviceId.isEmpty();
    const bool online = hasDevice && m_deviceService->isOnline(deviceId);
    const DeviceService::DeviceState state = m_deviceService->state(deviceId);

    if (!hasDevice) {
        m_connectionLabel->setText(QStringLiteral("未发现设备"));
        m_modeValue->setText(QStringLiteral("--"));
        m_lightValue->setText(QStringLiteral("--"));
        m_motorValue->setText(QStringLiteral("--"));
        m_reasonValue->setText(QStringLiteral("--"));
        m_updatedValue->setText(QStringLiteral("--"));
        m_autoButton->setText(QStringLiteral("切换为自动模式"));
        m_manualButton->setText(QStringLiteral("切换为手动模式"));
    } else {
        m_connectionLabel->setText(QStringLiteral("%1 · %2").arg(deviceId, online ? QStringLiteral("在线") : QStringLiteral("离线")));
        m_modeValue->setText(state.mode == QStringLiteral("auto") ? QStringLiteral("自动模式") : QStringLiteral("手动模式"));
        m_lightValue->setText(state.lightOn ? QStringLiteral("开启") : QStringLiteral("关闭"));
        m_motorValue->setText(state.motorOn ? QStringLiteral("开启") : QStringLiteral("关闭"));
        m_reasonValue->setText(state.lastReason.isEmpty() ? QStringLiteral("--") : actuatorReasonDisplayName(state.lastReason));
        m_updatedValue->setText(toLocalDisplay(state.updatedAt));
        m_autoButton->setText(state.mode == QStringLiteral("auto") ? QStringLiteral("当前：自动模式") : QStringLiteral("切换为自动模式"));
        m_manualButton->setText(state.mode == QStringLiteral("manual") ? QStringLiteral("当前：手动模式") : QStringLiteral("切换为手动模式"));
        if (!m_thresholdsDirty && !m_pending)
            populateThresholds(state.thresholds);
    }

    const bool canCommand = online && !m_pending;
    m_autoButton->setEnabled(canCommand && state.mode != QStringLiteral("auto"));
    m_manualButton->setEnabled(canCommand && state.mode != QStringLiteral("manual"));
    const bool manual = canCommand && state.mode == QStringLiteral("manual");
    m_lightOnButton->setEnabled(manual && !state.lightOn);
    m_lightOffButton->setEnabled(manual && state.lightOn);
    m_motorOnButton->setEnabled(manual && !state.motorOn);
    m_motorOffButton->setEnabled(manual && state.motorOn);
    m_applyThresholdsButton->setEnabled(canCommand);
    m_resetThresholdsButton->setEnabled(online && !m_pending && m_thresholdsDirty);

    if (!online && !m_pending) {
        setFeedback(hasDevice ? QStringLiteral("设备离线：当前显示最后已知状态，控制命令已禁用。")
                              : QStringLiteral("等待模拟器连接：请先启动 Qt 监听，再启动独立设备模拟器。"),
                    QStringLiteral("#b45309"));
    } else if (online && !m_pending
               && (m_feedbackLabel->text().startsWith(QStringLiteral("设备离线"))
                   || m_feedbackLabel->text().startsWith(QStringLiteral("等待模拟器连接")))) {
        setFeedback(QStringLiteral("设备在线，可以下发控制命令。"), QStringLiteral("#475569"));
    }
}

void ControlPage::rejectSubmission(const QString &error)
{
    showWarning(this, QStringLiteral("命令未发送"), error);
}

void ControlPage::setPending(const SubmitOutcome &outcome, const QString &command)
{
    m_pending = true;
    m_pendingRequestId = outcome.requestId;
    m_pendingCommand = command;
    setFeedback(QStringLiteral("命令已发送（%1），等待设备应答… request_id=%2")
                    .arg(commandDisplayName(command), outcome.requestId), QStringLiteral("#1d4ed8"));
    refreshState();
}

void ControlPage::applyMode(const QString &mode)
{
    const QString deviceId = m_deviceService->primaryDeviceId();
    const SubmitOutcome outcome = m_controlService->setMode(deviceId, mode);
    if (!outcome.accepted) {
        rejectSubmission(outcome.errorMessage);
        return;
    }
    setPending(outcome, QStringLiteral("set_mode"));
}

void ControlPage::applyLight(bool on)
{
    const QString deviceId = m_deviceService->primaryDeviceId();
    const SubmitOutcome outcome = m_controlService->setLight(deviceId, on);
    if (!outcome.accepted) {
        rejectSubmission(outcome.errorMessage);
        return;
    }
    setPending(outcome, QStringLiteral("set_light"));
}

void ControlPage::applyMotor(bool on)
{
    const QString deviceId = m_deviceService->primaryDeviceId();
    const SubmitOutcome outcome = m_controlService->setMotor(deviceId, on);
    if (!outcome.accepted) {
        rejectSubmission(outcome.errorMessage);
        return;
    }
    setPending(outcome, QStringLiteral("set_motor"));
}

void ControlPage::applyThresholds()
{
    const Thresholds t = editorThresholds();
    QString error;
    if (!Thresholds::validate(t, &error)) {
        showWarning(this, QStringLiteral("阈值无效"), error);
        return;
    }
    const QString deviceId = m_deviceService->primaryDeviceId();
    const SubmitOutcome outcome = m_controlService->setThresholds(deviceId, t);
    if (!outcome.accepted) {
        rejectSubmission(outcome.errorMessage);
        return;
    }
    setPending(outcome, QStringLiteral("set_thresholds"));
}

void ControlPage::resetThresholdEditors()
{
    const QString deviceId = m_deviceService->primaryDeviceId();
    if (deviceId.isEmpty())
        return;
    m_thresholdsDirty = false;
    m_thresholdHint->setText(QStringLiteral("已恢复为设备当前阈值。规则：光照低于开灯阈值时开灯，达到关灯阈值才关灯；温度或湿度超过上限时开启电机，两项都回落到“上限减回差”以内才关闭。"));
    m_thresholdHint->setStyleSheet(QString());
    populateThresholds(m_deviceService->state(deviceId).thresholds);
    refreshState();
}

void ControlPage::onCommandFinished(const CommandResult &result)
{
    if (!m_pending || result.requestId != m_pendingRequestId)
        return;
    m_pending = false;
    m_pendingRequestId.clear();
    const QString command = m_pendingCommand;
    m_pendingCommand.clear();
    if (result.success) {
        if (command == QStringLiteral("set_thresholds")) {
            m_thresholdsDirty = false;
            m_thresholdHint->setText(QStringLiteral("阈值已由设备确认生效。"));
            m_thresholdHint->setStyleSheet(QStringLiteral("color: #15803d;"));
        }
        setFeedback(QStringLiteral("命令执行成功：%1（request_id=%2）").arg(commandDisplayName(command), result.requestId),
                    QStringLiteral("#15803d"));
    } else {
        const QString statusText = result.status == QStringLiteral("timeout") ? QStringLiteral("应答超时")
                                                                               : commandStatusDisplayName(result.status);
        setFeedback(QStringLiteral("命令未成功：%1 · %2 [%3] %4（request_id=%5）")
                        .arg(commandDisplayName(command), statusText, result.errorCode, result.errorMessage, result.requestId),
                    QStringLiteral("#b91c1c"));
    }
    refreshState();
    if (m_deviceService->hasDevice()) {
        const DeviceService::DeviceState state = m_deviceService->primaryState();
        if (!m_thresholdsDirty)
            populateThresholds(state.thresholds);
    }
}

void ControlPage::reloadLogs()
{
    const QVector<ControlLogEntry> entries = m_controlService->listControlLogs(200);
    QVector<TableRow> rows;
    for (const ControlLogEntry &entry : entries) {
        TableRow row;
        row.id = entry.id;
        QString outcome = entry.reasonCode.isEmpty() ? entry.resultJson : actuatorReasonDisplayName(entry.reasonCode);
        if (!entry.resultJson.isEmpty() && entry.resultJson != QStringLiteral("{}") && !entry.reasonCode.startsWith(QStringLiteral("CMD_")))
            outcome += QStringLiteral("  ") + entry.resultJson;
        if (!entry.errorCode.isEmpty())
            outcome += QStringLiteral("  | 错误: [%1] %2").arg(entry.errorCode, entry.errorMessage);
        if (outcome.size() > 180)
            outcome = outcome.left(177) + QStringLiteral("...");
        row.cells << toLocalDisplay(entry.createdAt) << commandDisplayName(entry.command)
                  << triggerDisplayName(entry.triggerType) << commandStatusDisplayName(entry.status)
                  << outcome;
        rows.append(row);
    }
    m_logModel->setTable({QStringLiteral("时间"), QStringLiteral("命令/事件"), QStringLiteral("触发"),
                          QStringLiteral("状态"), QStringLiteral("结果 / 错误")}, rows);
}

} // namespace smartpet
