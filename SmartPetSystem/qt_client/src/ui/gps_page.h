#pragma once

#include "domain.h"

#include <QJsonObject>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDateTimeEdit;
class QLabel;
class QPushButton;
class QStackedWidget;
class QTableView;
class QTimer;
class WebView2MapWidget;

namespace smartpet {

class DeviceService;
class GpsService;
class RecordTableModel;

class GpsPage : public QWidget
{
    Q_OBJECT
public:
    GpsPage(GpsService *gpsService, DeviceService *deviceService, QWidget *parent = nullptr);
    ~GpsPage() override;

protected:
    void showEvent(QShowEvent *event) override;

private slots:
    void refreshDeviceCombo();
    void onDeviceComboChanged(int index);
    void onCurrentDeviceChanged(const QString &deviceId);
    void onGpsStateChanged(const QString &deviceId);
    void onGpsHistoryChanged(const QString &deviceId);
    void onGpsError(const QString &deviceId, const QString &error);
    void onMapMessage(const QJsonObject &message);
    void onMapFailed(const QString &error);
    void onMapRetryClicked();
    void refreshCurrentState();
    void setQuickRange(int seconds);
    void onRangeEdited();
    void reloadHistory();
    void scheduleMapInitialize();
    void pushMapFullState();
    void pushMapUpdate();

private:
    QString currentDeviceId() const;
    void updateTrackSummary();
    void updateMapButtons();

    GpsService *m_gpsService = nullptr;
    DeviceService *m_deviceService = nullptr;

    QComboBox *m_deviceCombo = nullptr;
    QLabel *m_deviceStateLabel = nullptr;
    QLabel *m_fixStateLabel = nullptr;
    QLabel *m_currentCoordLabel = nullptr;
    QLabel *m_messageLabel = nullptr;
    QPushButton *m_goCurrentButton = nullptr;
    QPushButton *m_fitTrackButton = nullptr;

    QStackedWidget *m_mapStack = nullptr;
    WebView2MapWidget *m_map = nullptr;
    QWidget *m_mapErrorPanel = nullptr;
    QLabel *m_mapErrorLabel = nullptr;
    QPushButton *m_mapRetryButton = nullptr;

    QDateTimeEdit *m_fromEdit = nullptr;
    QDateTimeEdit *m_toEdit = nullptr;
    QCheckBox *m_followCheck = nullptr;
    QTableView *m_historyTable = nullptr;
    RecordTableModel *m_historyModel = nullptr;
    QLabel *m_trackSummaryLabel = nullptr;
    QTimer *m_historyRefreshTimer = nullptr;

    QVector<GpsSample> m_samples;
    bool m_updatingRange = false;
    bool m_updatingCombo = false;
    bool m_mapReady = false;
    bool m_mapInitPending = false;
    QString m_comboSignature;
};

} // namespace smartpet
