#include "feeding_page.h"

#include "time_utils.h"
#include "ui_helpers.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFrame>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QTabWidget>
#include <QTableView>
#include <QTimeEdit>
#include <QVBoxLayout>

namespace smartpet {

class PlanDialog : public QDialog
{
public:
    PlanDialog(FeedingService *feedingService, const QVector<Pet> &pets, const FeedingPlan *existing, QWidget *parent)
        : QDialog(parent)
        , m_service(feedingService)
    {
        setWindowTitle(existing ? QStringLiteral("编辑喂养计划") : QStringLiteral("新增喂养计划"));
        setModal(true);
        setMinimumWidth(420);
        if (existing)
            m_plan = *existing;

        auto *layout = new QVBoxLayout(this);
        auto *form = new QFormLayout;
        m_petCombo = new QComboBox(this);
        for (const Pet &pet : pets)
            m_petCombo->addItem(QStringLiteral("%1（%2）").arg(pet.name, pet.species), pet.id);
        m_nameEdit = new QLineEdit(this);
        m_nameEdit->setMaxLength(30);
        m_nameEdit->setPlaceholderText(QStringLiteral("例如：早餐"));
        m_timeEdit = new QTimeEdit(QTime(8, 0), this);
        m_timeEdit->setDisplayFormat(QStringLiteral("HH:mm"));
        m_amountSpin = new QDoubleSpinBox(this);
        m_amountSpin->setRange(1.0, 500.0);
        m_amountSpin->setDecimals(1);
        m_amountSpin->setSingleStep(5.0);
        m_amountSpin->setSuffix(QStringLiteral(" g（软件模拟）"));
        m_amountSpin->setValue(30.0);
        m_enabledCheck = new QCheckBox(QStringLiteral("启用该每日计划"), this);
        m_enabledCheck->setChecked(true);

        form->addRow(QStringLiteral("宠物 *"), m_petCombo);
        form->addRow(QStringLiteral("计划名称 *"), m_nameEdit);
        form->addRow(QStringLiteral("每日时间 *"), m_timeEdit);
        form->addRow(QStringLiteral("每次投喂量 *"), m_amountSpin);
        form->addRow(QStringLiteral("状态"), m_enabledCheck);
        layout->addLayout(form);
        auto *hint = new QLabel(QStringLiteral("计划按本机时间每日触发；同一计划同一天最多自动尝试一次。"), this);
        hint->setObjectName(QStringLiteral("hintLabel"));
        hint->setWordWrap(true);
        layout->addWidget(hint);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("保存"));
        buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
        connect(buttons, &QDialogButtonBox::accepted, this, &PlanDialog::onAccept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(buttons);

        if (existing) {
            const int petIndex = m_petCombo->findData(existing->petId);
            if (petIndex >= 0)
                m_petCombo->setCurrentIndex(petIndex);
            m_nameEdit->setText(existing->planName);
            m_timeEdit->setTime(QTime::fromString(existing->feedTime, QStringLiteral("HH:mm")));
            m_amountSpin->setValue(existing->amountG);
            m_enabledCheck->setChecked(existing->enabled);
        }
    }

    int savedId() const { return m_plan.id; }

private:
    void onAccept()
    {
        FeedingPlan plan = m_plan;
        plan.petId = m_petCombo->currentData().toInt();
        plan.planName = m_nameEdit->text();
        plan.feedTime = m_timeEdit->time().toString(QStringLiteral("HH:mm"));
        plan.amountG = m_amountSpin->value();
        plan.enabled = m_enabledCheck->isChecked();
        const ServiceResult result = plan.id > 0 ? m_service->updatePlan(plan) : m_service->addPlan(plan);
        if (!result.ok) {
            showWarning(this, QStringLiteral("保存失败"), result.error);
            return;
        }
        m_plan.id = result.id;
        accept();
    }

    FeedingService *m_service = nullptr;
    FeedingPlan m_plan;
    QComboBox *m_petCombo = nullptr;
    QLineEdit *m_nameEdit = nullptr;
    QTimeEdit *m_timeEdit = nullptr;
    QDoubleSpinBox *m_amountSpin = nullptr;
    QCheckBox *m_enabledCheck = nullptr;
};

FeedingPage::FeedingPage(FeedingService *feedingService, PetService *petService, DeviceService *deviceService, QWidget *parent)
    : QWidget(parent)
    , m_feedingService(feedingService)
    , m_petService(petService)
    , m_deviceService(deviceService)
    , m_planModel(new RecordTableModel(this))
    , m_recordModel(new RecordTableModel(this))
{
    m_planModel->setTable({QStringLiteral("宠物"), QStringLiteral("计划名称"), QStringLiteral("每日时间"),
                           QStringLiteral("每次量(g)"), QStringLiteral("状态")}, {});
    m_recordModel->setTable({QStringLiteral("发生时间"), QStringLiteral("宠物"), QStringLiteral("计划"), QStringLiteral("触发"),
                             QStringLiteral("计划(g)"), QStringLiteral("实际(g)"), QStringLiteral("状态"),
                             QStringLiteral("数据来源"), QStringLiteral("失败原因")}, {});
    setObjectName(QStringLiteral("feedingPage"));
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(18, 16, 18, 16);
    root->setSpacing(10);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(QStringLiteral("智能喂养管理"), this);
    title->setObjectName(QStringLiteral("pageTitle"));
    auto *subtitle = new QLabel(QStringLiteral("喂食器、投喂重量和储粮余量均为软件模拟。Qt 只发送命令，模拟器执行并返回 ACK 后才更新记录和余量。"), this);
    subtitle->setObjectName(QStringLiteral("pageSubtitle"));
    subtitle->setWordWrap(true);
    header->addWidget(title);
    header->addSpacing(16);
    header->addWidget(subtitle, 1);
    root->addLayout(header);

    m_feedbackLabel = new QLabel(QStringLiteral("模拟投喂状态：空闲"), this);
    m_feedbackLabel->setObjectName(QStringLiteral("feedbackLabel"));
    m_feedbackLabel->setWordWrap(true);
    root->addWidget(m_feedbackLabel);

    auto *tabs = new QTabWidget(this);
    m_tabs = tabs;
    root->addWidget(tabs, 1);

    // ---------------- Plans tab ----------------
    auto *plansTab = new QWidget(tabs);
    auto *plansLayout = new QVBoxLayout(plansTab);
    plansLayout->setContentsMargins(10, 12, 10, 10);
    auto *planBar = new QHBoxLayout;
    planBar->addWidget(new QLabel(QStringLiteral("按宠物筛选"), plansTab));
    m_planPetFilter = new QComboBox(plansTab);
    m_planPetFilter->setMinimumWidth(160);
    m_addPlanButton = new QPushButton(QStringLiteral("新增计划"), plansTab);
    m_addPlanButton->setObjectName(QStringLiteral("primaryButton"));
    m_editPlanButton = new QPushButton(QStringLiteral("编辑"), plansTab);
    m_deletePlanButton = new QPushButton(QStringLiteral("删除"), plansTab);
    m_deletePlanButton->setObjectName(QStringLiteral("dangerButton"));
    m_togglePlanButton = new QPushButton(QStringLiteral("启用/停用"), plansTab);
    auto *refreshPlansButton = new QPushButton(QStringLiteral("刷新"), plansTab);
    planBar->addWidget(m_planPetFilter);
    planBar->addStretch();
    planBar->addWidget(refreshPlansButton);
    planBar->addWidget(m_addPlanButton);
    planBar->addWidget(m_editPlanButton);
    planBar->addWidget(m_togglePlanButton);
    planBar->addWidget(m_deletePlanButton);
    plansLayout->addLayout(planBar);

    m_planTable = new QTableView(plansTab);
    m_planTable->setModel(m_planModel);
    configureTableView(m_planTable);
    m_planTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_planTable->setColumnWidth(0, 130);
    m_planTable->setColumnWidth(2, 90);
    m_planTable->setColumnWidth(3, 130);
    m_planTable->setColumnWidth(4, 110);
    plansLayout->addWidget(m_planTable, 1);

    m_planHint = new QLabel(QStringLiteral("定时规则：本机时间到达 HH:mm 且计划启用时触发；同一计划同一自然日只自动执行一次。到期时设备离线或执行失败会记为失败并产生报警，不自动重试；如需补喂请使用“模拟投喂”页签，记录会标注为手动。"), plansTab);
    m_planHint->setObjectName(QStringLiteral("hintLabel"));
    m_planHint->setWordWrap(true);
    plansLayout->addWidget(m_planHint);
    tabs->addTab(plansTab, QStringLiteral("喂养计划"));

    // ---------------- Feed & stock tab ----------------
    auto *feedTab = new QWidget(tabs);
    auto *feedOuterLayout = new QVBoxLayout(feedTab);
    feedOuterLayout->setContentsMargins(0, 0, 0, 0);
    feedOuterLayout->setSpacing(0);
    auto *feedScroll = new QScrollArea(feedTab);
    feedScroll->setWidgetResizable(true);
    feedScroll->setFrameShape(QFrame::NoFrame);
    feedScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    feedScroll->setStyleSheet(QStringLiteral("QScrollArea { background: transparent; border: none; }"));
    feedScroll->viewport()->setAutoFillBackground(false);
    auto *feedContent = new QWidget;
    feedContent->setAutoFillBackground(false);
    auto *feedLayout = new QVBoxLayout(feedContent);
    feedLayout->setContentsMargins(10, 12, 10, 10);
    feedLayout->setSpacing(12);

    auto *stockGroup = new QGroupBox(QStringLiteral("模拟余量"), feedTab);
    auto *stockLayout = new QGridLayout(stockGroup);
    stockLayout->setHorizontalSpacing(12);
    stockLayout->setVerticalSpacing(10);
    m_feederOnlineLabel = new QLabel(stockGroup);
    m_stockLabel = new QLabel(QStringLiteral("-- g"), stockGroup);
    m_stockLabel->setObjectName(QStringLiteral("bigNumber"));
    m_capacityLabel = new QLabel(QStringLiteral("容量 -- g"), stockGroup);
    m_stockBar = new QProgressBar(stockGroup);
    m_stockBar->setTextVisible(false);
    m_stockBar->setRange(0, 1000);
    m_stockBar->setValue(0);
    m_stockBar->setFixedHeight(18);
    m_lowThresholdSpin = new QDoubleSpinBox(stockGroup);
    m_lowThresholdSpin->setRange(0.0, 5000.0);
    m_lowThresholdSpin->setDecimals(1);
    m_lowThresholdSpin->setSingleStep(10.0);
    m_lowThresholdSpin->setSuffix(QStringLiteral(" g"));
    m_lowThresholdSpin->setValue(m_feedingService->lowStockThreshold());
    m_saveThresholdButton = new QPushButton(QStringLiteral("保存低余量阈值"), stockGroup);
    stockLayout->addWidget(m_feederOnlineLabel, 0, 0, 1, 3);
    stockLayout->addWidget(new QLabel(QStringLiteral("当前模拟余量"), stockGroup), 1, 0);
    stockLayout->addWidget(m_stockLabel, 1, 1);
    stockLayout->addWidget(m_capacityLabel, 1, 2);
    stockLayout->addWidget(m_stockBar, 2, 0, 1, 3);
    stockLayout->addWidget(new QLabel(QStringLiteral("低余量报警阈值"), stockGroup), 3, 0);
    stockLayout->addWidget(m_lowThresholdSpin, 3, 1);
    stockLayout->addWidget(m_saveThresholdButton, 3, 2);
    stockLayout->setColumnStretch(1, 1);
    stockLayout->setColumnStretch(2, 1);
    feedLayout->addWidget(stockGroup);

    auto *autoGroup = new QGroupBox(QStringLiteral("自动补粮"), feedTab);
    auto *autoLayout = new QGridLayout(autoGroup);
    autoLayout->setHorizontalSpacing(10);
    autoLayout->setVerticalSpacing(8);
    m_autoStateLabel = new QLabel(QStringLiteral("自动补粮：--"), autoGroup);
    m_autoStateLabel->setWordWrap(true);
    m_autoStateLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: #334155;"));
    m_feederAutoCheck = new QCheckBox(QStringLiteral("启用自动补粮"), autoGroup);
    m_feederAutoCheck->setToolTip(QStringLiteral("开启后，模拟器检测到当前余量低于低粮阈值时自动补粮，并同步到 Qt"));
    m_autoThresholdSpin = new QDoubleSpinBox(autoGroup);
    m_autoThresholdSpin->setRange(1.0, 5000.0);
    m_autoThresholdSpin->setDecimals(1);
    m_autoThresholdSpin->setSingleStep(10.0);
    m_autoThresholdSpin->setSuffix(QStringLiteral(" g"));
    m_autoThresholdSpin->setValue(100.0);
    m_autoAddSpin = new QDoubleSpinBox(autoGroup);
    m_autoAddSpin->setRange(1.0, 5000.0);
    m_autoAddSpin->setDecimals(1);
    m_autoAddSpin->setSingleStep(10.0);
    m_autoAddSpin->setSuffix(QStringLiteral(" g"));
    m_autoAddSpin->setValue(100.0);
    m_applyAutoButton = new QPushButton(QStringLiteral("下发自动补粮规则"), autoGroup);
    m_applyAutoButton->setObjectName(QStringLiteral("primaryButton"));
    auto *autoHint = new QLabel(
        QStringLiteral("规则：当前模拟余量低于低粮阈值时，模拟器自动补入“每次补粮量”，不超过容量；阈值和补粮量都不能超过投喂器容量。"), autoGroup);
    autoHint->setObjectName(QStringLiteral("hintLabel"));
    autoHint->setWordWrap(true);
    autoLayout->setColumnMinimumWidth(2, 64);
    autoLayout->setColumnMinimumWidth(4, 64);
    autoLayout->addWidget(m_autoStateLabel, 0, 0, 1, 6);
    autoLayout->addWidget(m_feederAutoCheck, 1, 0, 1, 2);
    autoLayout->addWidget(new QLabel(QStringLiteral("低粮阈值"), autoGroup), 1, 2);
    autoLayout->addWidget(m_autoThresholdSpin, 1, 3);
    autoLayout->addWidget(new QLabel(QStringLiteral("每次补粮"), autoGroup), 1, 4);
    autoLayout->addWidget(m_autoAddSpin, 1, 5);
    autoLayout->addWidget(m_applyAutoButton, 2, 0, 1, 2);
    autoLayout->addWidget(autoHint, 3, 0, 1, 6);
    autoLayout->setColumnStretch(1, 1);
    autoLayout->setColumnStretch(3, 1);
    autoLayout->setColumnStretch(5, 1);
    feedLayout->addWidget(autoGroup);

    auto *actionRow = new QHBoxLayout;
    actionRow->setSpacing(12);

    auto *feedGroup = new QGroupBox(QStringLiteral("投喂"), feedTab);
    auto *feedOuter = new QVBoxLayout(feedGroup);
    feedOuter->setSpacing(10);
    auto *feedForm = new QFormLayout;
    m_feedPetCombo = new QComboBox(feedGroup);
    m_feedWeightSpin = new QDoubleSpinBox(feedGroup);
    m_feedWeightSpin->setRange(1.0, 500.0);
    m_feedWeightSpin->setDecimals(1);
    m_feedWeightSpin->setSingleStep(5.0);
    m_feedWeightSpin->setSuffix(QStringLiteral(" g（软件模拟）"));
    m_feedWeightSpin->setValue(30.0);
    m_feedButton = new QPushButton(QStringLiteral("投喂"), feedGroup);
    m_feedButton->setObjectName(QStringLiteral("primaryButton"));
    feedForm->addRow(QStringLiteral("投喂对象"), m_feedPetCombo);
    feedForm->addRow(QStringLiteral("投喂重量"), m_feedWeightSpin);
    feedOuter->addLayout(feedForm);
    feedOuter->addStretch(1);
    feedOuter->addWidget(m_feedButton);
    m_feedHint = new QLabel(QStringLiteral("点击后仅发送命令；模拟器校验并扣减余量，ACK 返回后才记为“完成”。"), feedGroup);
    m_feedHint->setObjectName(QStringLiteral("hintLabel"));
    m_feedHint->setWordWrap(true);
    m_feedHint->setMinimumHeight(40);
    feedOuter->addWidget(m_feedHint);
    actionRow->addWidget(feedGroup, 1);

    auto *refillGroup = new QGroupBox(QStringLiteral("添加饲料"), feedTab);
    auto *refillOuter = new QVBoxLayout(refillGroup);
    refillOuter->setSpacing(10);
    auto *refillForm = new QFormLayout;
    m_refillSpin = new QDoubleSpinBox(refillGroup);
    m_refillSpin->setRange(1.0, 5000.0);
    m_refillSpin->setDecimals(1);
    m_refillSpin->setSingleStep(20.0);
    m_refillSpin->setSuffix(QStringLiteral(" g（软件模拟）"));
    m_refillSpin->setValue(100.0);
    m_refillButton = new QPushButton(QStringLiteral("添加饲料"), refillGroup);
    m_refillButton->setObjectName(QStringLiteral("primaryButton"));
    refillForm->addRow(QStringLiteral("添加数量"), m_refillSpin);
    refillOuter->addLayout(refillForm);
    refillOuter->addStretch(1);
    refillOuter->addWidget(m_refillButton);
    auto *refillHint = new QLabel(QStringLiteral("无需选择宠物，喂食器在线即可使用；添加量与现有余量之和不能超过容量。"), refillGroup);
    refillHint->setObjectName(QStringLiteral("hintLabel"));
    refillHint->setWordWrap(true);
    refillHint->setMinimumHeight(40);
    refillOuter->addWidget(refillHint);
    // Put manual add-food first: it is independent of pet selection and always the primary feeder action.
    actionRow->insertWidget(0, refillGroup, 1);
    actionRow->removeWidget(feedGroup);
    actionRow->addWidget(feedGroup, 1);
    feedLayout->addLayout(actionRow);
    feedLayout->addStretch();
    feedScroll->setWidget(feedContent);
    feedOuterLayout->addWidget(feedScroll);
    tabs->addTab(feedTab, QStringLiteral("喂食器与粮食"));

    // ---------------- Records tab ----------------
    auto *recordsTab = new QWidget(tabs);
    auto *recordsLayout = new QVBoxLayout(recordsTab);
    recordsLayout->setContentsMargins(10, 12, 10, 10);
    auto *recordBar = new QHBoxLayout;
    recordBar->addWidget(new QLabel(QStringLiteral("日期"), recordsTab));
    m_recordDate = new QDateEdit(QDate::currentDate(), recordsTab);
    m_recordDate->setCalendarPopup(true);
    m_recordDate->setDisplayFormat(QStringLiteral("yyyy-MM-dd"));
    recordBar->addWidget(m_recordDate);
    recordBar->addWidget(new QLabel(QStringLiteral("宠物"), recordsTab));
    m_recordPetFilter = new QComboBox(recordsTab);
    m_recordPetFilter->setMinimumWidth(160);
    recordBar->addWidget(m_recordPetFilter);
    auto *todayButton = new QPushButton(QStringLiteral("今天"), recordsTab);
    auto *refreshRecordsButton = new QPushButton(QStringLiteral("刷新"), recordsTab);
    recordBar->addWidget(todayButton);
    recordBar->addStretch();
    recordBar->addWidget(refreshRecordsButton);
    recordsLayout->addLayout(recordBar);

    auto *statsRow = new QHBoxLayout;
    auto makeStat = [recordsTab](const QString &title, QLabel **valueLabel) {
        auto *box = new QFrame(recordsTab);
        box->setObjectName(QStringLiteral("valueCard"));
        auto *layout = new QVBoxLayout(box);
        layout->setContentsMargins(14, 8, 14, 8);
        auto *titleLabel = new QLabel(title, box);
        titleLabel->setObjectName(QStringLiteral("cardTitle"));
        *valueLabel = new QLabel(QStringLiteral("0"), box);
        (*valueLabel)->setObjectName(QStringLiteral("statValue"));
        layout->addWidget(titleLabel);
        layout->addWidget(*valueLabel);
        return box;
    };
    statsRow->addWidget(makeStat(QStringLiteral("当日完成投喂次数"), &m_statCompleted), 1);
    statsRow->addWidget(makeStat(QStringLiteral("当日模拟投喂总量"), &m_statWeight), 1);
    statsRow->addWidget(makeStat(QStringLiteral("定时计划完成 / 已触发"), &m_statScheduled), 1);
    statsRow->addWidget(makeStat(QStringLiteral("失败或超时次数"), &m_statFailed), 1);
    recordsLayout->addLayout(statsRow);

    m_recordTable = new QTableView(recordsTab);
    m_recordTable->setModel(m_recordModel);
    configureTableView(m_recordTable);
    m_recordTable->horizontalHeader()->setSectionResizeMode(8, QHeaderView::Stretch);
    m_recordTable->setColumnWidth(0, 140);
    m_recordTable->setColumnWidth(1, 90);
    m_recordTable->setColumnWidth(2, 120);
    m_recordTable->setColumnWidth(3, 90);
    m_recordTable->setColumnWidth(4, 90);
    m_recordTable->setColumnWidth(5, 90);
    m_recordTable->setColumnWidth(6, 80);
    m_recordTable->setColumnWidth(7, 120);
    recordsLayout->addWidget(m_recordTable, 1);
    auto *recordHint = new QLabel(QStringLiteral("统计仅计入所选日期和宠物的记录；“完成”才计入次数与投喂总量；“已触发”包含成功和失败/超时的定时尝试。"), recordsTab);
    recordHint->setObjectName(QStringLiteral("hintLabel"));
    recordHint->setWordWrap(true);
    recordsLayout->addWidget(recordHint);
    tabs->addTab(recordsTab, QStringLiteral("喂食记录与统计"));

    // Signals
    connect(m_planPetFilter, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &FeedingPage::reloadPlans);
    connect(m_planTable->selectionModel(), &QItemSelectionModel::selectionChanged, this, &FeedingPage::updatePlanButtons);
    connect(m_planTable, &QTableView::doubleClicked, this, &FeedingPage::editPlan);
    connect(refreshPlansButton, &QPushButton::clicked, this, &FeedingPage::reloadPlans);
    connect(m_addPlanButton, &QPushButton::clicked, this, &FeedingPage::addPlan);
    connect(m_editPlanButton, &QPushButton::clicked, this, &FeedingPage::editPlan);
    connect(m_deletePlanButton, &QPushButton::clicked, this, &FeedingPage::deletePlan);
    connect(m_togglePlanButton, &QPushButton::clicked, this, &FeedingPage::togglePlan);
    connect(m_feedButton, &QPushButton::clicked, this, &FeedingPage::feedNow);
    connect(m_refillButton, &QPushButton::clicked, this, &FeedingPage::refillNow);
    connect(m_applyAutoButton, &QPushButton::clicked, this, &FeedingPage::applyFeederAuto);
    connect(m_feederAutoCheck, &QCheckBox::toggled, this, [this](bool) { m_autoDirty = true; });
    connect(m_autoThresholdSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double) { m_autoDirty = true; });
    connect(m_autoAddSpin, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, [this](double) { m_autoDirty = true; });
    connect(m_saveThresholdButton, &QPushButton::clicked, this, &FeedingPage::saveLowThreshold);
    connect(m_feedPetCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &FeedingPage::updateActionAvailability);
    connect(m_recordDate, &QDateEdit::dateChanged, this, &FeedingPage::reloadRecords);
    connect(m_recordPetFilter, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &FeedingPage::reloadRecords);
    connect(todayButton, &QPushButton::clicked, this, [this]() { m_recordDate->setDate(QDate::currentDate()); });
    connect(refreshRecordsButton, &QPushButton::clicked, this, &FeedingPage::reloadRecords);

    connect(m_feedingService, &FeedingService::plansChanged, this, &FeedingPage::reloadPlans);
    connect(m_feedingService, &FeedingService::recordsChanged, this, &FeedingPage::reloadRecords);
    connect(m_feedingService, &FeedingService::feederStateChanged, this, &FeedingPage::reloadFeeder);
    connect(m_feedingService, &FeedingService::lowThresholdChanged, this, [this](double value) {
        const QSignalBlocker blocker(m_lowThresholdSpin);
        m_lowThresholdSpin->setValue(value);
    });
    connect(m_feedingService, &FeedingService::busyChanged, this, &FeedingPage::updateActionAvailability);
    connect(m_feedingService, &FeedingService::feedingPending, this, &FeedingPage::onFeedingPending);
    connect(m_feedingService, &FeedingService::feedingFinished, this, &FeedingPage::onFeedingFinished);
    connect(m_feedingService, &FeedingService::errorOccurred, this, &FeedingPage::onError);
    connect(m_petService, &PetService::petsChanged, this, [this]() {
        refreshPetCombos();
        reloadPlans();
        reloadRecords();
        updateActionAvailability();
    });
    connect(m_deviceService, &DeviceService::deviceStateChanged, this, [this](const QString &) { reloadFeeder(); });
    connect(m_deviceService, &DeviceService::primaryDeviceChanged, this, [this](const QString &) { reloadFeeder(); });

    refreshPetCombos();
    reloadAll();
}

void FeedingPage::setCurrentTab(int index)
{
    if (m_tabs)
        m_tabs->setCurrentIndex(qBound(0, index, m_tabs->count() - 1));
}

void FeedingPage::setFeedback(const QString &text, const QString &color)
{
    m_feedbackLabel->setText(text);
    m_feedbackLabel->setStyleSheet(QStringLiteral("color: %1;").arg(color));
}

void FeedingPage::refreshPetCombos()
{
    const QVector<Pet> pets = m_petService->list();
    auto rebuild = [&pets](QComboBox *combo, bool includeAll) {
        const int previous = combo->currentData().toInt();
        const QSignalBlocker blocker(combo);
        combo->clear();
        if (includeAll)
            combo->addItem(QStringLiteral("全部宠物"), 0);
        for (const Pet &pet : pets)
            combo->addItem(QStringLiteral("%1（%2）").arg(pet.name, pet.species), pet.id);
        if (combo->count() == 0)
            combo->addItem(QStringLiteral("（暂无宠物，请先到宠物档案新增）"), 0);
        const int idx = combo->findData(previous);
        if (idx >= 0)
            combo->setCurrentIndex(idx);
    };
    rebuild(m_planPetFilter, true);
    rebuild(m_recordPetFilter, true);
    rebuild(m_feedPetCombo, false);
}

void FeedingPage::reloadAll()
{
    reloadPlans();
    reloadFeeder();
    reloadRecords();
    updateActionAvailability();
}

void FeedingPage::reloadPlans()
{
    const int filterPet = m_planPetFilter->currentData().toInt();
    const QVector<FeedingPlan> plans = m_feedingService->listPlans();
    QVector<TableRow> rows;
    for (const FeedingPlan &plan : plans) {
        if (filterPet > 0 && plan.petId != filterPet)
            continue;
        TableRow row;
        row.id = plan.id;
        row.cells << plan.petName << plan.planName << plan.feedTime
                  << QString::number(plan.amountG, 'f', 1)
                  << (plan.enabled ? QStringLiteral("启用") : QStringLiteral("停用"));
        rows.append(row);
    }
    m_planModel->setTable({QStringLiteral("宠物"), QStringLiteral("计划名称"), QStringLiteral("每日时间"),
                           QStringLiteral("每次量(g)"), QStringLiteral("状态")}, rows);
    updatePlanButtons();
}

int FeedingPage::selectedPlanId() const
{
    const QModelIndexList rows = m_planTable->selectionModel()->selectedRows();
    if (rows.isEmpty())
        return 0;
    return m_planModel->rowId(rows.first().row()).toInt();
}

void FeedingPage::updatePlanButtons()
{
    const int id = selectedPlanId();
    m_editPlanButton->setEnabled(id > 0);
    m_deletePlanButton->setEnabled(id > 0);
    m_togglePlanButton->setEnabled(id > 0);
    if (id > 0) {
        const QVector<FeedingPlan> plans = m_feedingService->listPlans();
        for (const FeedingPlan &plan : plans) {
            if (plan.id == id) {
                m_togglePlanButton->setText(plan.enabled ? QStringLiteral("停用计划") : QStringLiteral("启用计划"));
                break;
            }
        }
    } else {
        m_togglePlanButton->setText(QStringLiteral("启用/停用"));
    }
}

void FeedingPage::addPlan()
{
    const QVector<Pet> pets = m_petService->list();
    if (pets.isEmpty()) {
        showInfo(this, QStringLiteral("暂无宠物"), QStringLiteral("请先在“宠物档案”页新增宠物，再创建喂养计划。"));
        return;
    }
    PlanDialog dialog(m_feedingService, pets, nullptr, this);
    if (dialog.exec() == QDialog::Accepted)
        reloadPlans();
}

void FeedingPage::editPlan()
{
    const int id = selectedPlanId();
    if (id <= 0)
        return;
    FeedingPlan plan;
    const QVector<FeedingPlan> plans = m_feedingService->listPlans();
    bool found = false;
    for (const FeedingPlan &p : plans) {
        if (p.id == id) {
            plan = p;
            found = true;
            break;
        }
    }
    if (!found)
        return;
    const QVector<Pet> pets = m_petService->list();
    PlanDialog dialog(m_feedingService, pets, &plan, this);
    if (dialog.exec() == QDialog::Accepted)
        reloadPlans();
}

void FeedingPage::deletePlan()
{
    const int id = selectedPlanId();
    if (id <= 0)
        return;
    if (!askConfirm(this, QStringLiteral("删除喂养计划"),
                    QStringLiteral("确定删除所选喂养计划吗？\n已产生的历史喂食记录会保留计划名称快照。")))
        return;
    const ServiceResult result = m_feedingService->removePlan(id);
    if (!result.ok) {
        showWarning(this, QStringLiteral("删除失败"), result.error);
        return;
    }
    reloadPlans();
}

void FeedingPage::togglePlan()
{
    const int id = selectedPlanId();
    if (id <= 0)
        return;
    const QVector<FeedingPlan> plans = m_feedingService->listPlans();
    for (const FeedingPlan &plan : plans) {
        if (plan.id == id) {
            const ServiceResult result = m_feedingService->setPlanEnabled(id, !plan.enabled);
            if (!result.ok)
                showWarning(this, QStringLiteral("修改失败"), result.error);
            reloadPlans();
            return;
        }
    }
}

void FeedingPage::reloadFeeder()
{
    const QString deviceId = m_feedingService->feederDeviceId();
    const bool hasDevice = !deviceId.isEmpty() && m_deviceService->hasDevice(deviceId);
    const DeviceService::DeviceState deviceState = hasDevice ? m_deviceService->state(deviceId)
                                                             : DeviceService::DeviceState();
    const bool online = hasDevice && m_deviceService->isOnline(deviceId);
    const FeederState state = m_feedingService->currentFeederState();

    if (!hasDevice) {
        m_feederOnlineLabel->setText(QStringLiteral("● 尚未发现设备，暂无模拟投喂器状态"));
        m_feederOnlineLabel->setStyleSheet(QStringLiteral("color: #b45309; font-weight: 600;"));
        m_stockLabel->setText(QStringLiteral("-- g"));
        m_capacityLabel->setText(QStringLiteral("容量 -- g"));
        m_stockBar->setValue(0);
        m_autoStateLabel->setText(QStringLiteral("自动补粮：--"));
    } else if (!deviceState.hasFeeder) {
        m_feederOnlineLabel->setText(QStringLiteral("● 当前主设备未提供模拟投喂器；请启动并连接 smartpet_feeding_simulator"));
        m_feederOnlineLabel->setStyleSheet(QStringLiteral("color: #b45309; font-weight: 600;"));
        m_stockLabel->setText(QStringLiteral("-- g"));
        m_capacityLabel->setText(QStringLiteral("容量 -- g"));
        m_stockBar->setValue(0);
        m_autoStateLabel->setText(QStringLiteral("自动补粮：--"));
    } else {
        m_feederOnlineLabel->setText(online ? QStringLiteral("● 模拟投喂器 %1 在线，可发送投喂/加粮/自动补粮规则").arg(deviceId)
                                            : QStringLiteral("● 模拟投喂器 %1 离线：显示最后已知的模拟余量快照，命令不可用").arg(deviceId));
        m_feederOnlineLabel->setStyleSheet(QStringLiteral("color: %1; font-weight: 600;")
                                               .arg(online ? QStringLiteral("#15803d") : QStringLiteral("#b45309")));
        m_stockLabel->setText(QStringLiteral("%1 g").arg(state.stockG, 0, 'f', 1));
        m_capacityLabel->setText(QStringLiteral("容量 %1 g").arg(state.capacityG, 0, 'f', 1));
        if (state.capacityG > 0.0) {
            m_stockBar->setRange(0, 1000);
            m_stockBar->setValue(qBound(0, static_cast<int>(state.stockG / state.capacityG * 1000.0), 1000));
        } else {
            m_stockBar->setRange(0, 1000);
            m_stockBar->setValue(0);
        }
        const bool autoEnabled = deviceState.feederAutoMode;
        const double threshold = deviceState.feederAutoThresholdG;
        const double add = deviceState.feederAutoAddG;
        m_autoStateLabel->setText(autoEnabled
                                      ? QStringLiteral("自动补粮：开启 · 余量低于 %1 g 时自动补入 %2 g")
                                            .arg(threshold, 0, 'f', 1).arg(add, 0, 'f', 1)
                                      : QStringLiteral("自动补粮：关闭"));
        m_autoStateLabel->setStyleSheet(QStringLiteral("font-weight: 600; color: %1;")
                                            .arg(autoEnabled ? QStringLiteral("#15803d") : QStringLiteral("#475569")));
        if (!m_autoDirty) {
            const QSignalBlocker b1(m_feederAutoCheck);
            const QSignalBlocker b2(m_autoThresholdSpin);
            const QSignalBlocker b3(m_autoAddSpin);
            m_feederAutoCheck->setChecked(autoEnabled);
            if (threshold > 0.0)
                m_autoThresholdSpin->setValue(qBound(1.0, threshold, qMax(1.0, deviceState.feederCapacityG)));
            if (add > 0.0)
                m_autoAddSpin->setValue(qBound(1.0, add, qMax(1.0, deviceState.feederCapacityG)));
            m_autoThresholdSpin->setMaximum(qMax(1.0, deviceState.feederCapacityG));
            m_autoAddSpin->setMaximum(qMax(1.0, deviceState.feederCapacityG));
        }
    }
    updateActionAvailability();
}

void FeedingPage::updateActionAvailability()
{
    const QString deviceId = m_feedingService->feederDeviceId();
    const bool hasDevice = !deviceId.isEmpty() && m_deviceService->hasDevice(deviceId);
    const bool online = hasDevice && m_deviceService->isOnline(deviceId);
    const DeviceService::DeviceState state = hasDevice ? m_deviceService->state(deviceId)
                                                       : DeviceService::DeviceState();
    const bool busy = m_feedingService->isBusy();
    const bool feederReady = online && state.hasFeeder && !busy;
    const bool hasPet = m_feedPetCombo->currentData().toInt() > 0;
    m_feedButton->setEnabled(feederReady && hasPet);
    // Manual add-food is independent of pet selection.
    m_refillButton->setEnabled(feederReady);
    m_feederAutoCheck->setEnabled(feederReady);
    m_autoThresholdSpin->setEnabled(feederReady);
    m_autoAddSpin->setEnabled(feederReady);
    m_applyAutoButton->setEnabled(feederReady);
    if (m_feedHint) {
        m_feedHint->setText(hasPet
                                ? QStringLiteral("点击后仅发送命令；模拟器校验并扣减余量，ACK 返回后才记为“完成”。")
                                : QStringLiteral("暂无宠物：请先在“宠物档案”新增宠物；只模拟加粮可使用左侧“添加饲料”。"));
    }
    m_addPlanButton->setEnabled(true);
}

void FeedingPage::feedNow()
{
    const int petId = m_feedPetCombo->currentData().toInt();
    const double weight = m_feedWeightSpin->value();
    const SubmitOutcome outcome = m_feedingService->manualFeed(petId, weight);
    if (!outcome.accepted) {
        setFeedback(QStringLiteral("模拟投喂未执行：%1 [%2]").arg(outcome.errorMessage, outcome.errorCode),
                    QStringLiteral("#b91c1c"));
        updateActionAvailability();
    }
}

void FeedingPage::refillNow()
{
    const SubmitOutcome outcome = m_feedingService->startRefill(m_refillSpin->value());
    if (!outcome.accepted) {
        setFeedback(QStringLiteral("添加饲料未执行：%1 [%2]").arg(outcome.errorMessage, outcome.errorCode),
                    QStringLiteral("#b91c1c"));
        updateActionAvailability();
    }
}

void FeedingPage::applyFeederAuto()
{
    const SubmitOutcome outcome = m_feedingService->setFeederAuto(
        m_feederAutoCheck->isChecked(), m_autoThresholdSpin->value(), m_autoAddSpin->value());
    if (!outcome.accepted) {
        setFeedback(QStringLiteral("自动补粮规则未发送：%1 [%2]").arg(outcome.errorMessage, outcome.errorCode),
                    QStringLiteral("#b91c1c"));
        updateActionAvailability();
    }
}

void FeedingPage::saveLowThreshold()
{
    QString error;
    const double value = m_lowThresholdSpin->value();
    if (!m_feedingService->setLowStockThreshold(value, &error)) {
        showWarning(this, QStringLiteral("保存失败"), error);
        return;
    }
    setFeedback(QStringLiteral("低余量报警阈值已更新为 %1 g；已按当前模拟余量重新判定报警。").arg(value, 0, 'f', 1),
                QStringLiteral("#15803d"));
}

void FeedingPage::onFeedingPending(const QString &requestId, const QString &command, const QString &message)
{
    Q_UNUSED(requestId);
    Q_UNUSED(command);
    setFeedback(message, QStringLiteral("#1d4ed8"));
}

void FeedingPage::onFeedingFinished(const CommandResult &result)
{
    if (result.command == QStringLiteral("feed")) {
        if (result.success) {
            const double actual = result.result.value(QStringLiteral("dispensed_g")).toDouble();
            setFeedback(QStringLiteral("模拟投喂完成：设备确认出粮 %1 g，模拟余量已由设备快照更新")
                            .arg(actual, 0, 'f', 1), QStringLiteral("#15803d"));
        } else {
            const QString statusText = result.status == QStringLiteral("timeout") ? QStringLiteral("应答超时，执行结果未知")
                                                                                   : commandStatusDisplayName(result.status);
            setFeedback(QStringLiteral("模拟投喂未成功：%1 [%2] %3")
                            .arg(statusText, result.errorCode, result.errorMessage), QStringLiteral("#b91c1c"));
        }
    } else if (result.command == QStringLiteral("refill")) {
        if (result.success) {
            setFeedback(QStringLiteral("添加饲料成功：设备确认补充 %1 g，当前模拟余量 %2 g")
                            .arg(result.result.value(QStringLiteral("added_g")).toDouble(), 0, 'f', 1)
                            .arg(result.result.value(QStringLiteral("remaining_g")).toDouble(), 0, 'f', 1),
                        QStringLiteral("#15803d"));
        } else {
            setFeedback(QStringLiteral("添加饲料失败：%1 [%2] %3")
                            .arg(commandStatusDisplayName(result.status), result.errorCode, result.errorMessage),
                        QStringLiteral("#b91c1c"));
        }
    } else if (result.command == QStringLiteral("set_feeder_auto")) {
        if (result.success) {
            m_autoDirty = false;
            const bool enabled = result.result.value(QStringLiteral("auto_mode")).toBool();
            const double threshold = result.result.value(QStringLiteral("threshold_g")).toDouble();
            const double add = result.result.value(QStringLiteral("add_g")).toDouble();
            setFeedback(QStringLiteral("自动补粮规则已生效：%1，阈值 %2 g，每次补粮 %3 g")
                            .arg(enabled ? QStringLiteral("开启") : QStringLiteral("关闭"))
                            .arg(threshold, 0, 'f', 1).arg(add, 0, 'f', 1),
                        QStringLiteral("#15803d"));
        } else {
            setFeedback(QStringLiteral("自动补粮规则未生效：%1 [%2] %3")
                            .arg(commandStatusDisplayName(result.status), result.errorCode, result.errorMessage),
                        QStringLiteral("#b91c1c"));
        }
    }
    reloadFeeder();
    updateActionAvailability();
}

void FeedingPage::onError(const QString &message)
{
    setFeedback(message, QStringLiteral("#b91c1c"));
}

void FeedingPage::reloadRecords()
{
    const QDate date = m_recordDate->date();
    const int petId = m_recordPetFilter->currentData().toInt();
    const QVector<FeedingRecord> records = m_feedingService->recordsForDate(date, petId);
    QVector<TableRow> rows;
    for (const FeedingRecord &record : records) {
        TableRow row;
        row.id = record.id;
        row.cells << toLocalDisplay(record.occurredAt)
                  << record.petName
                  << (record.planName.isEmpty() ? QStringLiteral("—") : record.planName)
                  << triggerDisplayName(record.triggerType)
                  << QString::number(record.plannedWeightG, 'f', 1)
                  << (record.hasActualWeight ? QString::number(record.actualWeightG, 'f', 1) : QStringLiteral("—"))
                  << feedingStatusDisplayName(record.status)
                  << sourceDisplayName(record.source)
                  << (record.failureCode.isEmpty() ? QStringLiteral("—")
                                                   : QStringLiteral("[%1] %2").arg(record.failureCode, record.failureMessage));
        rows.append(row);
    }
    m_recordModel->setTable({QStringLiteral("发生时间"), QStringLiteral("宠物"), QStringLiteral("计划"), QStringLiteral("触发"),
                             QStringLiteral("计划(g)"), QStringLiteral("实际(g)"), QStringLiteral("状态"),
                             QStringLiteral("数据来源"), QStringLiteral("失败原因")}, rows);

    const FeedingStats stats = m_feedingService->statsForDate(date, petId);
    m_statCompleted->setText(QStringLiteral("%1 次").arg(stats.completedCount));
    m_statWeight->setText(QStringLiteral("%1 g").arg(stats.totalActualG, 0, 'f', 1));
    m_statScheduled->setText(QStringLiteral("%1 / %2").arg(stats.scheduledCompleted).arg(stats.scheduledAttempts));
    m_statFailed->setText(QStringLiteral("%1 次").arg(stats.failedCount));
}

} // namespace smartpet
