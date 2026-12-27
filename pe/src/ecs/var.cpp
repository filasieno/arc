#include "ecs/var_impl.hpp"
#include "pe/mem.hpp"

namespace pe {

U64* var_records(VarEntity* entity) noexcept {
    if (entity == nullptr || entity->ids.arena == nullptr || entity->cap == 0) return nullptr;
    return static_cast<U64*>(ecs_arena_at(entity->ids.arena, entity->record));
}

const U64* var_records(const VarEntity* entity) noexcept {
    if (entity == nullptr || entity->ids.arena == nullptr || entity->cap == 0) return nullptr;
    return static_cast<const U64*>(ecs_arena_at(entity->ids.arena, entity->record));
}

Status var_init(VarEntity* entity, EcsArena* arena) noexcept {
    if (entity == nullptr || arena == nullptr) return Status::BadArg;
    mem_set(entity, 0, sizeof(VarEntity));
    if (entity_init(&entity->ids, arena) != Status::Ok) return Status::BadArg;
    entity->record = id_none();
    entity->cap = 0;
    entity->stats = EcsStats{};
    return Status::Ok;
}

Status var_grow(VarEntity* entity, U32 new_cap) noexcept {
    if (entity == nullptr || entity->ids.arena == nullptr) return Status::BadArg;
    if (new_cap <= entity->cap) return Status::Ok;
    if (entity_grow(&entity->ids, new_cap) != Status::Ok) return Status::Full;
    U32 off = ecs_arena_alloc(entity->ids.arena, sizeof(U64) * new_cap, 8);
    if (off == id_none()) return Status::Full;
    U64* next = static_cast<U64*>(ecs_arena_at(entity->ids.arena, off));
    if (next == nullptr) return Status::Full;
    const U64* prev = var_records(entity);
    if (prev != nullptr && entity->cap != 0) mem_copy(next, prev, sizeof(U64) * entity->cap);
    entity->record = off;
    entity->cap = new_cap;
    return Status::Ok;
}

Id var_alloc(VarEntity* entity) noexcept {
    if (entity == nullptr) return Id{};
    if (entity->ids.free == id_index_none() && entity->ids.count >= entity->cap) {
        if (var_grow(entity, entity_next_cap(entity->cap)) != Status::Ok) return Id{};
    }
    Id id = entity_alloc(&entity->ids);
    if (is_invalid(id)) return Id{};
    U64* records = var_records(entity);
    if (records == nullptr) return Id{};
    records[id_index(id)] = 0;
    entity->stats = entity->ids.stats;
    return id;
}

Status var_free(VarEntity* entity, Id id) noexcept {
    if (!var_live(entity, id)) return Status::BadArg;
    U64* records = var_records(entity);
    if (records != nullptr) records[id_index(id)] = 0;
    Status st = entity_free(&entity->ids, id);
    entity->stats = entity->ids.stats;
    return st;
}

Bool var_live(const VarEntity* entity, Id id) noexcept {
    return entity != nullptr && entity_live(&entity->ids, id);
}

U64 var_record(const VarEntity* entity, Id id) noexcept {
    const U64* records = var_records(entity);
    if (!var_live(entity, id) || records == nullptr) return 0;
    return records[id_index(id)];
}

Bool var_stats_ok(const VarEntity* entity) noexcept {
    if (entity == nullptr) return false;
    if (!entity_stats_ok(&entity->ids)) return false;
    if (!ecs_stats_ok(entity->stats)) return false;
    return entity->stats.live == entity->ids.stats.live && entity->stats.releases == entity->ids.stats.releases;
}

Status var_set_record(VarEntity* entity, Id id, U64 record) noexcept {
    U64* records = var_records(entity);
    if (!var_live(entity, id) || records == nullptr) return Status::BadArg;
    records[id_index(id)] = record;
    return Status::Ok;
}

} // namespace pe
