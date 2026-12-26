#pragma once

#include "ecs/arena.hpp"
#include "ecs/id.hpp"
#include "ecs/sparse.hpp"

namespace pe {

struct MultiHead {
    U32 count;
    U32 kind;
    U32 ref;
    U32 gen;
};

struct MultiLeaf {
    U32 count;
    U32 next;
    U32 parent;
    U32 child[16];
};

struct MultiInner {
    U32 count;
    U32 leaf;
    U32 parent;
    U32 child[16];
    U32 size[16];
};

struct MultiStats {
    U32 live;
    U32 free;
    U32 used;
    U32 allocs;
    U32 releases;
};

struct MultiPool {
    U32 data;
    U32 cap;
    U32 used;
    U32 free;
    U32 width;
    MultiStats stats;
};

template<TypeID Parent, TypeID Child>
struct MultiComp {
    EcsArena* arena;
    SparseComp<MultiHead> head;
    MultiPool slab[6];
    U32 leaf;
    U32 leaf_cap;
    U32 leaf_used;
    U32 leaf_free;
    U32 inner;
    U32 inner_cap;
    U32 inner_used;
    U32 inner_free;
    MultiStats leaf_stats;
    MultiStats inner_stats;
};

constexpr U32 multi_kind_empty() noexcept { return 0u; }
constexpr U32 multi_kind_tree() noexcept { return 7u; }
constexpr U32 multi_leaf_width() noexcept { return 16u; }
constexpr U32 multi_inner_width() noexcept { return 16u; }
constexpr U32 multi_min_fill() noexcept { return 8u; }
constexpr U32 multi_slab_width(U32 kind) noexcept;

template<TypeID Parent, TypeID Child>
Status multi_init(MultiComp<Parent, Child>* multi, EcsArena* arena) noexcept;

template<TypeID Parent, TypeID Child>
U32 multi_count(const MultiComp<Parent, Child>* multi, Parent parent) noexcept;

template<TypeID Parent, TypeID Child>
Status multi_get(const MultiComp<Parent, Child>* multi, Parent parent, U32 index, Child* out) noexcept;

template<TypeID Parent, TypeID Child>
Child multi_at(const MultiComp<Parent, Child>* multi, Parent parent, U32 index) noexcept;

template<TypeID Parent, TypeID Child>
Status multi_insert(MultiComp<Parent, Child>* multi, Parent parent, U32 index, Child child) noexcept;

template<TypeID Parent, TypeID Child>
Status multi_push(MultiComp<Parent, Child>* multi, Parent parent, Child child) noexcept;

template<TypeID Parent, TypeID Child>
Status multi_remove(MultiComp<Parent, Child>* multi, Parent parent, U32 index) noexcept;

template<TypeID Parent, TypeID Child>
Status multi_set(MultiComp<Parent, Child>* multi, Parent parent, U32 index, Child child) noexcept;

template<TypeID Parent, TypeID Child>
Status multi_clear(MultiComp<Parent, Child>* multi, Parent parent) noexcept;

template<TypeID Parent, TypeID Child>
Bool multi_check(const MultiComp<Parent, Child>* multi, Parent parent) noexcept;

template<TypeID Parent, TypeID Child>
MultiStats multi_slab_stats(const MultiComp<Parent, Child>* multi, U32 kind) noexcept;

template<TypeID Parent, TypeID Child>
Bool multi_stats_ok(const MultiComp<Parent, Child>* multi) noexcept;

inline constexpr U32 multi_slab_width(U32 kind) noexcept {
    return kind == 1u ? 1u : kind == 2u ? 2u : kind == 3u ? 4u : kind == 4u ? 8u : kind == 5u ? 16u : kind == 6u ? 32u : 0u;
}

} // namespace pe

#include "ecs/multi_impl.hpp"
