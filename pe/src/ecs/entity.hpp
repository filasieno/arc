#pragma once

#include "ecs/arena.hpp"
#include "ecs/id.hpp"

namespace pe {

struct EntitySlot {
    U32 bits;
};

template<TypeID T>
struct Entity {
    EcsArena* arena;
    U32 slot;
    U32 count;
    U32 cap;
    U32 live;
    U32 free;
    EcsStats stats;
};

constexpr U32 slot_free_bit() noexcept { return 0x80000000u; }
constexpr U32 slot_gen_shift() noexcept { return 24u; }
constexpr U32 slot_gen_mask() noexcept { return 0x7fu; }
constexpr U32 slot_payload_mask() noexcept { return 0x00ffffffu; }

U32 slot_make_free(U32 gen, U32 next) noexcept;
U32 slot_make_used(U32 gen) noexcept;
Bool slot_is_free(U32 bits) noexcept;
U32 slot_generation(U32 bits) noexcept;
U32 slot_payload(U32 bits) noexcept;
U32 entity_next_cap(U32 cap) noexcept;

template<TypeID T>
EntitySlot* entity_slots(Entity<T>* entity) noexcept;

template<TypeID T>
const EntitySlot* entity_slots(const Entity<T>* entity) noexcept;

template<TypeID T>
Status entity_init(Entity<T>* entity, EcsArena* arena) noexcept;

template<TypeID T>
Status entity_grow(Entity<T>* entity, U32 new_cap) noexcept;

template<TypeID T>
T entity_alloc(Entity<T>* entity) noexcept;

template<TypeID T>
Status entity_free(Entity<T>* entity, T id) noexcept;

template<TypeID T>
Bool entity_live(const Entity<T>* entity, T id) noexcept;

template<TypeID T>
U32 entity_generation(const Entity<T>* entity, U32 index) noexcept;

template<TypeID T>
T entity_handle(const Entity<T>* entity, U32 index) noexcept;

template<TypeID T>
Bool entity_stats_ok(const Entity<T>* entity) noexcept;

inline U32 slot_make_free(U32 gen, U32 next) noexcept { return slot_free_bit() | ((gen & slot_gen_mask()) << slot_gen_shift()) | (next & slot_payload_mask()); }
inline U32 slot_make_used(U32 gen) noexcept { return ((gen & slot_gen_mask()) << slot_gen_shift()); }
inline Bool slot_is_free(U32 bits) noexcept { return (bits & slot_free_bit()) != 0; }
inline U32 slot_generation(U32 bits) noexcept { return (bits >> slot_gen_shift()) & slot_gen_mask(); }
inline U32 slot_payload(U32 bits) noexcept { return bits & slot_payload_mask(); }
inline U32 entity_next_cap(U32 cap) noexcept { return cap == 0 ? 8u : cap * 2u; }

} // namespace pe

#include "ecs/entity_impl.hpp"
