#pragma once

#include "ecs/id.hpp"
#include "pe/mem.hpp"

namespace pe {

template<typename T>
struct SparseComp {
    U32* key;
    T* val;
    U32 cap;
    U32 count;
};

template<typename T>
Status sparse_init(SparseComp<T>* comp) noexcept;

template<typename T>
Status sparse_grow(SparseComp<T>* comp, Arena* arena, U32 new_cap) noexcept;

template<typename T>
Bool sparse_has(const SparseComp<T>* comp, U32 key) noexcept;

template<typename T>
T sparse_get(const SparseComp<T>* comp, U32 key, T fallback) noexcept;

template<typename T>
Status sparse_set(SparseComp<T>* comp, Arena* arena, U32 key, T value) noexcept;

template<typename T>
Status sparse_del(SparseComp<T>* comp, U32 key) noexcept;

} // namespace pe

#include "ecs/sparse_impl.hpp"
