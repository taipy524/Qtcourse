#include "pet_page.h"

#include "ui_helpers.h"

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableView>
#include <QTextEdit>
#include <QVBoxLayout>

namespace smartpet {

class PetDialog : public QDialog
{
public:
    PetDialog(PetService *service, const Pet *existing, QWidget *parent)
        : QDialog(parent)
        , m_service(service)
    {
        setWindowTitle(existing ? QStringLiteral("编辑宠物档案") : QStringLiteral("新增宠物档案"));
        setModal(true);
        setMinimumWidth(420);
        if (existing)
            m_pet = *existing;

        auto *layout = new QVBoxLayout(this);
        auto *form = new QFormLayout;
        m_nameEdit = new QLineEdit(this);
        m_nameEdit->setMaxLength(30);
        m_nameEdit->setPlaceholderText(QStringLiteral("必填，例如：豆包"));
        m_speciesCombo = new QComboBox(this);
        m_speciesCombo->setEditable(true);
        m_speciesCombo->addItems({QStringLiteral("猫"), QStringLiteral("狗"), QStringLiteral("兔"), QStringLiteral("鸟"), QStringLiteral("其他")});
        m_breedEdit = new QLineEdit(this);
        m_breedEdit->setMaxLength(30);
        m_breedEdit->setPlaceholderText(QStringLiteral("可选，例如：英短"));
        m_ageSpin = new QDoubleSpinBox(this);
        m_ageSpin->setRange(0.0, 50.0);
        m_ageSpin->setDecimals(1);
        m_ageSpin->setSingleStep(0.5);
        m_ageSpin->setSuffix(QStringLiteral(" 岁"));
        m_ageSpin->setValue(1.0);
        m_weightSpin = new QDoubleSpinBox(this);
        m_weightSpin->setRange(0.1, 100.0);
        m_weightSpin->setDecimals(2);
        m_weightSpin->setSingleStep(0.1);
        m_weightSpin->setSuffix(QStringLiteral(" kg"));
        m_weightSpin->setValue(4.0);
        m_notesEdit = new QTextEdit(this);
        m_notesEdit->setPlaceholderText(QStringLiteral("可选，最多 300 字"));
        m_notesEdit->setFixedHeight(80);

        form->addRow(QStringLiteral("名称 *"), m_nameEdit);
        form->addRow(QStringLiteral("种类 *"), m_speciesCombo);
        form->addRow(QStringLiteral("品种"), m_breedEdit);
        form->addRow(QStringLiteral("年龄 *"), m_ageSpin);
        form->addRow(QStringLiteral("体重 *"), m_weightSpin);
        form->addRow(QStringLiteral("备注"), m_notesEdit);
        layout->addLayout(form);

        auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
        buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("保存"));
        buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("取消"));
        connect(buttons, &QDialogButtonBox::accepted, this, &PetDialog::onAccept);
        connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
        layout->addWidget(buttons);

        if (existing) {
            m_nameEdit->setText(existing->name);
            m_speciesCombo->setCurrentText(existing->species);
            m_breedEdit->setText(existing->breed);
            m_ageSpin->setValue(existing->ageYears);
            m_weightSpin->setValue(existing->weightKg);
            m_notesEdit->setPlainText(existing->notes);
        }
    }

    int savedId() const { return m_pet.id; }

private:
    void onAccept()
    {
        Pet pet = m_pet;
        pet.name = m_nameEdit->text();
        pet.species = m_speciesCombo->currentText();
        pet.breed = m_breedEdit->text();
        pet.ageYears = m_ageSpin->value();
        pet.weightKg = m_weightSpin->value();
        pet.notes = m_notesEdit->toPlainText();
        const ServiceResult result = m_pet.id > 0 ? m_service->update(pet) : m_service->add(pet);
        if (!result.ok) {
            showWarning(this, QStringLiteral("保存失败"), result.error);
            return;
        }
        m_pet.id = result.id;
        accept();
    }

    PetService *m_service = nullptr;
    Pet m_pet;
    QLineEdit *m_nameEdit = nullptr;
    QComboBox *m_speciesCombo = nullptr;
    QLineEdit *m_breedEdit = nullptr;
    QDoubleSpinBox *m_ageSpin = nullptr;
    QDoubleSpinBox *m_weightSpin = nullptr;
    QTextEdit *m_notesEdit = nullptr;
};

PetPage::PetPage(PetService *service, QWidget *parent)
    : QWidget(parent)
    , m_service(service)
    , m_model(new RecordTableModel(this))
{
    // Headers must exist before per-section header resizing is configured.
    m_model->setTable({QStringLiteral("名称"), QStringLiteral("种类"), QStringLiteral("品种"),
                       QStringLiteral("年龄(岁)"), QStringLiteral("体重(kg)"), QStringLiteral("备注")}, {});
    auto *root = new QVBoxLayout(this);
    root->setContentsMargins(18, 16, 18, 16);
    root->setSpacing(12);

    auto *header = new QHBoxLayout;
    auto *title = new QLabel(QStringLiteral("宠物档案管理"), this);
    title->setObjectName(QStringLiteral("pageTitle"));
    auto *subtitle = new QLabel(QStringLiteral("维护宠物基础信息；删除宠物会同时删除其喂养计划，历史喂食记录保留名称快照。"), this);
    subtitle->setObjectName(QStringLiteral("pageSubtitle"));
    header->addWidget(title);
    header->addSpacing(16);
    header->addWidget(subtitle, 1);
    m_countLabel = new QLabel(this);
    m_countLabel->setObjectName(QStringLiteral("hintLabel"));
    header->addWidget(m_countLabel);
    root->addLayout(header);

    auto *toolbar = new QHBoxLayout;
    m_searchEdit = new QLineEdit(this);
    m_searchEdit->setPlaceholderText(QStringLiteral("按名称 / 种类 / 品种查询"));
    m_searchEdit->setClearButtonEnabled(true);
    m_searchEdit->setMaximumWidth(280);
    m_speciesCombo = new QComboBox(this);
    m_speciesCombo->setMinimumWidth(130);
    m_addButton = new QPushButton(QStringLiteral("新增宠物"), this);
    m_addButton->setObjectName(QStringLiteral("primaryButton"));
    m_editButton = new QPushButton(QStringLiteral("编辑"), this);
    m_deleteButton = new QPushButton(QStringLiteral("删除"), this);
    m_deleteButton->setObjectName(QStringLiteral("dangerButton"));
    auto *refreshButton = new QPushButton(QStringLiteral("刷新"), this);
    toolbar->addWidget(new QLabel(QStringLiteral("查询"), this));
    toolbar->addWidget(m_searchEdit);
    toolbar->addWidget(new QLabel(QStringLiteral("种类"), this));
    toolbar->addWidget(m_speciesCombo);
    toolbar->addStretch();
    toolbar->addWidget(refreshButton);
    toolbar->addWidget(m_addButton);
    toolbar->addWidget(m_editButton);
    toolbar->addWidget(m_deleteButton);
    root->addLayout(toolbar);

    m_table = new QTableView(this);
    m_table->setModel(m_model);
    configureTableView(m_table);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Interactive);
    m_table->horizontalHeader()->setSectionResizeMode(5, QHeaderView::Stretch);
    m_table->setColumnWidth(0, 130);
    m_table->setColumnWidth(1, 90);
    m_table->setColumnWidth(2, 120);
    m_table->setColumnWidth(3, 90);
    m_table->setColumnWidth(4, 100);
    root->addWidget(m_table, 1);

    auto *footer = new QLabel(QStringLiteral("档案保存于 SQLite，重启应用后仍可查询。"), this);
    footer->setObjectName(QStringLiteral("hintLabel"));
    root->addWidget(footer);

    connect(m_searchEdit, &QLineEdit::textChanged, this, &PetPage::reload);
    connect(m_speciesCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &PetPage::reload);
    connect(refreshButton, &QPushButton::clicked, this, &PetPage::reload);
    connect(m_addButton, &QPushButton::clicked, this, &PetPage::addPet);
    connect(m_editButton, &QPushButton::clicked, this, &PetPage::editPet);
    connect(m_deleteButton, &QPushButton::clicked, this, &PetPage::removePet);
    connect(m_table->selectionModel(), &QItemSelectionModel::selectionChanged, this, &PetPage::updateButtons);
    connect(m_table, &QTableView::doubleClicked, this, &PetPage::editPet);
    connect(m_service, &PetService::petsChanged, this, &PetPage::reload);

    reload();
}

void PetPage::refreshSpeciesFilter(const QVector<Pet> &allPets)
{
    const QString current = m_speciesCombo->currentText();
    QStringList species;
    for (const Pet &pet : allPets) {
        if (!species.contains(pet.species))
            species << pet.species;
    }
    species.sort();
    species.prepend(QStringLiteral("全部种类"));
    QStringList existing;
    for (int i = 0; i < m_speciesCombo->count(); ++i)
        existing << m_speciesCombo->itemText(i);
    if (existing == species)
        return;
    const QSignalBlocker blocker(m_speciesCombo);
    m_speciesCombo->clear();
    m_speciesCombo->addItems(species);
    const int idx = m_speciesCombo->findText(current);
    m_speciesCombo->setCurrentIndex(idx >= 0 ? idx : 0);
}

void PetPage::reload()
{
    const QVector<Pet> allPets = m_service->list();
    refreshSpeciesFilter(allPets);
    const QVector<Pet> matched = m_service->list(m_searchEdit->text());
    const QString speciesFilter = m_speciesCombo->currentText();
    m_visiblePets.clear();
    QVector<TableRow> rows;
    for (const Pet &pet : matched) {
        if (m_speciesCombo->currentIndex() > 0 && pet.species != speciesFilter)
            continue;
        m_visiblePets.append(pet);
        TableRow row;
        row.id = pet.id;
        row.cells << pet.name << pet.species << (pet.breed.isEmpty() ? QStringLiteral("—") : pet.breed)
                  << QString::number(pet.ageYears, 'f', 1) << QString::number(pet.weightKg, 'f', 2)
                  << (pet.notes.isEmpty() ? QStringLiteral("—") : pet.notes);
        rows.append(row);
    }
    m_model->setTable({QStringLiteral("名称"), QStringLiteral("种类"), QStringLiteral("品种"),
                       QStringLiteral("年龄(岁)"), QStringLiteral("体重(kg)"), QStringLiteral("备注")}, rows);
    m_countLabel->setText(QStringLiteral("共 %1 条档案").arg(rows.size()));
    updateButtons();
}

int PetPage::selectedPetId() const
{
    const QModelIndexList selected = m_table->selectionModel()->selectedRows();
    if (selected.isEmpty())
        return 0;
    return m_model->rowId(selected.first().row()).toInt();
}

void PetPage::updateButtons()
{
    const bool hasSelection = selectedPetId() > 0;
    m_editButton->setEnabled(hasSelection);
    m_deleteButton->setEnabled(hasSelection);
}

void PetPage::addPet()
{
    PetDialog dialog(m_service, nullptr, this);
    if (dialog.exec() == QDialog::Accepted)
        reload();
}

void PetPage::editPet()
{
    const int id = selectedPetId();
    if (id <= 0)
        return;
    Pet pet;
    QString error;
    if (!m_service->get(id, &pet, &error)) {
        showWarning(this, QStringLiteral("读取失败"), error);
        return;
    }
    PetDialog dialog(m_service, &pet, this);
    if (dialog.exec() == QDialog::Accepted)
        reload();
}

void PetPage::removePet()
{
    const int id = selectedPetId();
    if (id <= 0)
        return;
    Pet pet;
    if (!m_service->get(id, &pet))
        return;
    if (!askConfirm(this, QStringLiteral("删除宠物档案"),
                    QStringLiteral("确定删除「%1」吗？\n该宠物的喂养计划会一并删除；历史喂食记录和报警记录会保留宠物名称快照。").arg(pet.name)))
        return;
    const ServiceResult result = m_service->remove(id);
    if (!result.ok) {
        showWarning(this, QStringLiteral("删除失败"), result.error);
        return;
    }
    reload();
}

} // namespace smartpet
