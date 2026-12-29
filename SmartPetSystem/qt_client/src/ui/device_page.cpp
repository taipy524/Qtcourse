#include "device_page.h"

#include "time_utils.h"
#include "ui_helpers.h"

#include <QComboBox>
#include <QFontMetrics>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSizePolicy>
#include <QSplitter>
#include <QTableView>
#include <QTimer>
#include <QVBoxLayout>

namespace smartpet {

DevicePage::DevicePage(DeviceService *deviceService, const QString &listenHost, quint16 listenPort, QWidget *parent)
    : QWidget(parent)
    , m_deviceService(deviceService)
    , m_listenHost(listenHost)
    , m_listenPort(listenPort)
    , m_logModel(new RecordTableModel(this))
{
    m_logModel->setTable({QStringLiteral("时间"), QStringLiteral("设备"), QStringLiteral("方向"), QStringLiteral("类别"),
                          QStringLiteral("级别"), QStringLiteral("消息类型"), QStringLiteral("摘要")}, {});
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(18, 16, 18, 16);
    root->setSpacing(12);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(QStringLiteral("设备管理与通信日志"), this);
    title->setObjectName(QStringLiteral("pageTitle"));
    auto *subtitle = new QLabel(QStringLiteral("Qt 作为 TCP 服务端监听；独立模拟器（后续 BearPi）作为客户端连接、握手、发送心跳与遥测并应答命令。"), this);
    subtitle->setObjectName(QStringLiteral("pageSubtitle"));
    subtitle->setWordWrap(true);
    subtitle->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    header->setSpacing(16);
    header->addWidget(title);
    header->addWidget(subtitle, 1);
    root->addLayout(header);

    auto *topRow = new QGridLayout;
    topRow->setContentsMargins(0, 0, 0, 0);
    topRow->setHorizontalSpacing(12);
    topRow->setVerticalSpacing(12);
    topRow->setColumnStretch(0, 2);
    topRow->setColumnStretch(1, 5);

    auto makeCaption = [](const QString &text, QWidget *parent) {
        auto *label = new QLabel(text, parent);
        label->setObjectName(QStringLiteral("hintLabel"));
        label->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        return label;
    };

    auto *serverGroup = new QGroupBox(QStringLiteral("TCP 服务端（Qt）"), this);
    serverGroup->setMinimumWidth(250);
    auto *serverLayout = new QGridLayout(serverGroup);
    serverLayout->setContentsMargins(14, 18, 14, 12);
    serverLayout->setHorizontalSpacing(12);
    serverLayout->setVerticalSpacing(10);
    m_listenStatus = new QLabel(serverGroup);
    m_listenStatus->setWordWrap(true);
    m_listenStatus->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_listenEndpoint = new QLabel(QStringLiteral("%1:%2").arg(m_listenHost).arg(m_listenPort), serverGroup);
    m_listenEndpoint->setWordWrap(true);
    m_listenEndpoint->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_listenButton = new QPushButton(QStringLiteral("停止监听"), serverGroup);
    serverLayout->setColumnMinimumWidth(0, 60);
    serverLayout->setColumnStretch(1, 1);
    serverLayout->addWidget(makeCaption(QStringLiteral("监听地址"), serverGroup), 0, 0, Qt::AlignTop);
    serverLayout->addWidget(m_listenEndpoint, 0, 1);
    serverLayout->addWidget(makeCaption(QStringLiteral("监听状态"), serverGroup), 1, 0, Qt::AlignTop);
    serverLayout->addWidget(m_listenStatus, 1, 1);
    serverLayout->addWidget(m_listenButton, 2, 0, 1, 2);
    topRow->addWidget(serverGroup, 0, 0);

    auto *deviceGroup = new QGroupBox(QStringLiteral("设备会话与在线状态"), this);
    auto *deviceLayout = new QGridLayout(deviceGroup);
    deviceLayout->setContentsMargins(14, 18, 14, 12);
    deviceLayout->setHorizontalSpacing(12);
    deviceLayout->setVerticalSpacing(10);
    m_deviceName = new QLabel(deviceGroup);
    m_deviceName->setWordWrap(true);
    m_deviceName->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    const QFontMetrics labelMetrics(m_deviceName->font());
    m_deviceName->setMinimumHeight(labelMetrics.lineSpacing() * 2 + 4);
    m_transportState = new QLabel(deviceGroup);
    m_onlineState = new QLabel(deviceGroup);
    m_sourceState = new QLabel(deviceGroup);
    m_lastHeartbeat = new QLabel(deviceGroup);
    m_lastHeartbeat->setWordWrap(true);
    m_lastTelemetry = new QLabel(deviceGroup);
    m_lastTelemetry->setWordWrap(true);
    m_lastError = new QLabel(deviceGroup);
    m_lastError->setWordWrap(false);
    m_lastError->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_stateSummary = new QLabel(deviceGroup);
    m_stateSummary->setWordWrap(true);
    m_stateSummary->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_stateSummary->setMinimumHeight(labelMetrics.lineSpacing() * 2 + 6);
    deviceLayout->setColumnMinimumWidth(0, 78);
    deviceLayout->setColumnMinimumWidth(2, 78);
    deviceLayout->setColumnStretch(1, 1);
    deviceLayout->setColumnStretch(3, 2);
    deviceLayout->addWidget(makeCaption(QStringLiteral("设备"), deviceGroup), 0, 0, Qt::AlignTop);
    deviceLayout->addWidget(m_deviceName, 0, 1, 1, 3);
    deviceLayout->addWidget(makeCaption(QStringLiteral("TCP"), deviceGroup), 1, 0);
    deviceLayout->addWidget(m_transportState, 1, 1);
    deviceLayout->addWidget(makeCaption(QStringLiteral("在线"), deviceGroup), 1, 2);
    deviceLayout->addWidget(m_onlineState, 1, 3);
    deviceLayout->addWidget(makeCaption(QStringLiteral("来源"), deviceGroup), 2, 0);
    deviceLayout->addWidget(m_sourceState, 2, 1);
    deviceLayout->addWidget(makeCaption(QStringLiteral("最近心跳"), deviceGroup), 2, 2, Qt::AlignTop);
    deviceLayout->addWidget(m_lastHeartbeat, 2, 3);
    deviceLayout->addWidget(makeCaption(QStringLiteral("最近遥测"), deviceGroup), 3, 0, Qt::AlignTop);
    deviceLayout->addWidget(m_lastTelemetry, 3, 1, 1, 3);
    deviceLayout->addWidget(makeCaption(QStringLiteral("最近错误"), deviceGroup), 4, 0, Qt::AlignTop);
    deviceLayout->addWidget(m_lastError, 4, 1, 1, 3);
    deviceLayout->addWidget(makeCaption(QStringLiteral("状态摘要"), deviceGroup), 5, 0, Qt::AlignTop);
    deviceLayout->addWidget(m_stateSummary, 5, 1, 1, 3);
    topRow->addWidget(deviceGroup, 0, 1);
    root->addLayout(topRow);

    auto *logGroup = new QGroupBox(QStringLiteral("通信与设备日志（连接 / 握手 / 心跳 / 遥测 / 命令 / 应答 / 协议错误）"), this);
    auto *logLayout = new QVBoxLayout(logGroup);
    auto *filterBar = new QHBoxLayout;
    filterBar->addWidget(new QLabel(QStringLiteral("类别"), logGroup));
    m_categoryCombo = new QComboBox(logGroup);
    m_categoryCombo->addItem(QStringLiteral("全部类别"), QString());
    m_categoryCombo->addItem(QStringLiteral("连接"), QStringLiteral("connection"));
    m_categoryCombo->addItem(QStringLiteral("系统"), QStringLiteral("system"));
    m_categoryCombo->addItem(QStringLiteral("协议"), QStringLiteral("protocol"));
    m_categoryCombo->addItem(QStringLiteral("握手"), QStringLiteral("hello"));
    m_categoryCombo->addItem(QStringLiteral("心跳"), QStringLiteral("heartbeat"));
    m_categoryCombo->addItem(QStringLiteral("遥测"), QStringLiteral("telemetry"));
    m_categoryCombo->addItem(QStringLiteral("命令"), QStringLiteral("command"));
    m_categoryCombo->addItem(QStringLiteral("应答"), QStringLiteral("ack"));
    m_categoryCombo->addItem(QStringLiteral("状态"), QStringLiteral("status"));
    m_categoryCombo->addItem(QStringLiteral("事件"), QStringLiteral("event"));
    filterBar->addWidget(m_categoryCombo);
    filterBar->addWidget(new QLabel(QStringLiteral("级别"), logGroup));
    m_levelCombo = new QComboBox(logGroup);
    m_levelCombo->addItem(QStringLiteral("全部级别"), QString());
    m_levelCombo->addItem(QStringLiteral("信息 info"), QStringLiteral("info"));
    m_levelCombo->addItem(QStringLiteral("警告 warn"), QStringLiteral("warn"));
    m_levelCombo->addItem(QStringLiteral("错误 error"), QStringLiteral("error"));
    filterBar->addWidget(m_levelCombo);
    auto *refreshButton = new QPushButton(QStringLiteral("刷新日志"), logGroup);
    filterBar->addWidget(refreshButton);
    filterBar->addStretch();
    logLayout->addLayout(filterBar);
    auto *limitHint = new QLabel(QStringLiteral("最多显示最近 300 条；点击一行查看原始报文/详情"), logGroup);
    limitHint->setObjectName(QStringLiteral("hintLabel"));
    limitHint->setWordWrap(true);
    logLayout->addWidget(limitHint);

    auto *splitter = new QSplitter(Qt::Vertical, logGroup);
    splitter->setChildrenCollapsible(false);
    m_logTable = new QTableView(splitter);
    m_logTable->setModel(m_logModel);
    configureTableView(m_logTable);
    m_logTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_logTable->horizontalHeader()->setSectionResizeMode(6, QHeaderView::Stretch);
    m_logTable->setColumnWidth(0, 140);
    m_logTable->setColumnWidth(1, 95);
    m_logTable->setColumnWidth(2, 55);
    m_logTable->setColumnWidth(3, 70);
    m_logTable->setColumnWidth(4, 55);
    m_logTable->setColumnWidth(5, 80);
    m_detailView = new QPlainTextEdit(splitter);
    m_detailView->setReadOnly(true);
    m_detailView->setPlaceholderText(QStringLiteral("选择一条日志查看原始报文或事件详情"));
    m_detailView->setObjectName(QStringLiteral("logView"));
    m_detailView->setMinimumHeight(80);
    splitter->addWidget(m_logTable);
    splitter->addWidget(m_detailView);
    splitter->setStretchFactor(0, 4);
    splitter->setStretchFactor(1, 1);
    logLayout->addWidget(splitter, 1);
    root->addWidget(logGroup, 1);

    connect(m_listenButton, &QPushButton::clicked, this, &DevicePage::toggleListening);
    connect(m_categoryCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &DevicePage::reloadLogs);
    connect(m_levelCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &DevicePage::reloadLogs);
    connect(refreshButton, &QPushButton::clicked, this, &DevicePage::reloadLogs);
    connect(m_logTable->selectionModel(), &QItemSelectionModel::selectionChanged, this, &DevicePage::updateDetail);
    connect(m_deviceService, &DeviceService::deviceStateChanged, this, [this](const QString &) { refreshInfo(); });
    connect(m_deviceService, &DeviceService::primaryDeviceChanged, this, [this](const QString &) { refreshInfo(); });
    connect(m_deviceService, &DeviceService::listeningChanged, this, &DevicePage::onListeningChanged);
    connect(m_deviceService, &DeviceService::logsChanged, this, [this]() {
        refreshInfo();
        if (isVisible())
            reloadLogs();
    });

    auto *timer = new QTimer(this);
    timer->setInterval(1500);
    connect(timer, &QTimer::timeout, this, [this]() {
        if (isVisible()) {
            refreshInfo();
            reloadLogs();
        }
    });
    timer->start();

    onListeningChanged(m_deviceService->isListening(),
                       m_deviceService->isListening() ? m_deviceService->listenEndpoint() : QString());
    refreshInfo();
    reloadLogs();
}

void DevicePage::onListeningChanged(bool listening, const QString &endpoint)
{
    Q_UNUSED(endpoint);
    m_listenStatus->setText(listening ? QStringLiteral("正在监听") : QStringLiteral("已停止监听"));
    m_listenStatus->setStyleSheet(QStringLiteral("color: %1; font-weight: 600;")
                                      .arg(listening ? QStringLiteral("#15803d") : QStringLiteral("#b45309")));
    m_listenButton->setText(listening ? QStringLiteral("停止监听") : QStringLiteral("开始监听"));
}

void DevicePage::toggleListening()
{
    if (m_deviceService->isListening()) {
        m_deviceService->stopListening();
        return;
    }
    QString error;
    if (!m_deviceService->startListening(m_listenHost, m_listenPort, &error))
        showWarning(this, QStringLiteral("启动监听失败"), error);
}

void DevicePage::refreshInfo()
{
    m_listenEndpoint->setText(QStringLiteral("%1:%2").arg(m_listenHost).arg(m_listenPort));
    QString deviceId = m_deviceService->primaryDeviceId();
    if (deviceId.isEmpty() || !m_deviceService->hasDevice(deviceId)) {
        // A feeder-only simulator is not an environment primary device; still show it here for diagnostics.
        const QStringList ids = m_deviceService->deviceIds();
        for (const QString &candidate : ids) {
            if (m_deviceService->hasDevice(candidate)) {
                deviceId = candidate;
                break;
            }
        }
    }
    if (deviceId.isEmpty() || !m_deviceService->hasDevice(deviceId)) {
        m_deviceName->setText(QStringLiteral("等待模拟器连接…"));
        m_deviceName->setToolTip(QString());
        m_lastError->setToolTip(QString());
        m_stateSummary->setToolTip(QString());
        m_transportState->setText(QStringLiteral("无连接"));
        m_onlineState->setText(QStringLiteral("离线"));
        m_onlineState->setStyleSheet(QStringLiteral("color: #b45309; font-weight: 600;"));
        m_sourceState->setText(QStringLiteral("--"));
        m_lastHeartbeat->setText(QStringLiteral("--"));
        m_lastTelemetry->setText(QStringLiteral("--"));
        m_lastError->setText(QStringLiteral("--"));
        m_stateSummary->setText(QStringLiteral("尚未收到 hello 握手；请启动 smartpet_simulator 并点击“上线并连接”。"));
        return;
    }
    const DeviceService::DeviceState state = m_deviceService->state(deviceId);
    const bool online = m_deviceService->isOnline(deviceId);
    const QString fullName = QStringLiteral("%1（%2）· %3%4")
                                 .arg(state.deviceName, deviceId, deviceRoleDisplayName(state.role),
                                      state.clientAddress.isEmpty() ? QString() : QStringLiteral(" @ %1").arg(state.clientAddress));
    m_deviceName->setText(fullName);
    m_deviceName->setToolTip(fullName);
    m_transportState->setText(state.transportConnected ? QStringLiteral("TCP 已连接") : QStringLiteral("TCP 未连接"));
    m_transportState->setStyleSheet(QStringLiteral("color: %1; font-weight: 600;")
                                        .arg(state.transportConnected ? QStringLiteral("#15803d") : QStringLiteral("#b91c1c")));
    m_onlineState->setText(online ? QStringLiteral("在线") : QStringLiteral("离线"));
    m_onlineState->setStyleSheet(QStringLiteral("color: %1; font-weight: 600;")
                                     .arg(online ? QStringLiteral("#15803d") : QStringLiteral("#b91c1c")));
    m_sourceState->setText(sourceDisplayName(state.source));
    const QDateTime hb = m_deviceService->lastHeartbeatReceivedUtc(deviceId);
    const QDateTime telem = m_deviceService->lastTelemetryReceivedUtc(deviceId);
    m_lastHeartbeat->setText(hb.isValid() ? toLocalDisplay(toUtcIso(hb)) : (state.lastHeartbeatAt.isEmpty() ? QStringLiteral("--") : toLocalDisplay(state.lastHeartbeatAt) + QStringLiteral("（上次会话）")));
    m_lastTelemetry->setText(telem.isValid() ? toLocalDisplay(toUtcIso(telem)) : (state.lastTelemetryAt.isEmpty() ? QStringLiteral("--") : toLocalDisplay(state.lastTelemetryAt) + QStringLiteral("（上次会话）")));
    const QString errorText = state.lastError.isEmpty() ? QStringLiteral("无") : state.lastError;
    m_lastError->setText(errorText);
    m_lastError->setToolTip(errorText);
    if (state.role == QStringLiteral("feeder")) {
        const QString summary = QStringLiteral("独立模拟投喂器（source=%1）｜ 仅支持 feed / refill 命令 ｜ 模拟储粮 %2 / %3 g")
                                    .arg(state.source)
                                    .arg(state.feederStockG, 0, 'f', 1)
                                    .arg(state.feederCapacityG, 0, 'f', 1);
        m_stateSummary->setText(summary);
        m_stateSummary->setToolTip(summary);
        return;
    }
    const QString modeText = state.mode == QStringLiteral("auto") ? QStringLiteral("自动") : QStringLiteral("手动");
    const QString lightText = state.lightOn ? QStringLiteral("开") : QStringLiteral("关");
    const QString motorText = state.motorOn ? QStringLiteral("开") : QStringLiteral("关");
    const QString feederCompact = state.hasFeeder
        ? QStringLiteral("%1/%2g").arg(state.feederStockG, 0, 'f', 1).arg(state.feederCapacityG, 0, 'f', 1)
        : QStringLiteral("未提供");
    m_stateSummary->setText(QStringLiteral("%1｜灯%2｜电机%3｜%4~%5℃ %6~%7%RH %8/%9lx｜粮%10")
                                .arg(modeText, lightText, motorText)
                                .arg(state.thresholds.tempLowC, 0, 'f', 1).arg(state.thresholds.tempHighC, 0, 'f', 1)
                                .arg(state.thresholds.humidityLowPct, 0, 'f', 0).arg(state.thresholds.humidityHighPct, 0, 'f', 0)
                                .arg(state.thresholds.lightOnBelowLux, 0, 'f', 0).arg(state.thresholds.lightOffAboveLux, 0, 'f', 0)
                                .arg(feederCompact));
    m_stateSummary->setToolTip(
        QStringLiteral("模式 %1｜补光灯 %2｜电机 %3｜阈值 温度 %4~%5 ℃、湿度 %6~%7 %RH、光照 %8/%9 lx｜模拟投喂器 %10")
            .arg(modeText, lightText, motorText)
            .arg(state.thresholds.tempLowC, 0, 'f', 1).arg(state.thresholds.tempHighC, 0, 'f', 1)
            .arg(state.thresholds.humidityLowPct, 0, 'f', 0).arg(state.thresholds.humidityHighPct, 0, 'f', 0)
            .arg(state.thresholds.lightOnBelowLux, 0, 'f', 0).arg(state.thresholds.lightOffAboveLux, 0, 'f', 0)
            .arg(state.hasFeeder ? QStringLiteral("%1 / %2 g（软件模拟）")
                                       .arg(state.feederStockG, 0, 'f', 1).arg(state.feederCapacityG, 0, 'f', 1)
                                 : QStringLiteral("未提供")));
}

void DevicePage::reloadLogs()
{
    DeviceLogFilter filter;
    filter.category = m_categoryCombo->currentData().toString();
    filter.level = m_levelCombo->currentData().toString();
    filter.limit = 300;
    const QVector<DeviceLogEntry> logs = m_deviceService->listLogs(filter);
    m_rawById.clear();
    QVector<TableRow> rows;
    for (const DeviceLogEntry &entry : logs) {
        m_rawById.insert(entry.id, entry.rawJson.isEmpty() ? entry.summary : entry.rawJson);
        TableRow row;
        row.id = entry.id;
        row.cells << toLocalDisplay(entry.createdAt)
                  << (entry.deviceId.isEmpty() ? QStringLiteral("—") : entry.deviceId)
                  << directionDisplayName(entry.direction)
                  << logCategoryDisplayName(entry.category)
                  << entry.level
                  << (entry.msgType.isEmpty() ? QStringLiteral("—") : entry.msgType)
                  << entry.summary;
        rows.append(row);
    }
    m_logModel->setTable({QStringLiteral("时间"), QStringLiteral("设备"), QStringLiteral("方向"), QStringLiteral("类别"),
                          QStringLiteral("级别"), QStringLiteral("消息类型"), QStringLiteral("摘要")}, rows);
    m_detailView->clear();
}

void DevicePage::updateDetail()
{
    const QModelIndexList rows = m_logTable->selectionModel()->selectedRows();
    if (rows.isEmpty()) {
        m_detailView->clear();
        return;
    }
    const int id = m_logModel->rowId(rows.first().row()).toInt();
    m_detailView->setPlainText(m_rawById.value(id));
}

} // namespace smartpet
