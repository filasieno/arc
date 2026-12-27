#include "ecs/comp.hpp"
#include "ecs/comp_impl.hpp"

namespace pe {

template U32* comp_data<U32>(Comp<U32>* comp, EcsArena* arena) noexcept;
template const U32* comp_data<U32>(const Comp<U32>* comp, const EcsArena* arena) noexcept;
template Status comp_init<U32>(Comp<U32>* comp) noexcept;
template Status comp_grow<U32>(Comp<U32>* comp, EcsArena* arena, U32 new_cap) noexcept;
template U32 comp_get<U32>(const Comp<U32>* comp, const EcsArena* arena, U32 index) noexcept;
template Void comp_set<U32>(Comp<U32>* comp, EcsArena* arena, U32 index, U32 value) noexcept;
template Bool comp_stats_ok<U32>(const Comp<U32>* comp) noexcept;

} // namespace pe
