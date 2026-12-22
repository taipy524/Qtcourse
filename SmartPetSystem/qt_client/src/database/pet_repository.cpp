#include "pet_repository.h"

#include "time_utils.h"

#include <QSqlError>
#include <QSqlQuery>
#include <QVariant>

namespace smartpet {

static Pet readPet(const QSqlQuery &query)
{
    Pet pet;
    pet.id = query.value(0).toInt();
    pet.name = query.value(1).toString();
    pet.species = query.value(2).toString();
    pet.breed = query.value(3).toString();
    pet.ageYears = query.value(4).toDouble();
    pet.weightKg = query.value(5).toDouble();
    pet.notes = query.value(6).toString();
    pet.createdAt = query.value(7).toString();
    pet.updatedAt = query.value(8).toString();
    return pet;
}

PetRepository::PetRepository(DatabaseManager *db)
    : m_db(db)
{
}

QVector<Pet> PetRepository::list(const QString &keyword, QString *error) const
{
    QVector<Pet> pets;
    QSqlQuery query(m_db->database());
    const QString trimmed = keyword.trimmed();
    if (trimmed.isEmpty()) {
        query.prepare(QStringLiteral("SELECT id, name, species, breed, age_years, weight_kg, notes, created_at, updated_at "
                                     "FROM pet_info ORDER BY id DESC"));
    } else {
        query.prepare(QStringLiteral("SELECT id, name, species, breed, age_years, weight_kg, notes, created_at, updated_at "
                                     "FROM pet_info WHERE name LIKE ? OR species LIKE ? OR breed LIKE ? ORDER BY id DESC"));
        const QString pattern = QStringLiteral("%") + trimmed + QStringLiteral("%");
        query.addBindValue(pattern);
        query.addBindValue(pattern);
        query.addBindValue(pattern);
    }
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("PetRepository::list"), message);
        return pets;
    }
    while (query.next())
        pets.append(readPet(query));
    return pets;
}

bool PetRepository::get(int id, Pet *out, QString *error) const
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("SELECT id, name, species, breed, age_years, weight_kg, notes, created_at, updated_at "
                                 "FROM pet_info WHERE id = ?"));
    query.addBindValue(id);
    if (!query.exec()) {
        if (error)
            *error = query.lastError().text();
        return false;
    }
    if (!query.next()) {
        if (error)
            *error = QStringLiteral("宠物档案不存在");
        return false;
    }
    if (out)
        *out = readPet(query);
    return true;
}

int PetRepository::add(const Pet &pet, QString *error)
{
    const QString now = nowUtcIso();
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("INSERT INTO pet_info(name, species, breed, age_years, weight_kg, notes, created_at, updated_at) "
                                 "VALUES(?, ?, COALESCE(?, ''), ?, ?, COALESCE(?, ''), ?, ?)"));
    query.addBindValue(pet.name);
    query.addBindValue(pet.species);
    query.addBindValue(pet.breed);
    query.addBindValue(pet.ageYears);
    query.addBindValue(pet.weightKg);
    query.addBindValue(pet.notes);
    query.addBindValue(now);
    query.addBindValue(now);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("PetRepository::add"), message);
        return 0;
    }
    return query.lastInsertId().toInt();
}

bool PetRepository::update(const Pet &pet, QString *error)
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("UPDATE pet_info SET name = ?, species = ?, breed = COALESCE(?, ''), age_years = ?, weight_kg = ?, notes = COALESCE(?, ''), updated_at = ? "
                                 "WHERE id = ?"));
    query.addBindValue(pet.name);
    query.addBindValue(pet.species);
    query.addBindValue(pet.breed);
    query.addBindValue(pet.ageYears);
    query.addBindValue(pet.weightKg);
    query.addBindValue(pet.notes);
    query.addBindValue(nowUtcIso());
    query.addBindValue(pet.id);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("PetRepository::update"), message);
        return false;
    }
    if (query.numRowsAffected() == 0) {
        if (error)
            *error = QStringLiteral("宠物档案不存在或未修改");
        return false;
    }
    return true;
}

bool PetRepository::remove(int id, QString *error)
{
    QSqlQuery query(m_db->database());
    query.prepare(QStringLiteral("DELETE FROM pet_info WHERE id = ?"));
    query.addBindValue(id);
    if (!query.exec()) {
        const QString message = query.lastError().text();
        if (error)
            *error = message;
        m_db->reportError(QStringLiteral("PetRepository::remove"), message);
        return false;
    }
    if (query.numRowsAffected() == 0) {
        if (error)
            *error = QStringLiteral("宠物档案不存在");
        return false;
    }
    return true;
}

} // namespace smartpet
