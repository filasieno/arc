#pragma once

#include "pe/mem.hpp"

namespace pe {

template<typename T>
struct Comp {
    T* data;
    U32 cap;
};

template<typename T>
Status comp_init(Comp<T>* comp) noexcept;

template<typename T>
Status comp_grow(Comp<T>* comp, Arena* arena, U32 new_cap) noexcept;

template<typename T>
T comp_get(const Comp<T>* comp, U32 index) noexcept;

template<typename T>
Void comp_set(Comp<T>* comp, U32 index, T value) noexcept;

} // namespace pe

#include "ecs/comp_impl.hpp"
