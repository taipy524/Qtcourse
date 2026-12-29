#pragma once

#include "simulator_engine.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;

namespace smartpet {

class SimulatorConnection;
class SimulatorEngine;

class FeedingSimulatorWindow : public QWidget
{
    Q_OBJECT
public:
    FeedingSimulatorWindow(SimulatorEngine *engine, SimulatorConnection *connection, QWidget *parent = nullptr);

private slots:
    void toggleOnline();
    void onConnectionStateChanged(bool connected, const QString &statusText);
    void onFailModeChanged(int index);
    void onEngineFailModeChanged(SimulatorEngine::FailMode mode);
    void onResetState();
    void onSetStock();
    void refreshStateLabels();
    void appendLog(const QString &direction, const QString &text, bool isError);

private:
    SimulatorEngine *m_engine = nullptr;
    SimulatorConnection *m_connection = nullptr;

    QLineEdit *m_hostEdit = nullptr;
    QSpinBox *m_portSpin = nullptr;
    QPushButton *m_onlineButton = nullptr;
    QLabel *m_connectionLabel = nullptr;

    QLabel *m_stockLabel = nullptr;
    QLabel *m_capacityLabel = nullptr;
    QLabel *m_feedCountLabel = nullptr;
    QLabel *m_dispensedLabel = nullptr;
    QLabel *m_autoLabel = nullptr;
    QProgressBar *m_stockBar = nullptr;

    QDoubleSpinBox *m_stockSpin = nullptr;
    QPushButton *m_setStockButton = nullptr;

    QCheckBox *m_pauseHeartbeatCheck = nullptr;
    QSpinBox *m_delaySpin = nullptr;
    QComboBox *m_failModeCombo = nullptr;
    QPushButton *m_resetButton = nullptr;

    QPlainTextEdit *m_logView = nullptr;
};

} // namespace smartpet
