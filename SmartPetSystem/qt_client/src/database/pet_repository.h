#pragma once

#include "database.h"
#include "domain.h"

namespace smartpet {

class PetRepository
{
public:
    explicit PetRepository(DatabaseManager *db);

    QVector<Pet> list(const QString &keyword = QString(), QString *error = nullptr) const;
    bool get(int id, Pet *out, QString *error = nullptr) const;
    int add(const Pet &pet, QString *error = nullptr);
    bool update(const Pet &pet, QString *error = nullptr);
    bool remove(int id, QString *error = nullptr);

private:
    DatabaseManager *m_db = nullptr;
};

} // namespace smartpet
