#include "pet_service.h"

#include <cmath>

namespace smartpet {

PetService::PetService(PetRepository *repository, QObject *parent)
    : QObject(parent)
    , m_repository(repository)
{
}

QVector<Pet> PetService::list(const QString &keyword) const
{
    return m_repository->list(keyword);
}

bool PetService::get(int id, Pet *out, QString *error) const
{
    return m_repository->get(id, out, error);
}

bool PetService::validate(Pet *pet, QString *error)
{
    const auto fail = [error](const QString &message) {
        if (error)
            *error = message;
        return false;
    };
    pet->name = pet->name.trimmed();
    pet->species = pet->species.trimmed();
    pet->breed = pet->breed.trimmed();
    pet->notes = pet->notes.trimmed();
    if (pet->name.isEmpty())
        return fail(QStringLiteral("宠物名称不能为空"));
    if (pet->name.size() > 30)
        return fail(QStringLiteral("宠物名称不能超过 30 个字符"));
    if (pet->species.isEmpty())
        return fail(QStringLiteral("宠物种类不能为空"));
    if (pet->species.size() > 20)
        return fail(QStringLiteral("宠物种类不能超过 20 个字符"));
    if (pet->breed.size() > 30)
        return fail(QStringLiteral("品种不能超过 30 个字符"));
    if (!std::isfinite(pet->ageYears) || pet->ageYears < 0.0 || pet->ageYears > 50.0)
        return fail(QStringLiteral("年龄必须在 0 到 50 岁之间"));
    if (!std::isfinite(pet->weightKg) || pet->weightKg < 0.1 || pet->weightKg > 100.0)
        return fail(QStringLiteral("体重必须在 0.1 到 100 kg 之间"));
    if (pet->notes.size() > 300)
        return fail(QStringLiteral("备注不能超过 300 个字符"));
    return true;
}

ServiceResult PetService::add(Pet pet)
{
    QString error;
    if (!validate(&pet, &error))
        return ServiceResult::failure(error);
    const int id = m_repository->add(pet, &error);
    if (id <= 0)
        return ServiceResult::failure(error.isEmpty() ? QStringLiteral("新增宠物失败") : error);
    emit petsChanged();
    return ServiceResult::success(id);
}

ServiceResult PetService::update(Pet pet)
{
    QString error;
    if (pet.id <= 0)
        return ServiceResult::failure(QStringLiteral("宠物档案 ID 无效"));
    if (!validate(&pet, &error))
        return ServiceResult::failure(error);
    if (!m_repository->update(pet, &error))
        return ServiceResult::failure(error);
    emit petsChanged();
    return ServiceResult::success(pet.id);
}

ServiceResult PetService::remove(int id)
{
    QString error;
    if (!m_repository->remove(id, &error))
        return ServiceResult::failure(error);
    emit petsChanged();
    return ServiceResult::success(id);
}

} // namespace smartpet
