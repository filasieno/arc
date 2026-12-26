#pragma once

#include "ecs/sparse.hpp"
#include "pe/mem.hpp"

namespace pe {

template<typename T>
U32* sparse_keys(SparseComp<T>* comp, EcsArena* arena) noexcept {
    if (comp == nullptr || arena == nullptr || comp->cap == 0) return nullptr;
    return static_cast<U32*>(ecs_arena_at(arena, comp->key));
}

template<typename T>
T* sparse_vals(SparseComp<T>* comp, EcsArena* arena) noexcept {
    if (comp == nullptr || arena == nullptr || comp->cap == 0) return nullptr;
    return static_cast<T*>(ecs_arena_at(arena, comp->val));
}

template<typename T>
const U32* sparse_keys(const SparseComp<T>* comp, const EcsArena* arena) noexcept {
    if (comp == nullptr || arena == nullptr || comp->cap == 0) return nullptr;
    return static_cast<const U32*>(ecs_arena_at(arena, comp->key));
}

template<typename T>
const T* sparse_vals(const SparseComp<T>* comp, const EcsArena* arena) noexcept {
    if (comp == nullptr || arena == nullptr || comp->cap == 0) return nullptr;
    return static_cast<const T*>(ecs_arena_at(arena, comp->val));
}

template<typename T>
Status sparse_init(SparseComp<T>* comp) noexcept {
    if (comp == nullptr) return Status::BadArg;
    comp->key = id_none();
    comp->val = id_none();
    comp->cap = 0;
    comp->count = 0;
    comp->stats = EcsStats{};
    return Status::Ok;
}

template<typename T>
Status sparse_grow(SparseComp<T>* comp, EcsArena* arena, U32 new_cap) noexcept {
    if (comp == nullptr || arena == nullptr) return Status::BadArg;
    if (new_cap < 8u) new_cap = 8u;
    if (new_cap <= comp->cap) return Status::Ok;
    U32 key_off = ecs_arena_alloc(arena, sizeof(U32) * new_cap, 4);
    U32 val_off = ecs_arena_alloc(arena, sizeof(T) * new_cap, alignof(T) < 4 ? 4 : alignof(T));
    if (key_off == id_none() || val_off == id_none()) return Status::Full;
    U32* keys = static_cast<U32*>(ecs_arena_at(arena, key_off));
    T* vals = static_cast<T*>(ecs_arena_at(arena, val_off));
    if (keys == nullptr || vals == nullptr) return Status::Full;
    for (U32 i = 0; i < new_cap; ++i) keys[i] = id_none();
    mem_set(vals, 0, sizeof(T) * new_cap);
    const U32* old_keys = sparse_keys(comp, arena);
    const T* old_vals = sparse_vals(comp, arena);
    U32 old_cap = comp->cap;
    comp->key = key_off;
    comp->val = val_off;
    comp->cap = new_cap;
    comp->count = 0;
    if (old_keys != nullptr && old_vals != nullptr) {
        for (U32 i = 0; i < old_cap; ++i) {
            if (old_keys[i] == id_none()) continue;
            U32 slot = old_keys[i] % new_cap;
            while (keys[slot] != id_none()) slot = (slot + 1u) % new_cap;
            keys[slot] = old_keys[i];
            vals[slot] = old_vals[i];
            comp->count += 1;
        }
    }
    return Status::Ok;
}

template<typename T>
Bool sparse_has(const SparseComp<T>* comp, const EcsArena* arena, U32 key) noexcept {
    const U32* keys = sparse_keys(comp, arena);
    if (keys == nullptr || key == id_none()) return false;
    U32 slot = key % comp->cap;
    for (U32 n = 0; n < comp->cap; ++n) {
        if (keys[slot] == id_none()) return false;
        if (keys[slot] == key) return true;
        slot = (slot + 1u) % comp->cap;
    }
    return false;
}

template<typename T>
T sparse_get(const SparseComp<T>* comp, const EcsArena* arena, U32 key, T fallback) noexcept {
    const U32* keys = sparse_keys(comp, arena);
    const T* vals = sparse_vals(comp, arena);
    if (keys == nullptr || vals == nullptr || key == id_none()) return fallback;
    U32 slot = key % comp->cap;
    for (U32 n = 0; n < comp->cap; ++n) {
        if (keys[slot] == id_none()) return fallback;
        if (keys[slot] == key) return vals[slot];
        slot = (slot + 1u) % comp->cap;
    }
    return fallback;
}

template<typename T>
Status sparse_set(SparseComp<T>* comp, EcsArena* arena, U32 key, T value) noexcept {
    if (comp == nullptr || arena == nullptr || key == id_none()) return Status::BadArg;
    if (comp->cap == 0 || (comp->count + 1u) * 2u >= comp->cap) {
        U32 next = comp->cap == 0 ? 8u : comp->cap * 2u;
        if (sparse_grow(comp, arena, next) != Status::Ok) return Status::Full;
    }
    U32* keys = sparse_keys(comp, arena);
    T* vals = sparse_vals(comp, arena);
    if (keys == nullptr || vals == nullptr) return Status::Full;
    U32 slot = key % comp->cap;
    for (U32 n = 0; n < comp->cap; ++n) {
        if (keys[slot] == id_none() || keys[slot] == key) {
            if (keys[slot] == id_none()) {
                comp->count += 1;
                comp->stats.live = comp->count;
                comp->stats.allocs += 1;
                comp->stats.used = comp->stats.live + comp->stats.releases;
                comp->stats.free = comp->stats.releases;
            }
            keys[slot] = key;
            vals[slot] = value;
            return Status::Ok;
        }
        slot = (slot + 1u) % comp->cap;
    }
    return Status::Full;
}

template<typename T>
Status sparse_del(SparseComp<T>* comp, EcsArena* arena, U32 key) noexcept {
    U32* keys = sparse_keys(comp, arena);
    T* vals = sparse_vals(comp, arena);
    if (keys == nullptr || vals == nullptr || key == id_none()) return Status::BadArg;
    U32 slot = key % comp->cap;
    for (U32 n = 0; n < comp->cap; ++n) {
        if (keys[slot] == id_none()) return Status::NotFound;
        if (keys[slot] == key) {
            U32 i = slot;
            U32 j = slot;
            for (;;) {
                keys[i] = id_none();
                vals[i] = T{};
                for (;;) {
                    j = (j + 1u) % comp->cap;
                    if (keys[j] == id_none()) {
                        if (comp->count != 0) comp->count -= 1;
                        comp->stats.live = comp->count;
                        comp->stats.used = comp->stats.allocs;
                        comp->stats.free = comp->stats.releases + 1u;
                        comp->stats.releases += 1;
                        comp->stats.free = comp->stats.releases;
                        comp->stats.used = comp->stats.live + comp->stats.free;
                        return Status::Ok;
                    }
                    U32 k = keys[j] % comp->cap;
                    Bool cycle = i <= j ? (i < k && k <= j) : (i < k || k <= j);
                    if (!cycle) break;
                }
                keys[i] = keys[j];
                vals[i] = vals[j];
                i = j;
            }
        }
        slot = (slot + 1u) % comp->cap;
    }
    return Status::NotFound;
}

template<typename T>
Bool sparse_stats_ok(const SparseComp<T>* comp, const EcsArena* arena) noexcept {
    if (comp == nullptr) return false;
    if (!ecs_stats_ok(comp->stats)) return false;
    if (comp->stats.live != comp->count) return false;
    if (arena != nullptr && comp->cap != 0 && sparse_keys(comp, arena) == nullptr) return false;
    return true;
}

} // namespace pe
