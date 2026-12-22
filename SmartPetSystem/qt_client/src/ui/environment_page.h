#pragma once

#include "device_service.h"
#include "environment_service.h"
#include "record_table_model.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QDateTimeEdit;
class QLabel;
class QPushButton;
class QTableView;

namespace smartpet {

class TrendChartWidget;
class ValueCard;

class EnvironmentPage : public QWidget
{
    Q_OBJECT
public:
    EnvironmentPage(EnvironmentService *environmentService, DeviceService *deviceService, QWidget *parent = nullptr);

private slots:
    void refreshLive();
    void reloadHistory();
    void setQuickRange(int seconds);
    void onRangeEdited();

private:
    void updateMetricChart(const QVector<EnvSample> &samples);
    void setFreshnessText(const QString &text, const QString &color);

    EnvironmentService *m_environmentService = nullptr;
    DeviceService *m_deviceService = nullptr;

    ValueCard *m_tempCard = nullptr;
    ValueCard *m_humidityCard = nullptr;
    ValueCard *m_lightCard = nullptr;
    QLabel *m_freshnessLabel = nullptr;
    QLabel *m_sourceLabel = nullptr;
    QLabel *m_lastUpdateLabel = nullptr;
    QLabel *m_summaryLabel = nullptr;

    QDateTimeEdit *m_fromEdit = nullptr;
    QDateTimeEdit *m_toEdit = nullptr;
    QCheckBox *m_followCheck = nullptr;
    QComboBox *m_metricCombo = nullptr;
    TrendChartWidget *m_chart = nullptr;
    RecordTableModel *m_historyModel = nullptr;
    QTableView *m_historyTable = nullptr;
    QVector<EnvSample> m_samples;
    bool m_updatingRange = false;
};

} // namespace smartpet
