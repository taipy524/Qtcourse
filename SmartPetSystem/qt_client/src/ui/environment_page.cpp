#include "environment_page.h"

#include "time_utils.h"
#include "trend_chart_widget.h"
#include "ui_helpers.h"
#include "value_card.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSplitter>
#include <QTableView>
#include <QTimer>
#include <QVBoxLayout>

namespace smartpet {

EnvironmentPage::EnvironmentPage(EnvironmentService *environmentService, DeviceService *deviceService, QWidget *parent)
    : QWidget(parent)
    , m_environmentService(environmentService)
    , m_deviceService(deviceService)
    , m_historyModel(new RecordTableModel(this))
{
    m_historyModel->setTable({QStringLiteral("接收时间"), QStringLiteral("温度(℃)"), QStringLiteral("湿度(%RH)"),
                              QStringLiteral("光照(lx)"), QStringLiteral("数据来源")}, {});
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(18, 16, 18, 16);
    root->setSpacing(12);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(QStringLiteral("环境数据监测"), this);
    title->setObjectName(QStringLiteral("pageTitle"));
    auto *subtitle = new QLabel(QStringLiteral("阶段一数据来自独立模拟器经 TCP 上报；离线或超时后不将旧值显示为实时数据。"), this);
    subtitle->setObjectName(QStringLiteral("pageSubtitle"));
    header->addWidget(title);
    header->addSpacing(16);
    header->addWidget(subtitle, 1);
    root->addLayout(header);

    auto *cards = new QHBoxLayout;
    cards->setSpacing(12);
    m_tempCard = new ValueCard(QStringLiteral("温度"), QStringLiteral("℃"), QStringLiteral("#dc2626"), this);
    m_humidityCard = new ValueCard(QStringLiteral("湿度"), QStringLiteral("%RH"), QStringLiteral("#2563eb"), this);
    m_lightCard = new ValueCard(QStringLiteral("光照强度"), QStringLiteral("lx"), QStringLiteral("#d97706"), this);
    cards->addWidget(m_tempCard, 1);
    cards->addWidget(m_humidityCard, 1);
    cards->addWidget(m_lightCard, 1);
    root->addLayout(cards);

    auto *statusRow = new QHBoxLayout;
    m_freshnessLabel = new QLabel(this);
    m_freshnessLabel->setObjectName(QStringLiteral("freshnessLabel"));
    m_sourceLabel = new QLabel(QStringLiteral("数据来源：--"), this);
    m_lastUpdateLabel = new QLabel(QStringLiteral("最近更新：--"), this);
    m_lastUpdateLabel->setObjectName(QStringLiteral("hintLabel"));
    statusRow->addWidget(m_freshnessLabel);
    statusRow->addSpacing(18);
    statusRow->addWidget(m_sourceLabel);
    statusRow->addSpacing(18);
    statusRow->addWidget(m_lastUpdateLabel);
    statusRow->addStretch();
    root->addLayout(statusRow);

    auto *queryBar = new QHBoxLayout;
    queryBar->addWidget(new QLabel(QStringLiteral("历史范围"), this));
    m_fromEdit = new QDateTimeEdit(this);
    m_fromEdit->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    m_fromEdit->setCalendarPopup(true);
    m_toEdit = new QDateTimeEdit(this);
    m_toEdit->setDisplayFormat(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    m_toEdit->setCalendarPopup(true);
    auto *hourButton = new QPushButton(QStringLiteral("近 1 小时"), this);
    auto *dayButton = new QPushButton(QStringLiteral("近 24 小时"), this);
    auto *queryButton = new QPushButton(QStringLiteral("查询历史"), this);
    queryButton->setObjectName(QStringLiteral("primaryButton"));
    m_followCheck = new QCheckBox(QStringLiteral("跟随实时刷新"), this);
    m_followCheck->setChecked(true);
    queryBar->addWidget(m_fromEdit);
    queryBar->addWidget(new QLabel(QStringLiteral("至"), this));
    queryBar->addWidget(m_toEdit);
    queryBar->addWidget(hourButton);
    queryBar->addWidget(dayButton);
    queryBar->addWidget(queryButton);
    queryBar->addWidget(m_followCheck);
    queryBar->addStretch();
    root->addLayout(queryBar);

    auto *summaryRow = new QHBoxLayout;
    m_summaryLabel = new QLabel(QStringLiteral("范围内暂无环境数据"), this);
    m_summaryLabel->setObjectName(QStringLiteral("hintLabel"));
    m_summaryLabel->setWordWrap(true);
    summaryRow->addWidget(m_summaryLabel, 1);
    summaryRow->addWidget(new QLabel(QStringLiteral("趋势指标"), this));
    m_metricCombo = new QComboBox(this);
    m_metricCombo->addItem(QStringLiteral("温度 (℃)"));
    m_metricCombo->addItem(QStringLiteral("湿度 (%RH)"));
    m_metricCombo->addItem(QStringLiteral("光照 (lx)"));
    m_metricCombo->setMinimumWidth(120);
    summaryRow->addWidget(m_metricCombo);
    root->addLayout(summaryRow);

    auto *splitter = new QSplitter(Qt::Horizontal, this);
    m_chart = new TrendChartWidget(splitter);
    m_historyTable = new QTableView(splitter);
    m_historyTable->setModel(m_historyModel);
    configureTableView(m_historyTable);
    m_historyTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_historyTable->horizontalHeader()->setSectionResizeMode(4, QHeaderView::Stretch);
    m_historyTable->setColumnWidth(0, 140);
    m_historyTable->setColumnWidth(1, 68);
    m_historyTable->setColumnWidth(2, 76);
    m_historyTable->setColumnWidth(3, 68);
    splitter->addWidget(m_chart);
    splitter->addWidget(m_historyTable);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({560, 560});
    root->addWidget(splitter, 1);

    // Default range: last hour up to now.
    const QDateTime now = QDateTime::currentDateTime();
    {
        const QSignalBlocker b1(m_fromEdit);
        const QSignalBlocker b2(m_toEdit);
        m_fromEdit->setDateTime(now.addSecs(-3600));
        m_toEdit->setDateTime(now);
    }

    connect(hourButton, &QPushButton::clicked, this, [this]() { setQuickRange(3600); });
    connect(dayButton, &QPushButton::clicked, this, [this]() { setQuickRange(24 * 3600); });
    connect(queryButton, &QPushButton::clicked, this, &EnvironmentPage::reloadHistory);
    connect(m_metricCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this]() {
        updateMetricChart(m_samples);
    });
    connect(m_fromEdit, &QDateTimeEdit::dateTimeChanged, this, &EnvironmentPage::onRangeEdited);
    connect(m_toEdit, &QDateTimeEdit::dateTimeChanged, this, &EnvironmentPage::onRangeEdited);

    connect(m_environmentService, &EnvironmentService::latestChanged, this, &EnvironmentPage::refreshLive);
    connect(m_environmentService, &EnvironmentService::freshnessChanged, this, &EnvironmentPage::refreshLive);
    connect(m_environmentService, &EnvironmentService::telemetryStored, this, [this](const QString &, const EnvSample &) {
        if (m_followCheck->isChecked())
            reloadHistory();
    });
    connect(m_deviceService, &DeviceService::primaryDeviceChanged, this, [this](const QString &) {
        refreshLive();
        reloadHistory();
    });
    connect(m_deviceService, &DeviceService::deviceStateChanged, this, [this](const QString &) { refreshLive(); });

    auto *timer = new QTimer(this);
    timer->setInterval(500);
    connect(timer, &QTimer::timeout, this, &EnvironmentPage::refreshLive);
    timer->start();

    refreshLive();
    reloadHistory();
}

void EnvironmentPage::setFreshnessText(const QString &text, const QString &color)
{
    m_freshnessLabel->setText(text);
    m_freshnessLabel->setStyleSheet(QStringLiteral("color: %1; font-weight: 600;").arg(color));
}

void EnvironmentPage::refreshLive()
{
    const QString deviceId = m_deviceService->primaryDeviceId();
    if (deviceId.isEmpty()) {
        m_tempCard->setUnavailable(QStringLiteral("等待模拟器/设备连接"));
        m_humidityCard->setUnavailable(QStringLiteral("暂无实时数据"));
        m_lightCard->setUnavailable(QStringLiteral("暂无实时数据"));
        setFreshnessText(QStringLiteral("● 未连接设备"), QStringLiteral("#b45309"));
        m_sourceLabel->setText(QStringLiteral("数据来源：--"));
        m_lastUpdateLabel->setText(QStringLiteral("最近更新：--"));
        return;
    }
    const DeviceService::DeviceState state = m_deviceService->state(deviceId);
    const bool online = m_deviceService->isOnline(deviceId);
    const bool hasLatest = m_environmentService->hasLatest(deviceId);
    const EnvSample latest = m_environmentService->latestSample(deviceId);
    const bool fresh = hasLatest && m_environmentService->isFresh(deviceId);
    const QString updated = hasLatest ? toLocalDisplay(latest.receivedAt) : QStringLiteral("--");

    if (fresh) {
        const QString sourceText = sourceDisplayName(latest.source);
        m_tempCard->setValue(latest.temperatureC, 1, QStringLiteral("实时 · %1").arg(sourceText));
        m_humidityCard->setValue(latest.humidityPct, 1, QStringLiteral("实时 · %1").arg(sourceText));
        m_lightCard->setValue(latest.lightLux, 0, QStringLiteral("实时 · %1").arg(sourceText));
        setFreshnessText(QStringLiteral("● 设备在线 · 数据实时"), QStringLiteral("#15803d"));
        m_sourceLabel->setText(QStringLiteral("数据来源：%1").arg(sourceText));
        m_lastUpdateLabel->setText(QStringLiteral("最近更新：%1（%2）").arg(updated, deviceId));
        return;
    }

    QString reason;
    if (!state.transportConnected && !online)
        reason = state.lastError.isEmpty() ? QStringLiteral("设备离线") : state.lastError;
    else if (!online)
        reason = state.lastError.isEmpty() ? QStringLiteral("设备离线") : state.lastError;
    else if (!hasLatest)
        reason = QStringLiteral("设备在线，等待首条遥测");
    else
        reason = QStringLiteral("数据过期：超过 %1 ms 未收到新遥测").arg(m_environmentService->staleTimeoutMs());

    m_tempCard->setUnavailable(QStringLiteral("%1；最后数据 %2").arg(reason, updated));
    m_humidityCard->setUnavailable(QStringLiteral("非实时数据，不将旧值作为实时值显示"));
    m_lightCard->setUnavailable(QStringLiteral("仍可在下方查询历史记录"));
    setFreshnessText(QStringLiteral("● %1").arg(online ? QStringLiteral("数据过期/等待") : QStringLiteral("设备离线")),
                     online ? QStringLiteral("#b45309") : QStringLiteral("#b91c1c"));
    m_sourceLabel->setText(hasLatest ? QStringLiteral("最近样本来源：%1").arg(sourceDisplayName(latest.source))
                                     : QStringLiteral("数据来源：--"));
    m_lastUpdateLabel->setText(QStringLiteral("最近更新：%1").arg(updated));
}

void EnvironmentPage::setQuickRange(int seconds)
{
    const QDateTime now = QDateTime::currentDateTime();
    {
        const QSignalBlocker b1(m_fromEdit);
        const QSignalBlocker b2(m_toEdit);
        m_fromEdit->setDateTime(now.addSecs(-seconds));
        m_toEdit->setDateTime(now);
    }
    m_followCheck->setChecked(true);
    reloadHistory();
}

void EnvironmentPage::onRangeEdited()
{
    if (m_updatingRange)
        return;
    m_followCheck->setChecked(false);
}

void EnvironmentPage::reloadHistory()
{
    QDateTime now = QDateTime::currentDateTime();
    if (m_followCheck->isChecked()) {
        const qint64 duration = qMax<qint64>(60, m_fromEdit->dateTime().secsTo(m_toEdit->dateTime()));
        m_updatingRange = true;
        {
            const QSignalBlocker b1(m_fromEdit);
            const QSignalBlocker b2(m_toEdit);
            m_fromEdit->setDateTime(now.addSecs(-duration));
            m_toEdit->setDateTime(now);
        }
        m_updatingRange = false;
    }
    const QDateTime from = m_fromEdit->dateTime().toUTC();
    const QDateTime to = m_toEdit->dateTime().toUTC();
    if (from > to) {
        showWarning(this, QStringLiteral("时间范围无效"), QStringLiteral("开始时间不能晚于结束时间"));
        return;
    }
    QString error;
    m_samples = m_environmentService->queryHistory(toUtcIso(from), toUtcIso(to), 3000, &error);
    if (!error.isEmpty()) {
        showWarning(this, QStringLiteral("查询失败"), error);
        return;
    }

    QVector<TableRow> rows;
    for (const EnvSample &sample : m_samples) {
        TableRow row;
        row.id = sample.id;
        row.cells << toLocalDisplay(sample.receivedAt)
                  << QString::number(sample.temperatureC, 'f', 1)
                  << QString::number(sample.humidityPct, 'f', 1)
                  << QString::number(sample.lightLux, 'f', 0)
                  << sourceDisplayName(sample.source);
        rows.append(row);
    }
    m_historyModel->setTable({QStringLiteral("接收时间"), QStringLiteral("温度(℃)"), QStringLiteral("湿度(%RH)"),
                              QStringLiteral("光照(lx)"), QStringLiteral("数据来源")}, rows);

    const EnvStats stats = m_environmentService->computeStats(m_samples);
    if (stats.count == 0) {
        m_summaryLabel->setText(QStringLiteral("所选范围内暂无环境数据（最新记录最多显示 3000 条）"));
    } else {
        m_summaryLabel->setText(
            QStringLiteral("范围内 %1 条（最新优先）｜温度 %2 ~ %3 ℃（均 %4）｜湿度 %5 ~ %6 %RH（均 %7）｜光照 %8 ~ %9 lx（均 %10）")
                .arg(stats.count)
                .arg(stats.minTemp, 0, 'f', 1).arg(stats.maxTemp, 0, 'f', 1).arg(stats.avgTemp, 0, 'f', 1)
                .arg(stats.minHumidity, 0, 'f', 1).arg(stats.maxHumidity, 0, 'f', 1).arg(stats.avgHumidity, 0, 'f', 1)
                .arg(stats.minLight, 0, 'f', 0).arg(stats.maxLight, 0, 'f', 0).arg(stats.avgLight, 0, 'f', 0));
    }
    updateMetricChart(m_samples);
}

void EnvironmentPage::updateMetricChart(const QVector<EnvSample> &samples)
{
    QVector<TrendPoint> points;
    points.reserve(samples.size());
    for (int i = samples.size() - 1; i >= 0; --i) {
        const EnvSample &sample = samples.at(i);
        QDateTime dt;
        parseIsoTimestamp(sample.receivedAt, &dt);
        TrendPoint point;
        point.timestampMs = static_cast<double>(dt.toMSecsSinceEpoch());
        const int metric = m_metricCombo->currentIndex();
        if (metric == 0) {
            point.value = sample.temperatureC;
        } else if (metric == 1) {
            point.value = sample.humidityPct;
        } else {
            point.value = sample.lightLux;
        }
        points.append(point);
    }
    if (m_metricCombo->currentIndex() == 0)
        m_chart->setSeries(points, QStringLiteral("温度趋势"), QStringLiteral("℃"), QColor(QStringLiteral("#dc2626")));
    else if (m_metricCombo->currentIndex() == 1)
        m_chart->setSeries(points, QStringLiteral("湿度趋势"), QStringLiteral("%RH"), QColor(QStringLiteral("#2563eb")));
    else
        m_chart->setSeries(points, QStringLiteral("光照趋势"), QStringLiteral("lx"), QColor(QStringLiteral("#d97706")));
}

} // namespace smartpet
