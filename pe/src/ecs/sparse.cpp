#include "ecs/sparse.hpp"
#include "ecs/sparse_impl.hpp"
#include "ecs/multi.hpp"

namespace pe {

template U32* sparse_keys<U32>(SparseComp<U32>* comp, EcsArena* arena) noexcept;
template U32* sparse_vals<U32>(SparseComp<U32>* comp, EcsArena* arena) noexcept;
template const U32* sparse_keys<U32>(const SparseComp<U32>* comp, const EcsArena* arena) noexcept;
template const U32* sparse_vals<U32>(const SparseComp<U32>* comp, const EcsArena* arena) noexcept;
template Status sparse_init<U32>(SparseComp<U32>* comp) noexcept;
template Status sparse_grow<U32>(SparseComp<U32>* comp, EcsArena* arena, U32 new_cap) noexcept;
template Bool sparse_has<U32>(const SparseComp<U32>* comp, const EcsArena* arena, U32 key) noexcept;
template U32 sparse_get<U32>(const SparseComp<U32>* comp, const EcsArena* arena, U32 key, U32 fallback) noexcept;
template Status sparse_set<U32>(SparseComp<U32>* comp, EcsArena* arena, U32 key, U32 value) noexcept;
template Status sparse_del<U32>(SparseComp<U32>* comp, EcsArena* arena, U32 key) noexcept;
template Bool sparse_stats_ok<U32>(const SparseComp<U32>* comp, const EcsArena* arena) noexcept;

template U32* sparse_keys<MultiHead>(SparseComp<MultiHead>* comp, EcsArena* arena) noexcept;
template MultiHead* sparse_vals<MultiHead>(SparseComp<MultiHead>* comp, EcsArena* arena) noexcept;
template const U32* sparse_keys<MultiHead>(const SparseComp<MultiHead>* comp, const EcsArena* arena) noexcept;
template const MultiHead* sparse_vals<MultiHead>(const SparseComp<MultiHead>* comp, const EcsArena* arena) noexcept;
template Status sparse_init<MultiHead>(SparseComp<MultiHead>* comp) noexcept;
template Status sparse_grow<MultiHead>(SparseComp<MultiHead>* comp, EcsArena* arena, U32 new_cap) noexcept;
template Bool sparse_has<MultiHead>(const SparseComp<MultiHead>* comp, const EcsArena* arena, U32 key) noexcept;
template MultiHead sparse_get<MultiHead>(const SparseComp<MultiHead>* comp, const EcsArena* arena, U32 key, MultiHead fallback) noexcept;
template Status sparse_set<MultiHead>(SparseComp<MultiHead>* comp, EcsArena* arena, U32 key, MultiHead value) noexcept;
template Status sparse_del<MultiHead>(SparseComp<MultiHead>* comp, EcsArena* arena, U32 key) noexcept;
template Bool sparse_stats_ok<MultiHead>(const SparseComp<MultiHead>* comp, const EcsArena* arena) noexcept;

} // namespace pe
