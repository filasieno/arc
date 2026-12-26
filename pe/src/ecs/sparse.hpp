#pragma once

#include "ecs/arena.hpp"
#include "ecs/id.hpp"

namespace pe {

template<typename T>
struct SparseComp {
    U32 key;
    U32 val;
    U32 cap;
    U32 count;
    EcsStats stats;
};

template<typename T>
U32* sparse_keys(SparseComp<T>* comp, EcsArena* arena) noexcept;

template<typename T>
T* sparse_vals(SparseComp<T>* comp, EcsArena* arena) noexcept;

template<typename T>
const U32* sparse_keys(const SparseComp<T>* comp, const EcsArena* arena) noexcept;

template<typename T>
const T* sparse_vals(const SparseComp<T>* comp, const EcsArena* arena) noexcept;

template<typename T>
Status sparse_init(SparseComp<T>* comp) noexcept;

template<typename T>
Status sparse_grow(SparseComp<T>* comp, EcsArena* arena, U32 new_cap) noexcept;

template<typename T>
Bool sparse_has(const SparseComp<T>* comp, const EcsArena* arena, U32 key) noexcept;

template<typename T>
T sparse_get(const SparseComp<T>* comp, const EcsArena* arena, U32 key, T fallback) noexcept;

template<typename T>
Status sparse_set(SparseComp<T>* comp, EcsArena* arena, U32 key, T value) noexcept;

template<typename T>
Status sparse_del(SparseComp<T>* comp, EcsArena* arena, U32 key) noexcept;

template<typename T>
Bool sparse_stats_ok(const SparseComp<T>* comp, const EcsArena* arena) noexcept;

} // namespace pe

#include "ecs/sparse_impl.hpp"
