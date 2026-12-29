#pragma once

#include "device_service.h"
#include "feeding_service.h"
#include "pet_service.h"
#include "record_table_model.h"

#include <QWidget>

class QCheckBox;
class QComboBox;
class QDateEdit;
class QDoubleSpinBox;
class QLabel;
class QProgressBar;
class QPushButton;
class QTabWidget;
class QTableView;

namespace smartpet {

class FeedingPage : public QWidget
{
    Q_OBJECT
public:
    FeedingPage(FeedingService *feedingService, PetService *petService, DeviceService *deviceService, QWidget *parent = nullptr);
    void setCurrentTab(int index);

private slots:
    void reloadPlans();
    void reloadRecords();
    void reloadFeeder();
    void reloadAll();
    void refreshPetCombos();
    void updatePlanButtons();
    void updateActionAvailability();
    void addPlan();
    void editPlan();
    void deletePlan();
    void togglePlan();
    void feedNow();
    void refillNow();
    void applyFeederAuto();
    void saveLowThreshold();
    void onFeedingPending(const QString &requestId, const QString &command, const QString &message);
    void onFeedingFinished(const smartpet::CommandResult &result);
    void onError(const QString &message);

private:
    int selectedPlanId() const;
    void setFeedback(const QString &text, const QString &color);

    QTabWidget *m_tabs = nullptr;
    FeedingService *m_feedingService = nullptr;
    PetService *m_petService = nullptr;
    DeviceService *m_deviceService = nullptr;

    QComboBox *m_planPetFilter = nullptr;
    QComboBox *m_recordPetFilter = nullptr;
    QComboBox *m_feedPetCombo = nullptr;
    QDateEdit *m_recordDate = nullptr;

    RecordTableModel *m_planModel = nullptr;
    QTableView *m_planTable = nullptr;
    QPushButton *m_addPlanButton = nullptr;
    QPushButton *m_editPlanButton = nullptr;
    QPushButton *m_deletePlanButton = nullptr;
    QPushButton *m_togglePlanButton = nullptr;
    QLabel *m_planHint = nullptr;

    RecordTableModel *m_recordModel = nullptr;
    QTableView *m_recordTable = nullptr;
    QLabel *m_statCompleted = nullptr;
    QLabel *m_statWeight = nullptr;
    QLabel *m_statScheduled = nullptr;
    QLabel *m_statFailed = nullptr;

    QLabel *m_feederOnlineLabel = nullptr;
    QLabel *m_stockLabel = nullptr;
    QLabel *m_capacityLabel = nullptr;
    QProgressBar *m_stockBar = nullptr;
    QLabel *m_autoStateLabel = nullptr;
    QCheckBox *m_feederAutoCheck = nullptr;
    QDoubleSpinBox *m_autoThresholdSpin = nullptr;
    QDoubleSpinBox *m_autoAddSpin = nullptr;
    QPushButton *m_applyAutoButton = nullptr;
    QDoubleSpinBox *m_lowThresholdSpin = nullptr;
    QDoubleSpinBox *m_feedWeightSpin = nullptr;
    QDoubleSpinBox *m_refillSpin = nullptr;
    QPushButton *m_feedButton = nullptr;
    QPushButton *m_refillButton = nullptr;
    QPushButton *m_saveThresholdButton = nullptr;
    QLabel *m_feedHint = nullptr;
    QLabel *m_feedbackLabel = nullptr;
    bool m_autoDirty = false;
};

} // namespace smartpet
