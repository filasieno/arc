#pragma once

#include "ecs/comp_impl.hpp"
#include "ecs/entity_impl.hpp"
#include "ecs/var.hpp"

namespace pe {

template<BitEnum E>
E var_get_enum(const VarEntity* entity, Id id, U32 shift) noexcept {
    U32 width = bitsize(E{});
    return static_cast<E>(var_get_bits(var_record(entity, id), shift, width));
}

template<BitEnum E>
Status var_set_enum(VarEntity* entity, Id id, U32 shift, E value) noexcept {
    if (!var_live(entity, id)) return Status::BadArg;
    U32 width = bitsize(value);
    if (width == 0 || shift + width > 64u) return Status::BadArg;
    U32 index = id_index(id);
    entity->record[index] = var_set_bits(entity->record[index], shift, width, static_cast<U64>(value));
    return Status::Ok;
}

} // namespace pe
