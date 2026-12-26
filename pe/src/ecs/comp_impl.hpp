#pragma once

#include "ecs/comp.hpp"
#include "pe/mem.hpp"

namespace pe {

template<typename T>
T* comp_data(Comp<T>* comp, EcsArena* arena) noexcept {
    if (comp == nullptr || arena == nullptr || comp->cap == 0) return nullptr;
    return static_cast<T*>(ecs_arena_at(arena, comp->data));
}

template<typename T>
const T* comp_data(const Comp<T>* comp, const EcsArena* arena) noexcept {
    if (comp == nullptr || arena == nullptr || comp->cap == 0) return nullptr;
    return static_cast<const T*>(ecs_arena_at(arena, comp->data));
}

template<typename T>
Status comp_init(Comp<T>* comp) noexcept {
    if (comp == nullptr) return Status::BadArg;
    comp->data = id_none();
    comp->cap = 0;
    comp->stats = EcsStats{};
    return Status::Ok;
}

template<typename T>
Status comp_grow(Comp<T>* comp, EcsArena* arena, U32 new_cap) noexcept {
    if (comp == nullptr || arena == nullptr) return Status::BadArg;
    if (new_cap <= comp->cap) return Status::Ok;
    U32 off = ecs_arena_alloc(arena, sizeof(T) * new_cap, alignof(T) < 4 ? 4 : alignof(T));
    if (off == id_none()) return Status::Full;
    T* next = static_cast<T*>(ecs_arena_at(arena, off));
    if (next == nullptr) return Status::Full;
    const T* prev = comp_data(comp, arena);
    if (prev != nullptr && comp->cap != 0) mem_copy(next, prev, sizeof(T) * comp->cap);
    if (comp->cap != 0) {
        comp->stats.releases += 1;
        if (comp->stats.live != 0) comp->stats.live -= 1;
    }
    comp->data = off;
    comp->cap = new_cap;
    comp->stats.allocs += 1;
    comp->stats.live = 1;
    comp->stats.used = comp->stats.allocs;
    comp->stats.free = comp->stats.used - comp->stats.live;
    return Status::Ok;
}

template<typename T>
T comp_get(const Comp<T>* comp, const EcsArena* arena, U32 index) noexcept {
    const T* data = comp_data(comp, arena);
    if (data == nullptr || index >= comp->cap) return T{};
    return data[index];
}

template<typename T>
Void comp_set(Comp<T>* comp, EcsArena* arena, U32 index, T value) noexcept {
    T* data = comp_data(comp, arena);
    if (data == nullptr || index >= comp->cap) return;
    data[index] = value;
}

template<typename T>
Bool comp_stats_ok(const Comp<T>* comp) noexcept {
    if (comp == nullptr) return false;
    if (!ecs_stats_ok(comp->stats)) return false;
    if (comp->cap == 0) return comp->stats.live == 0;
    return comp->stats.live == 1;
}

} // namespace pe
