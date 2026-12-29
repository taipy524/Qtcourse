#include "gps_page.h"

#include "device_service.h"
#include "gps_service.h"
#include "record_table_model.h"
#include "time_utils.h"
#include "ui_helpers.h"
#include "webview2_map_widget.h"

#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QDateTimeEdit>
#include <QDir>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableView>
#include <QTimer>
#include <QVBoxLayout>

#include <cmath>

namespace smartpet {

namespace {

QString formatLat(const double value)
{
    return QString::number(qAbs(value), 'f', 6) + QStringLiteral("°")
        + (value >= 0.0 ? QStringLiteral("N") : QStringLiteral("S"));
}

QString formatLon(const double value)
{
    return QString::number(qAbs(value), 'f', 6) + QStringLiteral("°")
        + (value >= 0.0 ? QStringLiteral("E") : QStringLiteral("W"));
}

QString formatLatLon(const double latitude, const double longitude)
{
    return QStringLiteral("%1, %2").arg(formatLat(latitude), formatLon(longitude));
}

} // namespace

GpsPage::GpsPage(GpsService *gpsService, DeviceService *deviceService, QWidget *parent)
    : QWidget(parent)
    , m_gpsService(gpsService)
    , m_deviceService(deviceService)
    , m_historyModel(new RecordTableModel(this))
    , m_historyRefreshTimer(new QTimer(this))
{
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(18, 16, 18, 16);
    root->setSpacing(10);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(QStringLiteral("宠物定位"), this);
    title->setObjectName(QStringLiteral("pageTitle"));
    auto *deviceLabel = new QLabel(QStringLiteral("GPS 设备"), this);
    m_deviceCombo = new QComboBox(this);
    m_deviceCombo->setMinimumWidth(230);
    header->addWidget(title);
    header->addStretch(1);
    header->addWidget(deviceLabel);
    header->addWidget(m_deviceCombo);
    root->addLayout(header);

    auto *statusRow = new QHBoxLayout;
    statusRow->setSpacing(18);
    m_deviceStateLabel = new QLabel(QStringLiteral("● 未连接 GPS 设备"), this);
    m_deviceStateLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #b45309;"));
    m_fixStateLabel = new QLabel(QStringLiteral("定位：--"), this);
    m_fixStateLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #64748b;"));
    statusRow->addWidget(m_deviceStateLabel);
    statusRow->addWidget(m_fixStateLabel);
    statusRow->addStretch();
    root->addLayout(statusRow);

    auto *coordRow = new QHBoxLayout;
    coordRow->setSpacing(18);
    m_currentCoordLabel = new QLabel(QStringLiteral("当前经度：--    当前纬度：--"), this);
    m_currentCoordLabel->setStyleSheet(QStringLiteral("font-size: 15px; font-weight: 700; color: #0f172a;"));
    coordRow->addWidget(m_currentCoordLabel);
    coordRow->addStretch();
    root->addLayout(coordRow);

    auto *actionRow = new QHBoxLayout;
    actionRow->setSpacing(8);
    m_goCurrentButton = new QPushButton(QStringLiteral("定位到当前点"), this);
    m_fitTrackButton = new QPushButton(QStringLiteral("适应轨迹范围"), this);
    actionRow->addWidget(m_goCurrentButton);
    actionRow->addWidget(m_fitTrackButton);
    actionRow->addStretch();
    root->addLayout(actionRow);

    m_messageLabel = new QLabel(this);
    m_messageLabel->setObjectName(QStringLiteral("feedbackLabel"));
    m_messageLabel->setWordWrap(true);
    m_messageLabel->hide();
    root->addWidget(m_messageLabel);

    auto *splitter = new QSplitter(Qt::Vertical, this);
    m_mapStack = new QStackedWidget(splitter);
    m_mapStack->setMinimumHeight(240);
    m_map = new WebView2MapWidget(m_mapStack);
    m_mapErrorPanel = new QWidget(m_mapStack);
    m_mapErrorPanel->setObjectName(QStringLiteral("gpsMapErrorPanel"));
    auto *errorLayout = new QVBoxLayout(m_mapErrorPanel);
    errorLayout->setContentsMargins(24, 24, 24, 24);
    errorLayout->setSpacing(12);
    errorLayout->addStretch();
    m_mapErrorLabel = new QLabel(m_mapErrorPanel);
    m_mapErrorLabel->setObjectName(QStringLiteral("gpsMapError"));
    m_mapErrorLabel->setWordWrap(true);
    m_mapErrorLabel->setAlignment(Qt::AlignCenter);
    m_mapRetryButton = new QPushButton(QStringLiteral("重试地图"), m_mapErrorPanel);
    m_mapRetryButton->setObjectName(QStringLiteral("primaryButton"));
    auto *retryRow = new QHBoxLayout;
    retryRow->addStretch();
    retryRow->addWidget(m_mapRetryButton);
    retryRow->addStretch();
    errorLayout->addWidget(m_mapErrorLabel);
    errorLayout->addLayout(retryRow);
    errorLayout->addStretch();
    m_mapStack->addWidget(m_map);
    m_mapStack->addWidget(m_mapErrorPanel);
    m_mapStack->setCurrentWidget(m_map);

    auto *historyPanel = new QWidget(splitter);
    auto *historyLayout = new QVBoxLayout(historyPanel);
    historyLayout->setContentsMargins(0, 6, 0, 0);
    historyLayout->setSpacing(8);

    auto *queryBar = new QHBoxLayout;
    queryBar->setSpacing(6);
    queryBar->addWidget(new QLabel(QStringLiteral("历史范围"), historyPanel));
    m_fromEdit = new QDateTimeEdit(historyPanel);
    m_fromEdit->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    m_fromEdit->setCalendarPopup(true);
    m_toEdit = new QDateTimeEdit(historyPanel);
    m_toEdit->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    m_toEdit->setCalendarPopup(true);
    auto *hourButton = new QPushButton(QStringLiteral("近 1 小时"), historyPanel);
    auto *dayButton = new QPushButton(QStringLiteral("近 24 小时"), historyPanel);
    auto *queryButton = new QPushButton(QStringLiteral("查询历史"), historyPanel);
    queryButton->setObjectName(QStringLiteral("primaryButton"));
    m_followCheck = new QCheckBox(QStringLiteral("跟随实时刷新"), historyPanel);
    m_followCheck->setChecked(true);
    queryBar->addWidget(m_fromEdit);
    queryBar->addWidget(new QLabel(QStringLiteral("至"), historyPanel));
    queryBar->addWidget(m_toEdit);
    queryBar->addWidget(hourButton);
    queryBar->addWidget(dayButton);
    queryBar->addWidget(queryButton);
    queryBar->addWidget(m_followCheck);
    queryBar->addStretch();
    historyLayout->addLayout(queryBar);

    m_historyModel->setTable({QStringLiteral("接收时间"), QStringLiteral("经度"), QStringLiteral("纬度"),
                              QStringLiteral("状态/来源"), QStringLiteral("设备")}, {});
    m_historyTable = new QTableView(historyPanel);
    m_historyTable->setModel(m_historyModel);
    configureTableView(m_historyTable);
    m_historyTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_historyTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    m_historyTable->setColumnWidth(0, 150);
    m_historyTable->setColumnWidth(1, 110);
    m_historyTable->setColumnWidth(2, 110);
    m_historyTable->setColumnWidth(3, 150);
    historyLayout->addWidget(m_historyTable, 1);

    m_trackSummaryLabel = new QLabel(QStringLiteral("尚未加载 GPS 历史轨迹"), historyPanel);
    m_trackSummaryLabel->setObjectName(QStringLiteral("hintLabel"));
    m_trackSummaryLabel->setWordWrap(true);
    historyLayout->addWidget(m_trackSummaryLabel);

    splitter->addWidget(m_mapStack);
    splitter->addWidget(historyPanel);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    splitter->setSizes({320, 220});
    root->addWidget(splitter, 1);

    const QDateTime now = QDateTime::currentDateTime();
    {
        const QSignalBlocker b1(m_fromEdit);
        const QSignalBlocker b2(m_toEdit);
        m_fromEdit->setDateTime(now.addSecs(-3600));
        m_toEdit->setDateTime(now);
    }

    m_historyRefreshTimer->setSingleShot(true);
    m_historyRefreshTimer->setInterval(450);
    connect(m_historyRefreshTimer, &QTimer::timeout, this, &GpsPage::reloadHistory);

    connect(hourButton, &QPushButton::clicked, this, [this]() { setQuickRange(3600); });
    connect(dayButton, &QPushButton::clicked, this, [this]() { setQuickRange(24 * 3600); });
    connect(queryButton, &QPushButton::clicked, this, &GpsPage::reloadHistory);
    connect(m_followCheck, &QCheckBox::toggled, this, [this](bool checked) {
        if (checked)
            reloadHistory();
    });
    connect(m_fromEdit, &QDateTimeEdit::dateTimeChanged, this, &GpsPage::onRangeEdited);
    connect(m_toEdit, &QDateTimeEdit::dateTimeChanged, this, &GpsPage::onRangeEdited);

    connect(m_goCurrentButton, &QPushButton::clicked, this, [this]() {
        if (m_mapReady) {
            QJsonObject message;
            message.insert(QStringLiteral("type"), QStringLiteral("goCurrent"));
            m_map->postJson(message);
        }
    });
    connect(m_fitTrackButton, &QPushButton::clicked, this, [this]() {
        if (m_mapReady) {
            QJsonObject message;
            message.insert(QStringLiteral("type"), QStringLiteral("fitTrack"));
            m_map->postJson(message);
        }
    });

    connect(m_map, &WebView2MapWidget::webMessageReceived, this, &GpsPage::onMapMessage);
    connect(m_map, &WebView2MapWidget::webViewFailed, this, &GpsPage::onMapFailed);
    connect(m_mapRetryButton, &QPushButton::clicked, this, &GpsPage::onMapRetryClicked);

    connect(m_deviceCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &GpsPage::onDeviceComboChanged);
    connect(m_gpsService, &GpsService::currentDeviceChanged, this, &GpsPage::onCurrentDeviceChanged);
    connect(m_gpsService, &GpsService::gpsStateChanged, this, &GpsPage::onGpsStateChanged);
    connect(m_gpsService, &GpsService::gpsHistoryChanged, this, &GpsPage::onGpsHistoryChanged);
    connect(m_gpsService, &GpsService::gpsErrorOccurred, this, &GpsPage::onGpsError);
    connect(m_deviceService, &DeviceService::devicesChanged, this, &GpsPage::refreshDeviceCombo);

    refreshDeviceCombo();
    refreshCurrentState();
    reloadHistory();
}

GpsPage::~GpsPage()
{
    if (m_map)
        m_map->shutdown();
}

void GpsPage::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    scheduleMapInitialize();
}

QString GpsPage::currentDeviceId() const
{
    return m_gpsService ? m_gpsService->currentDeviceId() : QString();
}

void GpsPage::scheduleMapInitialize()
{
    if (!m_map || !isVisible())
        return;
    if (m_map->isReady() || m_map->isInitializing() || m_mapInitPending)
        return;
    if (m_mapStack->currentWidget() != m_map)
        return;
    m_mapInitPending = true;
    QTimer::singleShot(150, this, [this]() {
        m_mapInitPending = false;
        if (!isVisible() || !m_map || m_mapStack->currentWidget() != m_map)
            return;
        if (m_map->isReady() || m_map->isInitializing())
            return;
        const QString resourceDir = QDir(QCoreApplication::applicationDirPath())
                                        .filePath(QStringLiteral("resources/gps"));
        m_map->initialize(resourceDir);
    });
}

void GpsPage::refreshDeviceCombo()
{
    if (!m_gpsService || !m_deviceCombo)
        return;
    const QStringList ids = m_gpsService->deviceIds();
    const QString current = m_gpsService->currentDeviceId();
    const QString signature = ids.join(QLatin1Char('|')) + QStringLiteral("::") + current;
    if (signature == m_comboSignature)
        return;
    m_comboSignature = signature;
    m_updatingCombo = true;
    {
        const QSignalBlocker blocker(m_deviceCombo);
        m_deviceCombo->clear();
        if (ids.isEmpty()) {
            m_deviceCombo->addItem(QStringLiteral("未发现 GPS 设备"), QString());
        } else {
            for (const QString &id : ids) {
                const GpsDeviceState st = m_gpsService->state(id);
                const QString name = st.deviceName.isEmpty() ? id : st.deviceName;
                m_deviceCombo->addItem(QStringLiteral("%1 (%2)").arg(name, id), id);
            }
            const int index = m_deviceCombo->findData(current);
            m_deviceCombo->setCurrentIndex(index >= 0 ? index : 0);
        }
    }
    m_updatingCombo = false;
}

void GpsPage::onDeviceComboChanged(int index)
{
    if (m_updatingCombo || !m_gpsService || index < 0)
        return;
    const QString id = m_deviceCombo->itemData(index).toString();
    if (!id.isEmpty())
        m_gpsService->setCurrentDeviceId(id);
}

void GpsPage::onCurrentDeviceChanged(const QString &deviceId)
{
    Q_UNUSED(deviceId);
    refreshDeviceCombo();
    refreshCurrentState();
    reloadHistory();
    pushMapFullState();
}

void GpsPage::onGpsStateChanged(const QString &deviceId)
{
    const QString current = currentDeviceId();
    if (current.isEmpty())
        return;
    if (!deviceId.isEmpty() && deviceId != current)
        return;
    refreshCurrentState();
    pushMapUpdate();
}

void GpsPage::onGpsHistoryChanged(const QString &deviceId)
{
    if (!m_followCheck->isChecked())
        return;
    const QString current = currentDeviceId();
    if (current.isEmpty() || (!deviceId.isEmpty() && deviceId != current))
        return;
    if (!m_historyRefreshTimer->isActive())
        m_historyRefreshTimer->start();
}

void GpsPage::onGpsError(const QString &deviceId, const QString &error)
{
    if (!deviceId.isEmpty() && deviceId != currentDeviceId())
        return;
    m_messageLabel->setText(QStringLiteral("GPS 错误：%1").arg(error));
    m_messageLabel->show();
}

void GpsPage::refreshCurrentState()
{
    const QString deviceId = currentDeviceId();
    const bool hasDevice = !deviceId.isEmpty() && m_gpsService && m_gpsService->hasDevice(deviceId);
    if (!hasDevice) {
        m_deviceStateLabel->setText(QStringLiteral("● 未连接 GPS 设备"));
        m_deviceStateLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #b45309;"));
        m_fixStateLabel->setText(QStringLiteral("定位：--"));
        m_fixStateLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #64748b;"));
        m_currentCoordLabel->setText(QStringLiteral("当前经度：--    当前纬度：--"));
        m_messageLabel->hide();
        updateMapButtons();
        return;
    }

    const GpsDeviceState st = m_gpsService->state(deviceId);
    if (st.online) {
        m_deviceStateLabel->setText(QStringLiteral("● GPS 设备在线"));
        m_deviceStateLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #15803d;"));
    } else if (st.transportConnected) {
        m_deviceStateLabel->setText(QStringLiteral("● 设备离线（心跳超时）"));
        m_deviceStateLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #b91c1c;"));
    } else {
        m_deviceStateLabel->setText(QStringLiteral("● 设备离线"));
        m_deviceStateLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #b91c1c;"));
    }

    if (!st.online) {
        m_fixStateLabel->setText(QStringLiteral("定位：设备离线（保留历史有效位置）"));
        m_fixStateLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #b91c1c;"));
    } else if (st.valid && st.fixStatus == QStringLiteral("fixed")) {
        m_fixStateLabel->setText(QStringLiteral("定位：已定位 · 当前坐标有效"));
        m_fixStateLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #15803d;"));
    } else if (st.fixStatus == QStringLiteral("unavailable")) {
        m_fixStateLabel->setText(QStringLiteral("定位：定位不可用 · 当前无有效坐标"));
        m_fixStateLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #b91c1c;"));
    } else {
        m_fixStateLabel->setText(QStringLiteral("定位：%1 · 当前无有效坐标").arg(gpsStatusDisplayName(st.fixStatus)));
        m_fixStateLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #b45309;"));
    }

    if (st.online && st.valid && std::isfinite(st.latitude) && std::isfinite(st.longitude)) {
        m_currentCoordLabel->setText(QStringLiteral("当前经度：%1    当前纬度：%2")
                                         .arg(formatLon(st.longitude), formatLat(st.latitude)));
    } else {
        m_currentCoordLabel->setText(QStringLiteral("当前经度：--    当前纬度：--%1")
                                         .arg(st.online ? QStringLiteral("（无有效定位）") : QStringLiteral("（设备离线，不显示旧坐标）")));
    }

    if (!st.lastError.isEmpty()) {
        m_messageLabel->setText(QStringLiteral("提示：%1").arg(st.lastError));
        m_messageLabel->show();
    } else {
        m_messageLabel->hide();
    }
    updateMapButtons();
}

void GpsPage::updateMapButtons()
{
    const QString deviceId = currentDeviceId();
    const bool hasDevice = !deviceId.isEmpty() && m_gpsService && m_gpsService->hasDevice(deviceId);
    bool canGo = false;
    bool canFit = !m_samples.isEmpty();
    if (hasDevice) {
        const GpsDeviceState st = m_gpsService->state(deviceId);
        canGo = (st.online && st.valid) || st.hasLastValid;
        canFit = canFit || st.hasLastValid || (st.online && st.valid);
    }
    m_goCurrentButton->setEnabled(m_mapReady && canGo);
    m_fitTrackButton->setEnabled(m_mapReady && canFit);
}

void GpsPage::setQuickRange(int seconds)
{
    const QDateTime now = QDateTime::currentDateTime();
    m_updatingRange = true;
    {
        const QSignalBlocker b1(m_fromEdit);
        const QSignalBlocker b2(m_toEdit);
        m_fromEdit->setDateTime(now.addSecs(-seconds));
        m_toEdit->setDateTime(now);
    }
    m_updatingRange = false;
    {
        const QSignalBlocker blocker(m_followCheck);
        m_followCheck->setChecked(true);
    }
    reloadHistory();
}

void GpsPage::onRangeEdited()
{
    if (m_updatingRange)
        return;
    const QSignalBlocker blocker(m_followCheck);
    m_followCheck->setChecked(false);
}

void GpsPage::reloadHistory()
{
    const QString deviceId = currentDeviceId();
    if (deviceId.isEmpty() || !m_gpsService || !m_gpsService->hasDevice(deviceId)) {
        m_samples.clear();
        m_historyModel->clear();
        m_trackSummaryLabel->setText(QStringLiteral("尚未连接 GPS 设备，暂无有效历史轨迹"));
        updateMapButtons();
        if (m_mapReady) {
            QJsonObject trackMessage = m_gpsService->mapTrackMessage(QString(), QVector<GpsSample>());
            m_map->postJson(trackMessage);
        }
        return;
    }

    if (m_followCheck->isChecked()) {
        const qint64 duration = qMax<qint64>(60, m_fromEdit->dateTime().secsTo(m_toEdit->dateTime()));
        const QDateTime now = QDateTime::currentDateTime();
        m_updatingRange = true;
        {
            const QSignalBlocker b1(m_fromEdit);
            const QSignalBlocker b2(m_toEdit);
            m_fromEdit->setDateTime(now.addSecs(-duration));
            m_toEdit->setDateTime(now);
        }
        m_updatingRange = false;
    }

    const QDateTime fromLocal = m_fromEdit->dateTime();
    const QDateTime toLocal = m_toEdit->dateTime();
    if (fromLocal > toLocal) {
        showWarning(this, QStringLiteral("时间范围无效"), QStringLiteral("开始时间不能晚于结束时间"));
        return;
    }

    QString error;
    m_samples = m_gpsService->history(deviceId, toUtcIso(fromLocal.toUTC()), toUtcIso(toLocal.toUTC()), 5000, &error);
    if (!error.isEmpty()) {
        m_trackSummaryLabel->setText(QStringLiteral("历史查询失败：%1").arg(error));
        showWarning(this, QStringLiteral("查询失败"), error);
        return;
    }

    QVector<TableRow> rows;
    rows.reserve(m_samples.size());
    const QString sourceDefault = sourceDisplayName(m_gpsService->state(deviceId).source);
    for (int i = m_samples.size() - 1; i >= 0; --i) {
        const GpsSample &sample = m_samples.at(i);
        TableRow row;
        row.id = sample.id;
        row.cells << toLocalDisplay(sample.receivedAt)
                  << formatLon(sample.longitude)
                  << formatLat(sample.latitude)
                  << QStringLiteral("已定位 / %1").arg(sourceDisplayName(sample.source.isEmpty() ? sourceDefault : sample.source))
                  << sample.deviceId;
        rows.append(row);
    }
    m_historyModel->setTable({QStringLiteral("接收时间"), QStringLiteral("经度"), QStringLiteral("纬度"),
                              QStringLiteral("状态/来源"), QStringLiteral("设备")}, rows);
    updateTrackSummary();
    updateMapButtons();

    if (m_mapReady) {
        QJsonObject trackMessage = m_gpsService->mapTrackMessage(deviceId, m_samples);
        trackMessage.insert(QStringLiteral("fit"), false);
        m_map->postJson(trackMessage);
    }
}

void GpsPage::updateTrackSummary()
{
    if (m_samples.isEmpty()) {
        m_trackSummaryLabel->setText(QStringLiteral("所选范围内暂无有效 GPS 定位记录（仅 valid=true 点入库；最新优先显示，最多 5000 条）"));
        return;
    }
    const QString fromTime = toLocalDisplay(m_samples.first().receivedAt);
    const QString toTime = toLocalDisplay(m_samples.last().receivedAt);
    m_trackSummaryLabel->setText(QStringLiteral("有效轨迹点 %1 个（时间升序存储，表格最新优先）｜范围 %2 至 %3｜最新点 %4")
                                     .arg(m_samples.size())
                                     .arg(fromTime, toTime,
                                          formatLatLon(m_samples.last().latitude, m_samples.last().longitude)));
}

void GpsPage::pushMapFullState()
{
    if (!m_mapReady || !m_map || !m_gpsService)
        return;
    const QString deviceId = currentDeviceId();
    const QVector<GpsSample> track = m_samples;
    m_map->postJson(m_gpsService->mapStateMessage(deviceId, track));
}

void GpsPage::pushMapUpdate()
{
    if (!m_mapReady || !m_map || !m_gpsService)
        return;
    m_map->postJson(m_gpsService->mapUpdateMessage(currentDeviceId()));
}

void GpsPage::onMapMessage(const QJsonObject &message)
{
    if (message.value(QStringLiteral("type")).toString() != QStringLiteral("mapReady"))
        return;
    m_mapReady = true;
    pushMapFullState();
    updateMapButtons();
}

void GpsPage::onMapFailed(const QString &error)
{
    m_mapReady = false;
    m_mapInitPending = false;
    m_mapErrorLabel->setText(QStringLiteral("地图暂不可用：%1\n\nGPS 在线状态、当前坐标和历史记录表仍可正常使用。\n"
                                            "请确认已安装 Microsoft Edge WebView2 Runtime，且 WebView2Loader.dll 与本地地图资源位于程序目录。")
                                 .arg(error));
    m_mapStack->setCurrentWidget(m_mapErrorPanel);
    updateMapButtons();
}

void GpsPage::onMapRetryClicked()
{
    if (!m_map || !m_mapStack)
        return;
    m_mapReady = false;
    m_mapInitPending = false;
    m_mapStack->setCurrentWidget(m_map);
    scheduleMapInitialize();
}

} // namespace smartpet
