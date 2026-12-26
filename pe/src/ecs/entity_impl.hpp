#pragma once

#include "ecs/entity.hpp"
#include "pe/mem.hpp"

namespace pe {

template<TypeID T>
EntitySlot* entity_slots(Entity<T>* entity) noexcept {
    if (entity == nullptr || entity->arena == nullptr || entity->cap == 0) return nullptr;
    return static_cast<EntitySlot*>(ecs_arena_at(entity->arena, entity->slot));
}

template<TypeID T>
const EntitySlot* entity_slots(const Entity<T>* entity) noexcept {
    if (entity == nullptr || entity->arena == nullptr || entity->cap == 0) return nullptr;
    return static_cast<const EntitySlot*>(ecs_arena_at(entity->arena, entity->slot));
}

template<TypeID T>
Status entity_init(Entity<T>* entity, EcsArena* arena) noexcept {
    if (entity == nullptr || arena == nullptr || arena->ptr == nullptr) return Status::BadArg;
    mem_set(entity, 0, sizeof(Entity<T>));
    entity->arena = arena;
    entity->slot = id_none();
    entity->free = id_index_none();
    return Status::Ok;
}

template<TypeID T>
Status entity_grow(Entity<T>* entity, U32 new_cap) noexcept {
    if (entity == nullptr || entity->arena == nullptr) return Status::BadArg;
    if (new_cap <= entity->cap) return Status::Ok;
    if (new_cap > id_index_none()) return Status::Full;
    U32 off = ecs_arena_alloc(entity->arena, sizeof(EntitySlot) * new_cap, alignof(EntitySlot));
    if (off == id_none()) return Status::Full;
    EntitySlot* next = static_cast<EntitySlot*>(ecs_arena_at(entity->arena, off));
    if (next == nullptr) return Status::Full;
    const EntitySlot* prev = entity_slots(entity);
    if (prev != nullptr && entity->cap != 0) mem_copy(next, prev, sizeof(EntitySlot) * entity->cap);
    entity->slot = off;
    entity->cap = new_cap;
    return Status::Ok;
}

template<TypeID T>
T entity_alloc(Entity<T>* entity) noexcept {
    if (entity == nullptr || entity->arena == nullptr) return T{};
    U32 index = id_none();
    U32 gen = 1u;
    if (entity->free != id_index_none()) {
        index = entity->free;
        EntitySlot* slots = entity_slots(entity);
        if (slots == nullptr || index >= entity->count) return T{};
        U32 bits = slots[index].bits;
        entity->free = slot_payload(bits);
        gen = slot_generation(bits) + 1u;
        if (gen == 0 || gen > slot_gen_mask()) gen = 1u;
        slots[index].bits = slot_make_used(gen);
        if (entity->stats.free != 0) entity->stats.free -= 1;
    } else {
        if (entity->count >= entity->cap) {
            if (entity_grow(entity, entity_next_cap(entity->cap)) != Status::Ok) return T{};
        }
        EntitySlot* slots = entity_slots(entity);
        if (slots == nullptr) return T{};
        index = entity->count;
        entity->count += 1;
        gen = 1u;
        slots[index].bits = slot_make_used(gen);
    }
    entity->live += 1;
    entity->stats.live = entity->live;
    entity->stats.used = entity->count;
    entity->stats.free = entity->count - entity->live;
    entity->stats.allocs += 1;
    return id_pack<T>(index, gen);
}

template<TypeID T>
Status entity_free(Entity<T>* entity, T id) noexcept {
    if (!entity_live(entity, id)) return Status::BadArg;
    EntitySlot* slots = entity_slots(entity);
    if (slots == nullptr) return Status::BadArg;
    U32 index = id_index(id);
    U32 gen = slot_generation(slots[index].bits) + 1u;
    if (gen == 0 || gen > slot_gen_mask()) gen = 1u;
    slots[index].bits = slot_make_free(gen, entity->free);
    entity->free = index;
    entity->live -= 1;
    entity->stats.live = entity->live;
    entity->stats.free = entity->count - entity->live;
    entity->stats.releases += 1;
    return Status::Ok;
}

template<TypeID T>
Bool entity_live(const Entity<T>* entity, T id) noexcept {
    if (entity == nullptr || is_invalid(id)) return false;
    const EntitySlot* slots = entity_slots(entity);
    if (slots == nullptr) return false;
    U32 index = id_index(id);
    if (index >= entity->count) return false;
    U32 bits = slots[index].bits;
    if (slot_is_free(bits)) return false;
#if defined(PE_DEBUG)
    if (get_generation(id) != slot_generation(bits)) return false;
#endif
    return true;
}

template<TypeID T>
U32 entity_generation(const Entity<T>* entity, U32 index) noexcept {
    const EntitySlot* slots = entity_slots(entity);
    if (slots == nullptr || index >= entity->count) return 0;
    return slot_generation(slots[index].bits);
}

template<TypeID T>
T entity_handle(const Entity<T>* entity, U32 index) noexcept {
    const EntitySlot* slots = entity_slots(entity);
    if (slots == nullptr || index >= entity->count) return T{};
    U32 bits = slots[index].bits;
    if (slot_is_free(bits)) return T{};
    return id_pack<T>(index, slot_generation(bits));
}

template<TypeID T>
Bool entity_stats_ok(const Entity<T>* entity) noexcept {
    if (entity == nullptr) return false;
    if (!ecs_stats_ok(entity->stats)) return false;
    if (entity->stats.live != entity->live) return false;
    if (entity->stats.used != entity->count) return false;
    if (entity->stats.free != entity->count - entity->live) return false;
    return true;
}

} // namespace pe
