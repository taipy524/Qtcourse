#pragma once

#include "control_service.h"
#include "device_service.h"
#include "record_table_model.h"

#include <QWidget>

class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QResizeEvent;
class QSplitter;
class QTableView;

namespace smartpet {

class ControlPage : public QWidget
{
    Q_OBJECT
public:
    ControlPage(ControlService *controlService, DeviceService *deviceService, QWidget *parent = nullptr);

protected:
    void resizeEvent(QResizeEvent *event) override;

private slots:
    void refreshState();
    void onCommandFinished(const smartpet::CommandResult &result);
    void reloadLogs();
    void applyMode(const QString &mode);
    void applyLight(bool on);
    void applyMotor(bool on);
    void applyThresholds();
    void resetThresholdEditors();
    void onThresholdEdited();

private:
    void setPending(const SubmitOutcome &outcome, const QString &command);
    void rejectSubmission(const QString &error);
    void populateThresholds(const Thresholds &thresholds);
    Thresholds editorThresholds() const;
    void setFeedback(const QString &text, const QString &color);

    ControlService *m_controlService = nullptr;
    DeviceService *m_deviceService = nullptr;

    QLabel *m_connectionLabel = nullptr;
    QLabel *m_modeValue = nullptr;
    QLabel *m_lightValue = nullptr;
    QLabel *m_motorValue = nullptr;
    QLabel *m_reasonValue = nullptr;
    QLabel *m_updatedValue = nullptr;
    QLabel *m_feedbackLabel = nullptr;
    QLabel *m_thresholdHint = nullptr;

    QPushButton *m_autoButton = nullptr;
    QPushButton *m_manualButton = nullptr;
    QPushButton *m_lightOnButton = nullptr;
    QPushButton *m_lightOffButton = nullptr;
    QPushButton *m_motorOnButton = nullptr;
    QPushButton *m_motorOffButton = nullptr;
    QPushButton *m_applyThresholdsButton = nullptr;
    QPushButton *m_resetThresholdsButton = nullptr;

    QDoubleSpinBox *m_tempLow = nullptr;
    QDoubleSpinBox *m_tempHigh = nullptr;
    QDoubleSpinBox *m_tempHyst = nullptr;
    QDoubleSpinBox *m_humLow = nullptr;
    QDoubleSpinBox *m_humHigh = nullptr;
    QDoubleSpinBox *m_humHyst = nullptr;
    QDoubleSpinBox *m_lightOn = nullptr;
    QDoubleSpinBox *m_lightOff = nullptr;

    RecordTableModel *m_logModel = nullptr;
    QTableView *m_logTable = nullptr;
    QSplitter *m_splitter = nullptr;

    bool m_stacked = false;
    bool m_pending = false;
    QString m_pendingRequestId;
    QString m_pendingCommand;
    bool m_thresholdsDirty = false;
    bool m_populating = false;
};

} // namespace smartpet
