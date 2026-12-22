#pragma once

#include "alarm_service.h"
#include "record_table_model.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QDateTimeEdit;
class QLabel;
class QPushButton;
class QTableView;

namespace smartpet {

class AlarmPage : public QWidget
{
    Q_OBJECT
public:
    explicit AlarmPage(AlarmService *service, QWidget *parent = nullptr);

private slots:
    void reload();
    void updateButtons();
    void updateDetail();
    void acknowledgeSelected();
    void processSelected();

private:
    int selectedAlarmId() const;
    AlarmRecord selectedAlarm() const;

    AlarmService *m_service = nullptr;

    QComboBox *m_typeCombo = nullptr;
    QComboBox *m_processCombo = nullptr;
    QComboBox *m_activeCombo = nullptr;
    QCheckBox *m_timeFilterCheck = nullptr;
    QDateTimeEdit *m_fromEdit = nullptr;
    QDateTimeEdit *m_toEdit = nullptr;

    QLabel *m_activeStat = nullptr;
    QLabel *m_unhandledStat = nullptr;
    QLabel *m_listStat = nullptr;
    QLabel *m_detailLabel = nullptr;

    QPushButton *m_ackButton = nullptr;
    QPushButton *m_processButton = nullptr;
    RecordTableModel *m_model = nullptr;
    QTableView *m_table = nullptr;
    QVector<AlarmRecord> m_records;
};

} // namespace smartpet
