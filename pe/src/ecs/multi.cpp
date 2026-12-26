#include "ecs/multi_impl.hpp"

namespace pe {

template Status multi_init<Id, Id>(MultiComp<Id, Id>* multi, Arena* arena) noexcept;
template U32 multi_count<Id, Id>(const MultiComp<Id, Id>* multi, Id parent) noexcept;
template Id multi_at<Id, Id>(const MultiComp<Id, Id>* multi, Id parent, U32 index) noexcept;
template Status multi_push<Id, Id>(MultiComp<Id, Id>* multi, Id parent, Id child) noexcept;
template Status multi_set<Id, Id>(MultiComp<Id, Id>* multi, Id parent, U32 index, Id child) noexcept;
template Status multi_clear<Id, Id>(MultiComp<Id, Id>* multi, Id parent) noexcept;

} // namespace pe
