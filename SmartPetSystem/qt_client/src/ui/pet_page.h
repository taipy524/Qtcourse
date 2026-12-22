#pragma once

#include "pet_service.h"
#include "record_table_model.h"

#include <QWidget>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTableView;

namespace smartpet {

class PetPage : public QWidget
{
    Q_OBJECT
public:
    explicit PetPage(PetService *service, QWidget *parent = nullptr);

private slots:
    void reload();
    void updateButtons();
    void addPet();
    void editPet();
    void removePet();

private:
    int selectedPetId() const;
    void refreshSpeciesFilter(const QVector<Pet> &allPets);

    PetService *m_service = nullptr;
    RecordTableModel *m_model = nullptr;
    QTableView *m_table = nullptr;
    QLineEdit *m_searchEdit = nullptr;
    QComboBox *m_speciesCombo = nullptr;
    QPushButton *m_addButton = nullptr;
    QPushButton *m_editButton = nullptr;
    QPushButton *m_deleteButton = nullptr;
    QLabel *m_countLabel = nullptr;
    QVector<Pet> m_visiblePets;
};

} // namespace smartpet
