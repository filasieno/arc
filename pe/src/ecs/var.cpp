#include "ecs/var_impl.hpp"

namespace pe {

enum class VarSmokeEnum : U8 { A = 0 };

U32 bitsize(VarSmokeEnum) noexcept { return 1u; }


Status var_init(VarEntity* entity, Arena* arena) noexcept {
    if (entity == nullptr || arena == nullptr) return Status::BadArg;
    mem_set(entity, 0, sizeof(VarEntity));
    if (entity_init(&entity->ids, arena) != Status::Ok) return Status::BadArg;
    entity->record = nullptr;
    entity->cap = 0;
    return Status::Ok;
}

Status var_grow(VarEntity* entity, U32 new_cap) noexcept {
    if (entity == nullptr || entity->ids.arena == nullptr) return Status::BadArg;
    if (new_cap <= entity->cap) return Status::Ok;
    if (entity_grow(&entity->ids, new_cap) != Status::Ok) return Status::Full;
    U64* next = static_cast<U64*>(arena_alloc(entity->ids.arena, sizeof(U64) * new_cap, 8));
    if (next == nullptr) return Status::Full;
    mem_set(next, 0, sizeof(U64) * new_cap);
    if (entity->record != nullptr && entity->cap != 0) mem_copy(next, entity->record, sizeof(U64) * entity->cap);
    entity->record = next;
    entity->cap = new_cap;
    return Status::Ok;
}

Id var_alloc(VarEntity* entity) noexcept {
    if (entity == nullptr) return Id{};
    if (entity->ids.count >= entity->cap) {
        if (var_grow(entity, entity_next_cap(entity->cap)) != Status::Ok) return Id{};
    }
    Id id = entity_alloc(&entity->ids);
    if (is_invalid(id)) return Id{};
    entity->record[id_index(id)] = 0;
    return id;
}

Status var_free(VarEntity* entity, Id id) noexcept {
    if (!var_live(entity, id)) return Status::BadArg;
    entity->record[id_index(id)] = 0;
    return entity_free(&entity->ids, id);
}

Bool var_live(const VarEntity* entity, Id id) noexcept {
    return entity != nullptr && entity_live(&entity->ids, id);
}

U64 var_record(const VarEntity* entity, Id id) noexcept {
    if (!var_live(entity, id) || entity->record == nullptr) return 0;
    return entity->record[id_index(id)];
}

Status var_set_record(VarEntity* entity, Id id, U64 record) noexcept {
    if (!var_live(entity, id) || entity->record == nullptr) return Status::BadArg;
    entity->record[id_index(id)] = record;
    return Status::Ok;
}

template VarSmokeEnum var_get_enum<VarSmokeEnum>(const VarEntity* entity, Id id, U32 shift) noexcept;
template Status var_set_enum<VarSmokeEnum>(VarEntity* entity, Id id, U32 shift, VarSmokeEnum value) noexcept;

} // namespace pe
