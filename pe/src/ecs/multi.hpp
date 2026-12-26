#pragma once

#include "ecs/id.hpp"
#include "ecs/sparse.hpp"
#include "pe/mem.hpp"

namespace pe {

struct MultiHead {
    U32 count;
    U32 kind;
    U32 ref;
};

struct MultiLeaf {
    U32 count;
    U32 next;
    U32 child[16];
};

struct MultiInner {
    U32 count;
    U32 leaf;
    U32 child[16];
    U32 size[16];
};

struct MultiPool {
    U32* data;
    U32 cap;
    U32 used;
    U32 free;
    U32 width;
};

template<TypeID Parent, TypeID Child>
struct MultiComp {
    Arena* arena;
    SparseComp<MultiHead> head;
    MultiPool slab[6];
    MultiLeaf* leaf;
    U32 leaf_cap;
    U32 leaf_used;
    U32 leaf_free;
    MultiInner* inner;
    U32 inner_cap;
    U32 inner_used;
    U32 inner_free;
};

constexpr U32 multi_kind_empty() noexcept { return 0u; }
constexpr U32 multi_kind_tree() noexcept { return 7u; }
constexpr U32 multi_leaf_width() noexcept { return 16u; }
constexpr U32 multi_slab_width(U32 kind) noexcept;

template<TypeID Parent, TypeID Child>
Status multi_init(MultiComp<Parent, Child>* multi, Arena* arena) noexcept;

template<TypeID Parent, TypeID Child>
U32 multi_count(const MultiComp<Parent, Child>* multi, Parent parent) noexcept;

template<TypeID Parent, TypeID Child>
Child multi_at(const MultiComp<Parent, Child>* multi, Parent parent, U32 index) noexcept;

template<TypeID Parent, TypeID Child>
Status multi_push(MultiComp<Parent, Child>* multi, Parent parent, Child child) noexcept;

template<TypeID Parent, TypeID Child>
Status multi_set(MultiComp<Parent, Child>* multi, Parent parent, U32 index, Child child) noexcept;

template<TypeID Parent, TypeID Child>
Status multi_clear(MultiComp<Parent, Child>* multi, Parent parent) noexcept;

inline constexpr U32 multi_slab_width(U32 kind) noexcept {
    return kind == 1u ? 1u : kind == 2u ? 2u : kind == 3u ? 4u : kind == 4u ? 8u : kind == 5u ? 16u : kind == 6u ? 32u : 0u;
}

} // namespace pe

#include "ecs/multi_impl.hpp"
