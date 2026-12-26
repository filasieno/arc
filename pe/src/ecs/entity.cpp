#include "ecs/entity_impl.hpp"

namespace pe {

template Status entity_init<Id>(Entity<Id>* entity, Arena* arena) noexcept;
template Status entity_grow<Id>(Entity<Id>* entity, U32 new_cap) noexcept;
template Id entity_alloc<Id>(Entity<Id>* entity) noexcept;
template Status entity_free<Id>(Entity<Id>* entity, Id id) noexcept;
template Bool entity_live<Id>(const Entity<Id>* entity, Id id) noexcept;
template U32 entity_generation<Id>(const Entity<Id>* entity, U32 index) noexcept;
template Id entity_handle<Id>(const Entity<Id>* entity, U32 index) noexcept;

} // namespace pe
