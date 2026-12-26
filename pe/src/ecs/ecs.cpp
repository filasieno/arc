#include "ecs/ecs.hpp"

namespace pe {

enum class SmokeEnum : U8 { A = 0, B = 1 };

U32 bitsize(SmokeEnum) noexcept { return 1u; }

template SmokeEnum var_get_enum<SmokeEnum>(const VarEntity* entity, Id id, U32 shift) noexcept;
template Status var_set_enum<SmokeEnum>(VarEntity* entity, Id id, U32 shift, SmokeEnum value) noexcept;

static Status ecs_smoke(Arena* arena) noexcept {
    Entity<Id> ids{};
    if (entity_init(&ids, arena) != Status::Ok) return Status::BadArg;
    Id a = entity_alloc(&ids);
    if (!entity_live(&ids, a)) return Status::BadArg;
    Comp<U32> dense{};
    if (comp_init(&dense) != Status::Ok) return Status::BadArg;
    if (comp_grow(&dense, arena, 8) != Status::Ok) return Status::Full;
    comp_set(&dense, 0, 7u);
    if (comp_get(&dense, 0) != 7u) return Status::BadArg;
    SparseComp<U32> sparse{};
    if (sparse_init(&sparse) != Status::Ok) return Status::BadArg;
    if (sparse_set(&sparse, arena, 1u, 9u) != Status::Ok) return Status::Full;
    if (sparse_get(&sparse, 1u, 0u) != 9u) return Status::BadArg;
    VarEntity vars{};
    if (var_init(&vars, arena) != Status::Ok) return Status::BadArg;
    Id v = var_alloc(&vars);
    if (var_set_enum(&vars, v, 0, SmokeEnum::B) != Status::Ok) return Status::BadArg;
    if (var_get_enum<SmokeEnum>(&vars, v, 0) != SmokeEnum::B) return Status::BadArg;
    MultiComp<Id, Id> multi{};
    if (multi_init(&multi, arena) != Status::Ok) return Status::BadArg;
    if (multi_push(&multi, a, a) != Status::Ok) return Status::Full;
    if (multi_count(&multi, a) != 1u) return Status::BadArg;
    for (U32 i = 0; i < 40u; ++i) {
        Id child = entity_alloc(&ids);
        if (multi_push(&multi, a, child) != Status::Ok) return Status::Full;
    }
    if (multi_count(&multi, a) != 41u) return Status::BadArg;
    if (id_index(multi_at(&multi, a, 40u)) == id_none()) return Status::BadArg;
    if (entity_free(&ids, a) != Status::Ok) return Status::BadArg;
    Id reused = entity_alloc(&ids);
    if (is_invalid(reused) || id_index(reused) != id_index(a)) return Status::BadArg;
    if (get_generation(reused) == get_generation(a)) return Status::BadArg;
    return Status::Ok;
}

Status ecs_compile_smoke(Arena* arena) noexcept { return ecs_smoke(arena); }

} // namespace pe
