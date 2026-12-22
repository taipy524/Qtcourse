#pragma once

#include "simulator_engine.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSpinBox;

namespace smartpet {

class SimulatorConnection;
class SimulatorEngine;

class SimulatorWindow : public QWidget
{
    Q_OBJECT
public:
    SimulatorWindow(SimulatorEngine *engine, SimulatorConnection *connection, QWidget *parent = nullptr);

private slots:
    void toggleOnline();
    void onConnectionStateChanged(bool connected, const QString &statusText);
    void onOverrideToggled(bool enabled);
    void onSimValuesChanged();
    void onSendTelemetryNow();
    void onFailModeChanged(int index);
    void onEngineFailModeChanged(SimulatorEngine::FailMode mode);
    void onSendInvalidFrame();
    void onResetState();
    void refreshStateLabels();
    void onTelemetryGenerated(double temperatureC, double humidityPct, double lightLux, bool abnormal);
    void appendLog(const QString &direction, const QString &text, bool isError);

private:
    SimulatorEngine *m_engine = nullptr;
    SimulatorConnection *m_connection = nullptr;

    QLineEdit *m_hostEdit = nullptr;
    QSpinBox *m_portSpin = nullptr;
    QPushButton *m_onlineButton = nullptr;
    QLabel *m_connectionLabel = nullptr;

    QLabel *m_modeLabel = nullptr;
    QLabel *m_lightLabel = nullptr;
    QLabel *m_motorLabel = nullptr;
    QLabel *m_stockLabel = nullptr;
    QLabel *m_envLabel = nullptr;

    QCheckBox *m_overrideCheck = nullptr;
    QDoubleSpinBox *m_tempSpin = nullptr;
    QDoubleSpinBox *m_humiditySpin = nullptr;
    QDoubleSpinBox *m_lightSpin = nullptr;
    QPushButton *m_sendTelemetryButton = nullptr;

    QCheckBox *m_pauseHeartbeatCheck = nullptr;
    QSpinBox *m_delaySpin = nullptr;
    QComboBox *m_failModeCombo = nullptr;
    QCheckBox *m_abnormalCheck = nullptr;
    QPushButton *m_invalidFrameButton = nullptr;
    QPushButton *m_resetButton = nullptr;

    QPlainTextEdit *m_logView = nullptr;
};

} // namespace smartpet
