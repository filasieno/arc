#pragma once

#include "ecs/comp.hpp"

namespace pe {

template<typename T>
Status comp_init(Comp<T>* comp) noexcept {
    if (comp == nullptr) return Status::BadArg;
    comp->data = nullptr;
    comp->cap = 0;
    return Status::Ok;
}

template<typename T>
Status comp_grow(Comp<T>* comp, Arena* arena, U32 new_cap) noexcept {
    if (comp == nullptr || arena == nullptr) return Status::BadArg;
    if (new_cap <= comp->cap) return Status::Ok;
    T* next = static_cast<T*>(arena_alloc(arena, sizeof(T) * new_cap, alignof(T) < 4 ? 4 : alignof(T)));
    if (next == nullptr) return Status::Full;
    mem_set(next, 0, sizeof(T) * new_cap);
    if (comp->data != nullptr && comp->cap != 0) mem_copy(next, comp->data, sizeof(T) * comp->cap);
    comp->data = next;
    comp->cap = new_cap;
    return Status::Ok;
}

template<typename T>
T comp_get(const Comp<T>* comp, U32 index) noexcept {
    if (comp == nullptr || comp->data == nullptr || index >= comp->cap) return T{};
    return comp->data[index];
}

template<typename T>
Void comp_set(Comp<T>* comp, U32 index, T value) noexcept {
    if (comp == nullptr || comp->data == nullptr || index >= comp->cap) return;
    comp->data[index] = value;
}

} // namespace pe
