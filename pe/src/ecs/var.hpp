#pragma once

#include "ecs/entity.hpp"
#include "ecs/id.hpp"

namespace pe {

struct VarEntity {
    Entity<Id> ids;
    U32 record;
    U32 cap;
    EcsStats stats;
};

U64* var_records(VarEntity* entity) noexcept;
const U64* var_records(const VarEntity* entity) noexcept;
Status var_init(VarEntity* entity, EcsArena* arena) noexcept;
Status var_grow(VarEntity* entity, U32 new_cap) noexcept;
Id var_alloc(VarEntity* entity) noexcept;
Status var_free(VarEntity* entity, Id id) noexcept;
Bool var_live(const VarEntity* entity, Id id) noexcept;
U64 var_record(const VarEntity* entity, Id id) noexcept;
Status var_set_record(VarEntity* entity, Id id, U64 record) noexcept;
Bool var_stats_ok(const VarEntity* entity) noexcept;
U64 var_get_bits(U64 record, U32 shift, U32 width) noexcept;
U64 var_set_bits(U64 record, U32 shift, U32 width, U64 value) noexcept;

template<BitEnum E>
E var_get_enum(const VarEntity* entity, Id id, U32 shift) noexcept;

template<BitEnum E>
Status var_set_enum(VarEntity* entity, Id id, U32 shift, E value) noexcept;

inline U64 var_get_bits(U64 record, U32 shift, U32 width) noexcept {
    if (width == 0 || shift >= 64u || width > 64u || shift + width > 64u) return 0;
    U64 mask = width == 64u ? ~0ull : ((1ull << width) - 1ull);
    return (record >> shift) & mask;
}

inline U64 var_set_bits(U64 record, U32 shift, U32 width, U64 value) noexcept {
    if (width == 0 || shift >= 64u || width > 64u || shift + width > 64u) return record;
    U64 mask = width == 64u ? ~0ull : ((1ull << width) - 1ull);
    record &= ~(mask << shift);
    record |= (value & mask) << shift;
    return record;
}

} // namespace pe

#include "ecs/var_impl.hpp"
