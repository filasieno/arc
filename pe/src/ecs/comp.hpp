#pragma once

#include "ecs/arena.hpp"

namespace pe {

template<typename T>
struct Comp {
    U32 data;
    U32 cap;
    EcsStats stats;
};

template<typename T>
T* comp_data(Comp<T>* comp, EcsArena* arena) noexcept;

template<typename T>
const T* comp_data(const Comp<T>* comp, const EcsArena* arena) noexcept;

template<typename T>
Status comp_init(Comp<T>* comp) noexcept;

template<typename T>
Status comp_grow(Comp<T>* comp, EcsArena* arena, U32 new_cap) noexcept;

template<typename T>
T comp_get(const Comp<T>* comp, const EcsArena* arena, U32 index) noexcept;

template<typename T>
Void comp_set(Comp<T>* comp, EcsArena* arena, U32 index, T value) noexcept;

template<typename T>
Bool comp_stats_ok(const Comp<T>* comp) noexcept;

} // namespace pe

#include "ecs/comp_impl.hpp"
