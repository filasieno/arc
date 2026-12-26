#pragma once

#include "ecs/comp.hpp"
#include "ecs/entity.hpp"

namespace pe {

template<TypeID T>
Status entity_init(Entity<T>* entity, Arena* arena) noexcept {
    if (entity == nullptr || arena == nullptr) return Status::BadArg;
    mem_set(entity, 0, sizeof(Entity<T>));
    entity->arena = arena;
    entity->free = id_none();
    return Status::Ok;
}

template<TypeID T>
Status entity_grow(Entity<T>* entity, U32 new_cap) noexcept {
    if (entity == nullptr || entity->arena == nullptr) return Status::BadArg;
    if (new_cap <= entity->cap) return Status::Ok;
    if (new_cap > id_index_none()) return Status::Full;
    EntitySlot* next = static_cast<EntitySlot*>(arena_alloc(entity->arena, sizeof(EntitySlot) * new_cap, alignof(EntitySlot)));
    if (next == nullptr) return Status::Full;
    mem_set(next, 0, sizeof(EntitySlot) * new_cap);
    if (entity->slot != nullptr && entity->cap != 0) mem_copy(next, entity->slot, sizeof(EntitySlot) * entity->cap);
    entity->slot = next;
    entity->cap = new_cap;
    return Status::Ok;
}

template<TypeID T>
T entity_alloc(Entity<T>* entity) noexcept {
    if (entity == nullptr || entity->arena == nullptr) return T{};
    U32 index = id_none();
    U32 gen = 1u;
    if (entity->free != id_none()) {
        index = entity->free;
        if (index >= entity->count || entity->slot == nullptr) return T{};
        U32 bits = entity->slot[index].bits;
        entity->free = slot_payload(bits);
        gen = slot_generation(bits) + 1u;
        if (gen > slot_gen_mask()) gen = 1u;
    } else {
        if (entity->count >= entity->cap) {
            if (entity_grow(entity, entity_next_cap(entity->cap)) != Status::Ok) return T{};
        }
        index = entity->count;
        entity->count += 1;
        gen = 1u;
    }
    entity->slot[index].bits = slot_make_used(gen);
    entity->live += 1;
    return id_pack<T>(index, gen);
}

template<TypeID T>
Status entity_free(Entity<T>* entity, T id) noexcept {
    if (!entity_live(entity, id)) return Status::BadArg;
    U32 index = id_index(id);
    U32 gen = slot_generation(entity->slot[index].bits) + 1u;
    if (gen > slot_gen_mask()) gen = 1u;
    entity->slot[index].bits = slot_make_free(gen, entity->free);
    entity->free = index;
    entity->live -= 1;
    return Status::Ok;
}

template<TypeID T>
Bool entity_live(const Entity<T>* entity, T id) noexcept {
    if (entity == nullptr || entity->slot == nullptr || is_invalid(id)) return false;
    U32 index = id_index(id);
    if (index >= entity->count) return false;
    U32 bits = entity->slot[index].bits;
    if (slot_is_free(bits)) return false;
#if defined(PE_DEBUG)
    if (get_generation(id) != slot_generation(bits)) return false;
#endif
    return true;
}

template<TypeID T>
U32 entity_generation(const Entity<T>* entity, U32 index) noexcept {
    if (entity == nullptr || entity->slot == nullptr || index >= entity->count) return 0;
    return slot_generation(entity->slot[index].bits);
}

template<TypeID T>
T entity_handle(const Entity<T>* entity, U32 index) noexcept {
    if (entity == nullptr || entity->slot == nullptr || index >= entity->count) return T{};
    U32 bits = entity->slot[index].bits;
    if (slot_is_free(bits)) return T{};
    return id_pack<T>(index, slot_generation(bits));
}

} // namespace pe
