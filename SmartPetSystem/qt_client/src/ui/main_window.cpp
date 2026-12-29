#include "main_window.h"

#include "alarm_page.h"
#include "control_page.h"
#include "device_page.h"
#include "environment_page.h"
#include "feeding_page.h"
#include "gps_page.h"
#include "pet_page.h"
#include "time_utils.h"

#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QScreen>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>
#include <QVBoxLayout>

namespace smartpet {

MainWindow::MainWindow(AppContext *context, int startPage, int startSubTab, QWidget *parent)
    : QMainWindow(parent)
    , m_context(context)
{
    setWindowTitle(QStringLiteral("智能宠物喂养与环境监测系统"));
    const QRect available = QGuiApplication::primaryScreen()
        ? QGuiApplication::primaryScreen()->availableGeometry() : QRect(0, 0, 1360, 860);
    resize(qMin(1360, qMax(1000, available.width() - 20)), qMin(860, qMax(640, available.height() - 40)));
    setMinimumSize(1000, 640);

    auto *central = new QWidget(this);
    auto *root = new QHBoxLayout(central);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    auto *sidebar = new QFrame(central);
    sidebar->setObjectName(QStringLiteral("sidebar"));
    sidebar->setFixedWidth(224);
    auto *sidebarLayout = new QVBoxLayout(sidebar);
    sidebarLayout->setContentsMargins(12, 18, 12, 12);
    sidebarLayout->setSpacing(10);

    auto *brand = new QLabel(QStringLiteral("SmartPet"), sidebar);
    brand->setObjectName(QStringLiteral("brandTitle"));
    auto *brandSub = new QLabel(QStringLiteral("智能宠物照护系统\n阶段一 · 无硬件模拟模式"), sidebar);
    brandSub->setObjectName(QStringLiteral("brandSubtitle"));
    sidebarLayout->addWidget(brand);
    sidebarLayout->addWidget(brandSub);
    sidebarLayout->addSpacing(12);

    m_nav = new QListWidget(sidebar);
    m_nav->setObjectName(QStringLiteral("navList"));
    m_nav->addItem(QStringLiteral("宠物档案"));
    m_nav->addItem(QStringLiteral("环境监测"));
    m_nav->addItem(QStringLiteral("环境调节"));
    m_nav->addItem(QStringLiteral("智能喂养"));
    m_nav->addItem(QStringLiteral("设备管理"));
    m_nav->addItem(QStringLiteral("报警记录"));
    m_nav->addItem(QStringLiteral("宠物定位"));
    m_nav->setSpacing(5);
    sidebarLayout->addWidget(m_nav, 1);

    auto *sideNote = new QLabel(QStringLiteral("数据来源标识\nsimulation：模拟器数据\nhardware：预留真实硬件数据"), sidebar);
    sideNote->setObjectName(QStringLiteral("sideNote"));
    sideNote->setWordWrap(true);
    sidebarLayout->addWidget(sideNote);

    auto *right = new QWidget(central);
    auto *rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(0);

    auto *topBar = new QFrame(right);
    topBar->setObjectName(QStringLiteral("topBar"));
    auto *topLayout = new QHBoxLayout(topBar);
    topLayout->setContentsMargins(16, 10, 16, 10);
    topLayout->setSpacing(12);
    m_deviceBadge = new QLabel(topBar);
    m_deviceBadge->setObjectName(QStringLiteral("topBadge"));
    m_envSummary = new QLabel(topBar);
    m_envSummary->setObjectName(QStringLiteral("topInfo"));
    m_stockSummary = new QLabel(topBar);
    m_stockSummary->setObjectName(QStringLiteral("topInfo"));
    m_alarmBadge = new QLabel(topBar);
    m_alarmBadge->setObjectName(QStringLiteral("alarmBadge"));
    topLayout->addWidget(m_deviceBadge);
    topLayout->addWidget(m_envSummary);
    topLayout->addWidget(m_stockSummary);
    topLayout->addStretch();
    topLayout->addWidget(m_alarmBadge);
    rightLayout->addWidget(topBar);

    m_stack = new QStackedWidget(right);
    m_stack->addWidget(new PetPage(context->petService(), m_stack));
    m_stack->addWidget(new EnvironmentPage(context->environmentService(), context->deviceService(), m_stack));
    m_stack->addWidget(new ControlPage(context->controlService(), context->deviceService(), m_stack));
    auto *feedingPage = new FeedingPage(context->feedingService(), context->petService(), context->deviceService(), m_stack);
    if (startPage == 3)
        feedingPage->setCurrentTab(startSubTab);
    m_stack->addWidget(feedingPage);
    m_stack->addWidget(new DevicePage(context->deviceService(), context->options().listenHost,
                                      context->options().listenPort, m_stack));
    m_stack->addWidget(new AlarmPage(context->alarmService(), m_stack));
    m_stack->addWidget(new GpsPage(context->gpsService(), context->deviceService(), m_stack));
    rightLayout->addWidget(m_stack, 1);

    root->addWidget(sidebar);
    root->addWidget(right, 1);
    setCentralWidget(central);

    statusBar()->showMessage(QStringLiteral("SQLite 数据库：%1    |    阶段一模拟数据来源：simulation（非真实传感器测量）")
                                 .arg(context->databasePath()));

    connect(m_nav, &QListWidget::currentRowChanged, m_stack, &QStackedWidget::setCurrentIndex);
    m_nav->setCurrentRow(qBound(0, startPage, 6));

    connect(context->deviceService(), &DeviceService::deviceStateChanged, this, [this](const QString &) { updateHeader(); });
    connect(context->deviceService(), &DeviceService::primaryDeviceChanged, this, [this](const QString &) { updateHeader(); });
    connect(context->environmentService(), &EnvironmentService::latestChanged, this, [this](const QString &) { updateHeader(); });
    connect(context->environmentService(), &EnvironmentService::freshnessChanged, this, &MainWindow::updateHeader);
    connect(context->feedingService(), &FeedingService::feederStateChanged, this, &MainWindow::updateHeader);
    connect(context->alarmService(), &AlarmService::alarmsChanged, this, &MainWindow::updateHeader);

    auto *timer = new QTimer(this);
    timer->setInterval(1000);
    connect(timer, &QTimer::timeout, this, &MainWindow::updateHeader);
    timer->start();

    updateHeader();
}

void MainWindow::updateHeader()
{
    DeviceService *devices = m_context->deviceService();
    const QString deviceId = devices->primaryDeviceId();
    const bool hasDevice = !deviceId.isEmpty() && devices->hasDevice(deviceId);
    const bool online = hasDevice && devices->isOnline(deviceId);
    if (!hasDevice) {
        m_deviceBadge->setText(QStringLiteral("● 未连接设备"));
        m_deviceBadge->setStyleSheet(QStringLiteral("color: #fbbf24;"));
    } else if (online) {
        m_deviceBadge->setText(QStringLiteral("● %1 在线").arg(deviceId));
        m_deviceBadge->setStyleSheet(QStringLiteral("color: #86efac;"));
    } else {
        m_deviceBadge->setText(QStringLiteral("● %1 离线").arg(deviceId));
        m_deviceBadge->setStyleSheet(QStringLiteral("color: #fca5a5;"));
    }

    EnvironmentService *env = m_context->environmentService();
    if (hasDevice && env->hasLatest(deviceId) && env->isFresh(deviceId)) {
        const EnvSample s = env->latestSample(deviceId);
        const QString shortSource = s.source == QStringLiteral("simulation") ? QStringLiteral("模拟")
            : (s.source == QStringLiteral("hardware") ? QStringLiteral("硬件") : s.source);
        m_envSummary->setText(QStringLiteral("%1℃ · %2%RH · %3lx · %4")
                                  .arg(s.temperatureC, 0, 'f', 1).arg(s.humidityPct, 0, 'f', 1)
                                  .arg(s.lightLux, 0, 'f', 0).arg(shortSource));
    } else {
        m_envSummary->setText(QStringLiteral("环境实时：--（%1）").arg(hasDevice ? QStringLiteral("离线/过期") : QStringLiteral("无设备")));
    }

    const QString feederId = m_context->feedingService()->feederDeviceId();
    const bool hasFeederDevice = !feederId.isEmpty() && devices->hasDevice(feederId);
    const DeviceService::DeviceState feederState = hasFeederDevice ? devices->state(feederId)
                                                                   : DeviceService::DeviceState();
    if (hasFeederDevice && feederState.hasFeeder) {
        const bool feederOnline = devices->isOnline(feederId);
        m_stockSummary->setText(feederOnline
                                    ? QStringLiteral("储粮 %1 / %2 g").arg(feederState.feederStockG, 0, 'f', 1)
                                          .arg(feederState.feederCapacityG, 0, 'f', 1)
                                    : QStringLiteral("储粮 离线 · 最后 %1 / %2 g").arg(feederState.feederStockG, 0, 'f', 1)
                                          .arg(feederState.feederCapacityG, 0, 'f', 1));
    } else {
        m_stockSummary->setText(QStringLiteral("储粮：--"));
    }

    AlarmFilter filter;
    filter.limit = 5000;
    const QVector<AlarmRecord> alarms = m_context->alarmService()->list(filter);
    int unhandled = 0;
    for (const AlarmRecord &alarm : alarms) {
        if (alarm.processStatus == QStringLiteral("unhandled"))
            ++unhandled;
    }
    const int active = m_context->alarmService()->activeCount();
    m_alarmBadge->setText(QStringLiteral("异常持续 %1 · 未处理 %2").arg(active).arg(unhandled));
    m_alarmBadge->setStyleSheet(QStringLiteral("color: %1;")
                                    .arg((active > 0 || unhandled > 0) ? QStringLiteral("#fecaca") : QStringLiteral("#cbd5e1")));
}

} // namespace smartpet
