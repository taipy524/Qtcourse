#pragma once

#include "device_service.h"
#include "record_table_model.h"

#include <QHash>
#include <QWidget>

class QComboBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QTableView;

namespace smartpet {

class DevicePage : public QWidget
{
    Q_OBJECT
public:
    DevicePage(DeviceService *deviceService, const QString &listenHost, quint16 listenPort, QWidget *parent = nullptr);

private slots:
    void refreshInfo();
    void toggleListening();
    void onListeningChanged(bool listening, const QString &endpoint);
    void reloadLogs();
    void updateDetail();

private:
    DeviceService *m_deviceService = nullptr;
    QString m_listenHost;
    quint16 m_listenPort = 45678;

    QLabel *m_listenStatus = nullptr;
    QLabel *m_listenEndpoint = nullptr;
    QPushButton *m_listenButton = nullptr;
    QLabel *m_deviceName = nullptr;
    QLabel *m_deviceId = nullptr;
    QLabel *m_deviceRole = nullptr;
    QLabel *m_transportState = nullptr;
    QLabel *m_onlineState = nullptr;
    QLabel *m_sourceState = nullptr;
    QLabel *m_lastHeartbeat = nullptr;
    QLabel *m_lastTelemetry = nullptr;
    QLabel *m_lastError = nullptr;
    QLabel *m_stateSummary = nullptr;

    QComboBox *m_categoryCombo = nullptr;
    QComboBox *m_levelCombo = nullptr;
    RecordTableModel *m_logModel = nullptr;
    QTableView *m_logTable = nullptr;
    QPlainTextEdit *m_detailView = nullptr;
    QHash<int, QString> m_rawById;
};

} // namespace smartpet
