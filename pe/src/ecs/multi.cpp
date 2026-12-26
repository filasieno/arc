#include "ecs/multi.hpp"
#include "ecs/multi_impl.hpp"

namespace pe {

template Status multi_init<Id, Id>(MultiComp<Id, Id>* multi, EcsArena* arena) noexcept;
template U32 multi_count<Id, Id>(const MultiComp<Id, Id>* multi, Id parent) noexcept;
template Status multi_get<Id, Id>(const MultiComp<Id, Id>* multi, Id parent, U32 index, Id* out) noexcept;
template Id multi_at<Id, Id>(const MultiComp<Id, Id>* multi, Id parent, U32 index) noexcept;
template Status multi_insert<Id, Id>(MultiComp<Id, Id>* multi, Id parent, U32 index, Id child) noexcept;
template Status multi_push<Id, Id>(MultiComp<Id, Id>* multi, Id parent, Id child) noexcept;
template Status multi_remove<Id, Id>(MultiComp<Id, Id>* multi, Id parent, U32 index) noexcept;
template Status multi_set<Id, Id>(MultiComp<Id, Id>* multi, Id parent, U32 index, Id child) noexcept;
template Status multi_clear<Id, Id>(MultiComp<Id, Id>* multi, Id parent) noexcept;
template Bool multi_check<Id, Id>(const MultiComp<Id, Id>* multi, Id parent) noexcept;
template MultiStats multi_slab_stats<Id, Id>(const MultiComp<Id, Id>* multi, U32 kind) noexcept;
template Bool multi_stats_ok<Id, Id>(const MultiComp<Id, Id>* multi) noexcept;

} // namespace pe
