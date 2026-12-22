#include "alarm_page.h"

#include "time_utils.h"
#include "ui_helpers.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableView>
#include <QTextEdit>
#include <QVBoxLayout>

namespace smartpet {

class AlarmProcessDialog : public QDialog
{
public:
    explicit AlarmProcessDialog(const QString &alarmTitle, QWidget *parent)
        : QDialog(parent)
    {
        setWindowTitle(QStringLiteral("处理报警"));
        setModal(true);
        setMinimumWidth(440);
        auto *layout = new QVBoxLayout(this);
        auto *caption = new QLabel(QStringLiteral("报警：%1\n请填写处理说明（必填，最多 300 字）。处理操作不会改变“异常是否已恢复”的状态。").arg(alarmTitle), this);
        caption->setWordWrap(true);
        m_noteEdit = new QTextEdit(this);
        m_noteEdit->setPlaceholderText(QStringLiteral("例如：已确认环境异常，待通风后复测 / 已补充模拟储粮"));
        m_noteEdit->setFixedHeight(110);
        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("确认处理"));
        buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
        connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
            if (m_noteEdit->toPlainText().trimmed().isEmpty()) {
                showWarning(this, QStringLiteral("缺少处理说明"), QStringLiteral("处理说明不能为空"));
                return;
            }
            accept();
        });
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(caption);
        layout->addWidget(m_noteEdit);
        layout->addWidget(buttons);
    }

    QString note() const { return m_noteEdit->toPlainText().trimmed(); }

private:
    QTextEdit *m_noteEdit = nullptr;
};

AlarmPage::AlarmPage(AlarmService *service, QWidget *parent)
    : QWidget(parent)
    , m_service(service)
    , m_model(new RecordTableModel(this))
{
    m_model->setTable({QStringLiteral("发生时间"), QStringLiteral("类型"), QStringLiteral("标题"), QStringLiteral("异常状态"),
                       QStringLiteral("处理状态"), QStringLiteral("报警内容"), QStringLiteral("处理说明")}, {});
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(18, 16, 18, 16);
    root->setSpacing(10);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(QStringLiteral("报警管理与历史记录"), this);
    title->setObjectName(QStringLiteral("pageTitle"));
    auto *subtitle = new QLabel(QStringLiteral("“异常中/已恢复”描述当前异常是否持续；“未处理/已确认/已处理”描述用户处理进度，两者相互独立。"), this);
    subtitle->setObjectName(QStringLiteral("pageSubtitle"));
    subtitle->setWordWrap(true);
    header->addWidget(title);
    header->addSpacing(16);
    header->addWidget(subtitle, 1);
    root->addLayout(header);

    auto *filterBar = new QHBoxLayout;
    filterBar->addWidget(new QLabel(QStringLiteral("类型"), this));
    m_typeCombo = new QComboBox(this);
    m_typeCombo->addItem(QStringLiteral("全部类型"), QString());
    const QVector<QPair<QString, QString>> types = {
        {QStringLiteral("temp_high"), QStringLiteral("温度过高")}, {QStringLiteral("temp_low"), QStringLiteral("温度过低")},
        {QStringLiteral("humidity_high"), QStringLiteral("湿度过高")}, {QStringLiteral("humidity_low"), QStringLiteral("湿度过低")},
        {QStringLiteral("light_low"), QStringLiteral("光照偏低")}, {QStringLiteral("low_stock"), QStringLiteral("储粮不足")},
        {QStringLiteral("feed_failed"), QStringLiteral("喂食失败")}, {QStringLiteral("refill_failed"), QStringLiteral("补充储粮失败")},
        {QStringLiteral("device_offline"), QStringLiteral("设备离线")}, {QStringLiteral("sensor_anomaly"), QStringLiteral("传感器/数据异常")},
        {QStringLiteral("control_failed"), QStringLiteral("命令执行失败")}, {QStringLiteral("command_timeout"), QStringLiteral("命令应答超时")}
    };
    for (const auto &item : types)
        m_typeCombo->addItem(item.second, item.first);
    filterBar->addWidget(m_typeCombo);
    filterBar->addWidget(new QLabel(QStringLiteral("处理"), this));
    m_processCombo = new QComboBox(this);
    m_processCombo->addItem(QStringLiteral("全部处理状态"), QString());
    m_processCombo->addItem(QStringLiteral("未处理"), QStringLiteral("unhandled"));
    m_processCombo->addItem(QStringLiteral("已确认"), QStringLiteral("acknowledged"));
    m_processCombo->addItem(QStringLiteral("已处理"), QStringLiteral("processed"));
    filterBar->addWidget(m_processCombo);
    filterBar->addWidget(new QLabel(QStringLiteral("异常"), this));
    m_activeCombo = new QComboBox(this);
    m_activeCombo->addItem(QStringLiteral("全部"), -1);
    m_activeCombo->addItem(QStringLiteral("异常中"), 1);
    m_activeCombo->addItem(QStringLiteral("已恢复"), 0);
    filterBar->addWidget(m_activeCombo);
    filterBar->addStretch();
    root->addLayout(filterBar);

    auto *filterBar2 = new QHBoxLayout;
    m_timeFilterCheck = new QCheckBox(QStringLiteral("限定发生时间"), this);
    filterBar2->addWidget(m_timeFilterCheck);
    m_fromEdit = new QDateTimeEdit(this);
    m_fromEdit->setDisplayFormat(QStringLiteral("MM-dd HH:mm"));
    m_fromEdit->setCalendarPopup(true);
    m_toEdit = new QDateTimeEdit(this);
    m_toEdit->setDisplayFormat(QStringLiteral("MM-dd HH:mm"));
    m_toEdit->setCalendarPopup(true);
    {
        const QSignalBlocker b1(m_fromEdit);
        const QSignalBlocker b2(m_toEdit);
        const QDateTime now = QDateTime::currentDateTime();
        m_fromEdit->setDateTime(now.addDays(-7));
        m_toEdit->setDateTime(now.addSecs(3600));
    }
    filterBar2->addWidget(m_fromEdit);
    filterBar2->addWidget(new QLabel(QStringLiteral("至"), this));
    filterBar2->addWidget(m_toEdit);
    auto *queryButton = new QPushButton(QStringLiteral("查询"), this);
    queryButton->setObjectName(QStringLiteral("primaryButton"));
    filterBar2->addWidget(queryButton);
    filterBar2->addStretch();
    root->addLayout(filterBar2);

    auto *statsAndActions = new QHBoxLayout;
    m_activeStat = new QLabel(this);
    m_unhandledStat = new QLabel(this);
    m_listStat = new QLabel(this);
    m_activeStat->setObjectName(QStringLiteral("chipLabel"));
    m_unhandledStat->setObjectName(QStringLiteral("chipLabel"));
    m_listStat->setObjectName(QStringLiteral("chipLabel"));
    statsAndActions->addWidget(m_activeStat);
    statsAndActions->addWidget(m_unhandledStat);
    statsAndActions->addWidget(m_listStat);
    statsAndActions->addStretch();
    auto *refreshButton = new QPushButton(QStringLiteral("刷新"), this);
    m_ackButton = new QPushButton(QStringLiteral("确认报警"), this);
    m_processButton = new QPushButton(QStringLiteral("处理并填写说明"), this);
    m_processButton->setObjectName(QStringLiteral("primaryButton"));
    statsAndActions->addWidget(refreshButton);
    statsAndActions->addWidget(m_ackButton);
    statsAndActions->addWidget(m_processButton);
    root->addLayout(statsAndActions);

    m_table = new QTableView(this);
    m_table->setModel(m_model);
    configureTableView(m_table);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_table->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
    m_table->setColumnWidth(0, 140);
    m_table->setColumnWidth(1, 105);
    m_table->setColumnWidth(2, 100);
    m_table->setColumnWidth(3, 80);
    m_table->setColumnWidth(4, 80);
    m_table->setColumnWidth(6, 150);
    root->addWidget(m_table, 1);

    m_detailLabel = new QLabel(QStringLiteral("选择一条报警查看详情。"), this);
    m_detailLabel->setObjectName(QStringLiteral("detailBox"));
    m_detailLabel->setWordWrap(true);
    m_detailLabel->setMinimumHeight(76);
    m_detailLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    root->addWidget(m_detailLabel);

    connect(m_typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AlarmPage::reload);
    connect(m_processCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AlarmPage::reload);
    connect(m_activeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &AlarmPage::reload);
    connect(m_timeFilterCheck, &QCheckBox::toggled, this, &AlarmPage::reload);
    connect(queryButton, &QPushButton::clicked, this, &AlarmPage::reload);
    connect(refreshButton, &QPushButton::clicked, this, &AlarmPage::reload);
    connect(m_ackButton, &QPushButton::clicked, this, &AlarmPage::acknowledgeSelected);
    connect(m_processButton, &QPushButton::clicked, this, &AlarmPage::processSelected);
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this, [this]() {
        updateButtons();
        updateDetail();
    });
    connect(m_service, &AlarmService::alarmsChanged, this, &AlarmPage::reload);

    reload();
}

int AlarmPage::selectedAlarmId() const
{
    const QModelIndexList rows = m_table->selectionModel()->selectedRows();
    if (rows.isEmpty())
        return 0;
    return m_model->rowId(rows.first().row()).toInt();
}

AlarmRecord AlarmPage::selectedAlarm() const
{
    const int id = selectedAlarmId();
    for (const AlarmRecord &record : m_records) {
        if (record.id == id)
            return record;
    }
    return AlarmRecord();
}

void AlarmPage::reload()
{
    AlarmFilter filter;
    filter.alarmType = m_typeCombo->currentData().toString();
    filter.processStatus = m_processCombo->currentData().toString();
    filter.activeFilter = m_activeCombo->currentData().toInt();
    filter.limit = 500;
    if (m_timeFilterCheck->isChecked()) {
        const QDateTime from = m_fromEdit->dateTime().toUTC();
        const QDateTime to = m_toEdit->dateTime().toUTC();
        if (from > to) {
            showWarning(this, QStringLiteral("时间范围无效"), QStringLiteral("开始时间不能晚于结束时间"));
            return;
        }
        filter.fromUtc = toUtcIso(from);
        filter.toUtc = toUtcIso(to);
    }
    m_records = m_service->list(filter);
    QVector<TableRow> rows;
    for (const AlarmRecord &record : m_records) {
        TableRow row;
        row.id = record.id;
        row.cells << toLocalDisplay(record.occurredAt)
                  << alarmTypeDisplayName(record.alarmType)
                  << record.title
                  << (record.isActive ? QStringLiteral("异常中") : QStringLiteral("已恢复"))
                  << processStatusDisplayName(record.processStatus)
                  << record.message
                  << (record.handleNote.isEmpty() ? QStringLiteral("—") : record.handleNote);
        rows.append(row);
    }
    m_model->setTable({QStringLiteral("发生时间"), QStringLiteral("类型"), QStringLiteral("标题"), QStringLiteral("异常状态"),
                       QStringLiteral("处理状态"), QStringLiteral("报警内容"), QStringLiteral("处理说明")}, rows);

    AlarmFilter allFilter;
    allFilter.limit = 5000;
    const QVector<AlarmRecord> all = m_service->list(allFilter);
    int unhandled = 0;
    for (const AlarmRecord &record : all) {
        if (record.processStatus == QStringLiteral("unhandled"))
            ++unhandled;
    }
    m_activeStat->setText(QStringLiteral("异常持续中：%1 条").arg(m_service->activeCount()));
    m_unhandledStat->setText(QStringLiteral("未处理：%1 条").arg(unhandled));
    m_listStat->setText(QStringLiteral("当前筛选结果：%1 条").arg(m_records.size()));
    updateButtons();
    updateDetail();
}

void AlarmPage::updateButtons()
{
    const AlarmRecord record = selectedAlarm();
    m_ackButton->setEnabled(record.id > 0 && record.processStatus == QStringLiteral("unhandled"));
    m_processButton->setEnabled(record.id > 0 && record.processStatus != QStringLiteral("processed"));
    if (record.id <= 0) {
        m_ackButton->setText(QStringLiteral("确认报警"));
        return;
    }
    m_ackButton->setText(record.processStatus == QStringLiteral("unhandled") ? QStringLiteral("确认报警")
                                                                              : QStringLiteral("已确认 / 已处理"));
}

void AlarmPage::updateDetail()
{
    const AlarmRecord record = selectedAlarm();
    if (record.id <= 0) {
        m_detailLabel->setText(QStringLiteral("选择一条报警查看详情。"));
        return;
    }
    QString text = QStringLiteral("【%1】%2（%3，来源 %4）\n%5\n发生：%6")
                       .arg(alarmTypeDisplayName(record.alarmType), record.title, record.severity,
                            sourceDisplayName(record.source), record.message, toLocalDisplay(record.occurredAt));
    if (!record.recoveredAt.isEmpty())
        text += QStringLiteral(" ｜ 恢复：%1").arg(toLocalDisplay(record.recoveredAt));
    if (!record.acknowledgedAt.isEmpty())
        text += QStringLiteral("\n确认：%1").arg(toLocalDisplay(record.acknowledgedAt));
    if (!record.processedAt.isEmpty())
        text += QStringLiteral(" ｜ 处理：%1 ｜ 说明：%2").arg(toLocalDisplay(record.processedAt), record.handleNote);
    m_detailLabel->setText(text);
}

void AlarmPage::acknowledgeSelected()
{
    const AlarmRecord record = selectedAlarm();
    if (record.id <= 0)
        return;
    QString error;
    if (!m_service->acknowledge(record.id, &error)) {
        showWarning(this, QStringLiteral("确认失败"), error);
        return;
    }
    reload();
}

void AlarmPage::processSelected()
{
    const AlarmRecord record = selectedAlarm();
    if (record.id <= 0)
        return;
    AlarmProcessDialog dialog(record.title, this);
    if (dialog.exec() != QDialog::Accepted)
        return;
    QString error;
    if (!m_service->process(record.id, dialog.note(), &error)) {
        showWarning(this, QStringLiteral("处理失败"), error);
        return;
    }
    reload();
}

} // namespace smartpet
