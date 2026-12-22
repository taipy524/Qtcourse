#pragma once

#include "pet_repository.h"

#include <QObject>

namespace smartpet {

class PetService : public QObject
{
    Q_OBJECT
public:
    explicit PetService(PetRepository *repository, QObject *parent = nullptr);

    QVector<Pet> list(const QString &keyword = QString()) const;
    bool get(int id, Pet *out, QString *error = nullptr) const;
    ServiceResult add(Pet pet);
    ServiceResult update(Pet pet);
    ServiceResult remove(int id);

    static bool validate(Pet *pet, QString *error);

signals:
    void petsChanged();

private:
    PetRepository *m_repository = nullptr;
};

} // namespace smartpet
