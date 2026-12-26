#pragma once

#include "ecs/sparse.hpp"

namespace pe {

template<typename T>
Status sparse_init(SparseComp<T>* comp) noexcept {
    if (comp == nullptr) return Status::BadArg;
    comp->key = nullptr;
    comp->val = nullptr;
    comp->cap = 0;
    comp->count = 0;
    return Status::Ok;
}

template<typename T>
Status sparse_grow(SparseComp<T>* comp, Arena* arena, U32 new_cap) noexcept {
    if (comp == nullptr || arena == nullptr) return Status::BadArg;
    if (new_cap < 8u) new_cap = 8u;
    if (new_cap <= comp->cap) return Status::Ok;
    U32* keys = static_cast<U32*>(arena_alloc(arena, sizeof(U32) * new_cap, 4));
    T* vals = static_cast<T*>(arena_alloc(arena, sizeof(T) * new_cap, alignof(T) < 4 ? 4 : alignof(T)));
    if (keys == nullptr || vals == nullptr) return Status::Full;
    for (U32 i = 0; i < new_cap; ++i) keys[i] = id_none();
    mem_set(vals, 0, sizeof(T) * new_cap);
    U32 old_cap = comp->cap;
    U32* old_keys = comp->key;
    T* old_vals = comp->val;
    comp->key = keys;
    comp->val = vals;
    comp->cap = new_cap;
    comp->count = 0;
    if (old_keys != nullptr) {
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
Bool sparse_has(const SparseComp<T>* comp, U32 key) noexcept {
    if (comp == nullptr || comp->key == nullptr || comp->cap == 0 || key == id_none()) return false;
    U32 slot = key % comp->cap;
    for (U32 n = 0; n < comp->cap; ++n) {
        if (comp->key[slot] == id_none()) return false;
        if (comp->key[slot] == key) return true;
        slot = (slot + 1u) % comp->cap;
    }
    return false;
}

template<typename T>
T sparse_get(const SparseComp<T>* comp, U32 key, T fallback) noexcept {
    if (comp == nullptr || comp->key == nullptr || comp->cap == 0 || key == id_none()) return fallback;
    U32 slot = key % comp->cap;
    for (U32 n = 0; n < comp->cap; ++n) {
        if (comp->key[slot] == id_none()) return fallback;
        if (comp->key[slot] == key) return comp->val[slot];
        slot = (slot + 1u) % comp->cap;
    }
    return fallback;
}

template<typename T>
Status sparse_set(SparseComp<T>* comp, Arena* arena, U32 key, T value) noexcept {
    if (comp == nullptr || arena == nullptr || key == id_none()) return Status::BadArg;
    if (comp->cap == 0 || (comp->count + 1u) * 2u >= comp->cap) {
        U32 next = comp->cap == 0 ? 8u : comp->cap * 2u;
        if (sparse_grow(comp, arena, next) != Status::Ok) return Status::Full;
    }
    U32 slot = key % comp->cap;
    for (U32 n = 0; n < comp->cap; ++n) {
        if (comp->key[slot] == id_none() || comp->key[slot] == key) {
            if (comp->key[slot] == id_none()) comp->count += 1;
            comp->key[slot] = key;
            comp->val[slot] = value;
            return Status::Ok;
        }
        slot = (slot + 1u) % comp->cap;
    }
    return Status::Full;
}

template<typename T>
Status sparse_del(SparseComp<T>* comp, U32 key) noexcept {
    if (comp == nullptr || comp->key == nullptr || comp->cap == 0 || key == id_none()) return Status::BadArg;
    U32 slot = key % comp->cap;
    for (U32 n = 0; n < comp->cap; ++n) {
        if (comp->key[slot] == id_none()) return Status::NotFound;
        if (comp->key[slot] == key) {
            U32 i = slot;
            U32 j = slot;
            for (;;) {
                comp->key[i] = id_none();
                comp->val[i] = T{};
                for (;;) {
                    j = (j + 1u) % comp->cap;
                    if (comp->key[j] == id_none()) {
                        if (comp->count != 0) comp->count -= 1;
                        return Status::Ok;
                    }
                    U32 k = comp->key[j] % comp->cap;
                    Bool cycle = i <= j ? (i < k && k <= j) : (i < k || k <= j);
                    if (!cycle) break;
                }
                comp->key[i] = comp->key[j];
                comp->val[i] = comp->val[j];
                i = j;
            }
        }
        slot = (slot + 1u) % comp->cap;
    }
    return Status::NotFound;
}

} // namespace pe
