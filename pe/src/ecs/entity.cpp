#include "ecs/entity.hpp"
#include "ecs/entity_impl.hpp"

namespace pe {

template EntitySlot* entity_slots<Id>(Entity<Id>* entity) noexcept;
template const EntitySlot* entity_slots<Id>(const Entity<Id>* entity) noexcept;
template Status entity_init<Id>(Entity<Id>* entity, EcsArena* arena) noexcept;
template Status entity_grow<Id>(Entity<Id>* entity, U32 new_cap) noexcept;
template Id entity_alloc<Id>(Entity<Id>* entity) noexcept;
template Status entity_free<Id>(Entity<Id>* entity, Id id) noexcept;
template Bool entity_live<Id>(const Entity<Id>* entity, Id id) noexcept;
template U32 entity_generation<Id>(const Entity<Id>* entity, U32 index) noexcept;
template Id entity_handle<Id>(const Entity<Id>* entity, U32 index) noexcept;
template Bool entity_stats_ok<Id>(const Entity<Id>* entity) noexcept;

} // namespace pe
