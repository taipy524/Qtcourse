#include "device_page.h"

#include "time_utils.h"
#include "ui_helpers.h"

#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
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
    header->addWidget(title);
    header->addSpacing(16);
    header->addWidget(subtitle, 1);
    root->addLayout(header);

    auto *topRow = new QHBoxLayout;
    topRow->setSpacing(12);

    auto *serverGroup = new QGroupBox(QStringLiteral("TCP 服务端（Qt）"), this);
    auto *serverLayout = new QGridLayout(serverGroup);
    serverLayout->setContentsMargins(10, 14, 10, 8);
    m_listenStatus = new QLabel(serverGroup);
    m_listenEndpoint = new QLabel(QStringLiteral("%1:%2").arg(m_listenHost).arg(m_listenPort), serverGroup);
    m_listenButton = new QPushButton(QStringLiteral("停止监听"), serverGroup);
    serverLayout->addWidget(new QLabel(QStringLiteral("监听地址"), serverGroup), 0, 0);
    serverLayout->addWidget(m_listenEndpoint, 0, 1);
    serverLayout->addWidget(new QLabel(QStringLiteral("监听状态"), serverGroup), 1, 0);
    serverLayout->addWidget(m_listenStatus, 1, 1);
    serverLayout->addWidget(m_listenButton, 2, 0, 1, 2);
    serverLayout->setColumnStretch(1, 1);
    topRow->addWidget(serverGroup, 1);

    auto *deviceGroup = new QGroupBox(QStringLiteral("设备会话与在线状态"), this);
    auto *deviceLayout = new QGridLayout(deviceGroup);
    deviceLayout->setContentsMargins(10, 14, 10, 8);
    m_deviceName = new QLabel(deviceGroup);
    m_deviceName->setWordWrap(true);
    m_deviceId = new QLabel(deviceGroup);
    m_deviceRole = new QLabel(deviceGroup);
    m_transportState = new QLabel(deviceGroup);
    m_onlineState = new QLabel(deviceGroup);
    m_sourceState = new QLabel(deviceGroup);
    m_lastHeartbeat = new QLabel(deviceGroup);
    m_lastTelemetry = new QLabel(deviceGroup);
    m_lastError = new QLabel(deviceGroup);
    m_lastError->setWordWrap(true);
    m_stateSummary = new QLabel(deviceGroup);
    m_stateSummary->setWordWrap(true);
    deviceLayout->addWidget(new QLabel(QStringLiteral("设备"), deviceGroup), 0, 0);
    deviceLayout->addWidget(m_deviceName, 0, 1, 1, 3);
    deviceLayout->addWidget(new QLabel(QStringLiteral("TCP"), deviceGroup), 1, 0);
    deviceLayout->addWidget(m_transportState, 1, 1);
    deviceLayout->addWidget(new QLabel(QStringLiteral("在线"), deviceGroup), 1, 2);
    deviceLayout->addWidget(m_onlineState, 1, 3);
    deviceLayout->addWidget(new QLabel(QStringLiteral("来源"), deviceGroup), 2, 0);
    deviceLayout->addWidget(m_sourceState, 2, 1);
    deviceLayout->addWidget(new QLabel(QStringLiteral("最近心跳"), deviceGroup), 2, 2);
    deviceLayout->addWidget(m_lastHeartbeat, 2, 3);
    deviceLayout->addWidget(new QLabel(QStringLiteral("最近遥测"), deviceGroup), 3, 0);
    deviceLayout->addWidget(m_lastTelemetry, 3, 1, 1, 3);
    deviceLayout->addWidget(new QLabel(QStringLiteral("最近错误"), deviceGroup), 4, 0);
    deviceLayout->addWidget(m_lastError, 4, 1, 1, 3);
    deviceLayout->addWidget(new QLabel(QStringLiteral("状态摘要"), deviceGroup), 5, 0);
    deviceLayout->addWidget(m_stateSummary, 5, 1, 1, 3);
    deviceLayout->setColumnStretch(1, 1);
    deviceLayout->setColumnStretch(3, 1);
    topRow->addWidget(deviceGroup, 2);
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
    auto *limitHint = new QLabel(QStringLiteral("最多显示最近 300 条；点击一行查看原始报文/详情"), logGroup);
    limitHint->setObjectName(QStringLiteral("hintLabel"));
    filterBar->addWidget(limitHint);
    logLayout->addLayout(filterBar);

    auto *splitter = new QSplitter(Qt::Vertical, logGroup);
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
    m_detailView->setMaximumHeight(170);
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
    m_listenStatus->setText(listening ? QStringLiteral("正在监听（%1）").arg(endpoint) : QStringLiteral("已停止监听"));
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
    const QString deviceId = m_deviceService->primaryDeviceId();
    if (deviceId.isEmpty() || !m_deviceService->hasDevice(deviceId)) {
        m_deviceName->setText(QStringLiteral("等待模拟器连接…"));
        m_deviceId->setText(QStringLiteral("--"));
        m_deviceRole->setText(QStringLiteral("--"));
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
    m_deviceName->setText(QStringLiteral("%1（%2）· %3%4")
                              .arg(state.deviceName, deviceId, deviceRoleDisplayName(state.role),
                                   state.clientAddress.isEmpty() ? QString() : QStringLiteral(" @ %1").arg(state.clientAddress)));
    m_deviceId->setText(deviceId);
    m_deviceRole->setText(deviceRoleDisplayName(state.role));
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
    m_lastError->setText(state.lastError.isEmpty() ? QStringLiteral("无") : state.lastError);
    m_stateSummary->setText(QStringLiteral("模式 %1 ｜ 补光灯 %2 ｜ 电机 %3 ｜ 阈值温度 %4~%5 ℃、湿度 %6~%7 %RH、光照 %8/%9 lx ｜ 模拟投喂器 %10")
                                .arg(state.mode == QStringLiteral("auto") ? QStringLiteral("自动") : QStringLiteral("手动"),
                                     state.lightOn ? QStringLiteral("开") : QStringLiteral("关"),
                                     state.motorOn ? QStringLiteral("开") : QStringLiteral("关"))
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
