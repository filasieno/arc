#pragma once

#include "ecs/multi.hpp"
#include "ecs/sparse_impl.hpp"
#include "pe/mem.hpp"

namespace pe {

static inline U32 multi_kind_for_count(U32 count) noexcept {
    if (count == 0) return multi_kind_empty();
    if (count <= 1u) return 1u;
    if (count <= 2u) return 2u;
    if (count <= 4u) return 3u;
    if (count <= 8u) return 4u;
    if (count <= 16u) return 5u;
    if (count <= 32u) return 6u;
    return multi_kind_tree();
}

static inline U32 multi_pack_child(Id child) noexcept {
    return id_bits(child);
}

template<TypeID Child>
static Child multi_unpack_child(U32 bits) noexcept {
    if (bits == id_none()) return Child{};
    return id_pack<Child>(bits & id_index_mask(), (bits >> id_gen_shift()) & id_gen_mask());
}

template<TypeID Parent, TypeID Child>
static MultiLeaf* multi_leaves(MultiComp<Parent, Child>* multi) noexcept {
    if (multi == nullptr || multi->arena == nullptr || multi->leaf_cap == 0) return nullptr;
    return static_cast<MultiLeaf*>(ecs_arena_at(multi->arena, multi->leaf));
}

template<TypeID Parent, TypeID Child>
static const MultiLeaf* multi_leaves(const MultiComp<Parent, Child>* multi) noexcept {
    if (multi == nullptr || multi->arena == nullptr || multi->leaf_cap == 0) return nullptr;
    return static_cast<const MultiLeaf*>(ecs_arena_at(multi->arena, multi->leaf));
}

template<TypeID Parent, TypeID Child>
static MultiInner* multi_inners(MultiComp<Parent, Child>* multi) noexcept {
    if (multi == nullptr || multi->arena == nullptr || multi->inner_cap == 0) return nullptr;
    return static_cast<MultiInner*>(ecs_arena_at(multi->arena, multi->inner));
}

template<TypeID Parent, TypeID Child>
static const MultiInner* multi_inners(const MultiComp<Parent, Child>* multi) noexcept {
    if (multi == nullptr || multi->arena == nullptr || multi->inner_cap == 0) return nullptr;
    return static_cast<const MultiInner*>(ecs_arena_at(multi->arena, multi->inner));
}

template<TypeID Parent, TypeID Child>
static U32* multi_pool_data(MultiComp<Parent, Child>* multi, U32 kind) noexcept {
    if (multi == nullptr || kind == 0 || kind > 6u) return nullptr;
    MultiPool* pool = &multi->slab[kind - 1u];
    if (pool->cap == 0) return nullptr;
    return static_cast<U32*>(ecs_arena_at(multi->arena, pool->data));
}

template<TypeID Parent, TypeID Child>
static const U32* multi_pool_data(const MultiComp<Parent, Child>* multi, U32 kind) noexcept {
    if (multi == nullptr || kind == 0 || kind > 6u) return nullptr;
    const MultiPool* pool = &multi->slab[kind - 1u];
    if (pool->cap == 0) return nullptr;
    return static_cast<const U32*>(ecs_arena_at(multi->arena, pool->data));
}

template<TypeID Parent, TypeID Child>
static Status multi_pool_grow(MultiComp<Parent, Child>* multi, U32 kind, U32 new_cap) noexcept {
    MultiPool* pool = &multi->slab[kind - 1u];
    if (new_cap <= pool->cap) return Status::Ok;
    U32 old_off = pool->data;
    U32 old_used = pool->used;
    U32 width = pool->width;
    U32 off = ecs_arena_alloc(multi->arena, sizeof(U32) * new_cap * width, 4);
    if (off == id_none()) return Status::Full;
    U32* next = static_cast<U32*>(ecs_arena_at(multi->arena, off));
    const U32* prev = old_off == id_none() ? nullptr : static_cast<const U32*>(ecs_arena_at(multi->arena, old_off));
    if (next == nullptr) return Status::Full;
    if (prev != nullptr && old_used != 0) mem_copy(next, prev, sizeof(U32) * old_used * width);
    pool->data = off;
    pool->cap = new_cap;
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
static U32 multi_pool_alloc(MultiComp<Parent, Child>* multi, U32 kind) noexcept {
    MultiPool* pool = &multi->slab[kind - 1u];
    U32* data = multi_pool_data(multi, kind);
    if (pool->free != id_none() && data != nullptr) {
        U32 ref = pool->free;
        pool->free = data[ref * pool->width];
        mem_set(data + ref * pool->width, 0, sizeof(U32) * pool->width);
        if (pool->stats.free != 0) pool->stats.free -= 1;
        pool->stats.live += 1;
        pool->stats.allocs += 1;
        return ref;
    }
    if (pool->used >= pool->cap) {
        U32 next = pool->cap == 0 ? 8u : pool->cap * 2u;
        if (multi_pool_grow(multi, kind, next) != Status::Ok) return id_none();
    }
    data = multi_pool_data(multi, kind);
    if (data == nullptr) return id_none();
    U32 ref = pool->used;
    pool->used += 1;
    mem_set(data + ref * pool->width, 0, sizeof(U32) * pool->width);
    pool->stats.used = pool->used;
    pool->stats.live += 1;
    pool->stats.allocs += 1;
    return ref;
}

template<TypeID Parent, TypeID Child>
static Void multi_pool_release(MultiComp<Parent, Child>* multi, U32 kind, U32 ref) noexcept {
    MultiPool* pool = &multi->slab[kind - 1u];
    U32* data = multi_pool_data(multi, kind);
    if (data == nullptr || ref >= pool->used) return;
    data[ref * pool->width] = pool->free;
    pool->free = ref;
    if (pool->stats.live != 0) pool->stats.live -= 1;
    pool->stats.free += 1;
    pool->stats.releases += 1;
}

template<TypeID Parent, TypeID Child>
static Status multi_leaf_grow(MultiComp<Parent, Child>* multi, U32 new_cap) noexcept {
    if (new_cap <= multi->leaf_cap) return Status::Ok;
    U32 old_off = multi->leaf;
    U32 old_cap = multi->leaf_cap;
    U32 off = ecs_arena_alloc(multi->arena, sizeof(MultiLeaf) * new_cap, alignof(MultiLeaf));
    if (off == id_none()) return Status::Full;
    MultiLeaf* next = static_cast<MultiLeaf*>(ecs_arena_at(multi->arena, off));
    const MultiLeaf* prev = old_off == id_none() ? nullptr : static_cast<const MultiLeaf*>(ecs_arena_at(multi->arena, old_off));
    if (next == nullptr) return Status::Full;
    if (prev != nullptr && old_cap != 0) mem_copy(next, prev, sizeof(MultiLeaf) * old_cap);
    multi->leaf = off;
    multi->leaf_cap = new_cap;
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
static Status multi_inner_grow(MultiComp<Parent, Child>* multi, U32 new_cap) noexcept {
    if (new_cap <= multi->inner_cap) return Status::Ok;
    U32 old_off = multi->inner;
    U32 old_cap = multi->inner_cap;
    U32 off = ecs_arena_alloc(multi->arena, sizeof(MultiInner) * new_cap, alignof(MultiInner));
    if (off == id_none()) return Status::Full;
    MultiInner* next = static_cast<MultiInner*>(ecs_arena_at(multi->arena, off));
    const MultiInner* prev = old_off == id_none() ? nullptr : static_cast<const MultiInner*>(ecs_arena_at(multi->arena, old_off));
    if (next == nullptr) return Status::Full;
    if (prev != nullptr && old_cap != 0) mem_copy(next, prev, sizeof(MultiInner) * old_cap);
    multi->inner = off;
    multi->inner_cap = new_cap;
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
static U32 multi_leaf_alloc(MultiComp<Parent, Child>* multi) noexcept {
    MultiLeaf* leaves = multi_leaves(multi);
    if (multi->leaf_free != id_none() && leaves != nullptr) {
        U32 ref = multi->leaf_free;
        multi->leaf_free = leaves[ref].next;
        mem_set(&leaves[ref], 0, sizeof(MultiLeaf));
        leaves[ref].next = id_none();
        leaves[ref].parent = id_none();
        if (multi->leaf_stats.free != 0) multi->leaf_stats.free -= 1;
        multi->leaf_stats.live += 1;
        multi->leaf_stats.allocs += 1;
        return ref;
    }
    if (multi->leaf_used >= multi->leaf_cap) {
        U32 next = multi->leaf_cap == 0 ? 8u : multi->leaf_cap * 2u;
        if (multi_leaf_grow(multi, next) != Status::Ok) return id_none();
    }
    leaves = multi_leaves(multi);
    if (leaves == nullptr) return id_none();
    U32 ref = multi->leaf_used;
    multi->leaf_used += 1;
    mem_set(&leaves[ref], 0, sizeof(MultiLeaf));
    leaves[ref].next = id_none();
    leaves[ref].parent = id_none();
    multi->leaf_stats.used = multi->leaf_used;
    multi->leaf_stats.live += 1;
    multi->leaf_stats.allocs += 1;
    return ref;
}

template<TypeID Parent, TypeID Child>
static U32 multi_inner_alloc(MultiComp<Parent, Child>* multi) noexcept {
    MultiInner* inners = multi_inners(multi);
    if (multi->inner_free != id_none() && inners != nullptr) {
        U32 ref = multi->inner_free;
        multi->inner_free = inners[ref].child[0];
        mem_set(&inners[ref], 0, sizeof(MultiInner));
        inners[ref].parent = id_none();
        if (multi->inner_stats.free != 0) multi->inner_stats.free -= 1;
        multi->inner_stats.live += 1;
        multi->inner_stats.allocs += 1;
        return ref;
    }
    if (multi->inner_used >= multi->inner_cap) {
        U32 next = multi->inner_cap == 0 ? 8u : multi->inner_cap * 2u;
        if (multi_inner_grow(multi, next) != Status::Ok) return id_none();
    }
    inners = multi_inners(multi);
    if (inners == nullptr) return id_none();
    U32 ref = multi->inner_used;
    multi->inner_used += 1;
    mem_set(&inners[ref], 0, sizeof(MultiInner));
    inners[ref].parent = id_none();
    multi->inner_stats.used = multi->inner_used;
    multi->inner_stats.live += 1;
    multi->inner_stats.allocs += 1;
    return ref;
}

template<TypeID Parent, TypeID Child>
static Void multi_leaf_release(MultiComp<Parent, Child>* multi, U32 ref) noexcept {
    MultiLeaf* leaves = multi_leaves(multi);
    if (leaves == nullptr || ref >= multi->leaf_used) return;
    leaves[ref].next = multi->leaf_free;
    multi->leaf_free = ref;
    if (multi->leaf_stats.live != 0) multi->leaf_stats.live -= 1;
    multi->leaf_stats.free += 1;
    multi->leaf_stats.releases += 1;
}

template<TypeID Parent, TypeID Child>
static Void multi_inner_release(MultiComp<Parent, Child>* multi, U32 ref) noexcept {
    MultiInner* inners = multi_inners(multi);
    if (inners == nullptr || ref >= multi->inner_used) return;
    inners[ref].child[0] = multi->inner_free;
    multi->inner_free = ref;
    if (multi->inner_stats.live != 0) multi->inner_stats.live -= 1;
    multi->inner_stats.free += 1;
    multi->inner_stats.releases += 1;
}

template<TypeID Parent, TypeID Child>
static U32 multi_inner_size(MultiComp<Parent, Child>* multi, U32 node) noexcept {
    MultiInner* inners = multi_inners(multi);
    if (inners == nullptr || node >= multi->inner_used) return 0;
    U32 sum = 0;
    for (U32 i = 0; i < inners[node].count; ++i) sum += inners[node].size[i];
    return sum;
}

template<TypeID Parent, TypeID Child>
static Void multi_refresh_size(MultiComp<Parent, Child>* multi, U32 node, Bool leaf) noexcept {
    MultiInner* inners = multi_inners(multi);
    MultiLeaf* leaves = multi_leaves(multi);
    U32 parent = id_none();
    U32 size = 0;
    if (leaf) {
        if (leaves == nullptr || node >= multi->leaf_used) return;
        parent = leaves[node].parent;
        size = leaves[node].count;
    } else {
        if (inners == nullptr || node >= multi->inner_used) return;
        parent = inners[node].parent;
        size = multi_inner_size(multi, node);
    }
    while (parent != id_none() && inners != nullptr && parent < multi->inner_used) {
        MultiInner* inner = &inners[parent];
        for (U32 i = 0; i < inner->count; ++i) {
            if (inner->child[i] == node) {
                inner->size[i] = size;
                break;
            }
        }
        node = parent;
        size = multi_inner_size(multi, node);
        parent = inner->parent;
    }
}

template<TypeID Parent, TypeID Child>
static Bool multi_find_leaf(const MultiComp<Parent, Child>* multi, U32 node, Bool leaf, U32 index, U32* out_leaf, U32* out_local) noexcept {
    if (leaf) {
        const MultiLeaf* leaves = multi_leaves(multi);
        if (leaves == nullptr || node >= multi->leaf_used || index > leaves[node].count) return false;
        *out_leaf = node;
        *out_local = index;
        return true;
    }
    const MultiInner* inners = multi_inners(multi);
    if (inners == nullptr || node >= multi->inner_used) return false;
    const MultiInner* inner = &inners[node];
    for (U32 i = 0; i < inner->count; ++i) {
        if (index < inner->size[i] || (index == inner->size[i] && i + 1u == inner->count)) {
            return multi_find_leaf(multi, inner->child[i], inner->leaf != 0, index, out_leaf, out_local);
        }
        index -= inner->size[i];
    }
    return false;
}

template<TypeID Parent, TypeID Child>
static U32 multi_tree_at(const MultiComp<Parent, Child>* multi, U32 root, U32 index) noexcept {
    U32 leaf = 0;
    U32 local = 0;
    if (!multi_find_leaf(multi, root, false, index, &leaf, &local)) return id_none();
    const MultiLeaf* leaves = multi_leaves(multi);
    if (leaves == nullptr || local >= leaves[leaf].count) return id_none();
    return leaves[leaf].child[local];
}

template<TypeID Parent, TypeID Child>
static Status multi_split_leaf(MultiComp<Parent, Child>* multi, U32 leaf) noexcept;

template<TypeID Parent, TypeID Child>
static U32 multi_split_inner(MultiComp<Parent, Child>* multi, U32 node) noexcept;

template<TypeID Parent, TypeID Child>
static Status multi_insert_into_parent(MultiComp<Parent, Child>* multi, MultiHead* head, U32 parent, U32 left, U32 right, Bool leaf_child) noexcept {
    MultiInner* inners = multi_inners(multi);
    if (parent == id_none()) {
        U32 root = multi_inner_alloc(multi);
        if (root == id_none()) return Status::Full;
        inners = multi_inners(multi);
        inners[root].count = 2u;
        inners[root].leaf = leaf_child ? 1u : 0u;
        inners[root].child[0] = left;
        inners[root].child[1] = right;
        inners[root].parent = id_none();
        if (leaf_child) {
            MultiLeaf* leaves = multi_leaves(multi);
            leaves[left].parent = root;
            leaves[right].parent = root;
            inners[root].size[0] = leaves[left].count;
            inners[root].size[1] = leaves[right].count;
        } else {
            inners[left].parent = root;
            inners[right].parent = root;
            inners[root].size[0] = multi_inner_size(multi, left);
            inners[root].size[1] = multi_inner_size(multi, right);
        }
        head->ref = root;
        return Status::Ok;
    }
    if (inners == nullptr || parent >= multi->inner_used) return Status::BadArg;
    MultiInner* inner = &inners[parent];
    if (inner->count >= multi_inner_width()) {
        U32 grand = inner->parent;
        U32 neu = multi_split_inner(multi, parent);
        if (neu == id_none()) return Status::Full;
        if (multi_insert_into_parent(multi, head, grand, parent, neu, false) != Status::Ok) return Status::Full;
        inners = multi_inners(multi);
        U32 host = leaf_child ? multi_leaves(multi)[left].parent : inners[left].parent;
        return multi_insert_into_parent(multi, head, host, left, right, leaf_child);
    }
    U32 pos = inner->count;
    for (U32 i = 0; i < inner->count; ++i) {
        if (inner->child[i] == left) {
            pos = i + 1u;
            break;
        }
    }
    for (U32 i = inner->count; i > pos; --i) {
        inner->child[i] = inner->child[i - 1u];
        inner->size[i] = inner->size[i - 1u];
    }
    inner->child[pos] = right;
    inner->count += 1;
    if (leaf_child) multi_leaves(multi)[right].parent = parent;
    else inners[right].parent = parent;
    multi_refresh_size(multi, right, leaf_child);
    multi_refresh_size(multi, left, leaf_child);
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
static Status multi_split_leaf(MultiComp<Parent, Child>* multi, U32 leaf) noexcept {
    MultiLeaf* leaves = multi_leaves(multi);
    if (leaves == nullptr || leaf >= multi->leaf_used) return Status::BadArg;
    U32 neu = multi_leaf_alloc(multi);
    if (neu == id_none()) return Status::Full;
    leaves = multi_leaves(multi);
    U32 mid = leaves[leaf].count / 2u;
    U32 move = leaves[leaf].count - mid;
    for (U32 i = 0; i < move; ++i) leaves[neu].child[i] = leaves[leaf].child[mid + i];
    leaves[neu].count = move;
    leaves[leaf].count = mid;
    leaves[neu].next = leaves[leaf].next;
    leaves[leaf].next = neu;
    leaves[neu].parent = leaves[leaf].parent;
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
static U32 multi_split_inner(MultiComp<Parent, Child>* multi, U32 node) noexcept {
    MultiInner* inners = multi_inners(multi);
    if (inners == nullptr || node >= multi->inner_used) return id_none();
    U32 neu = multi_inner_alloc(multi);
    if (neu == id_none()) return id_none();
    inners = multi_inners(multi);
    U32 mid = inners[node].count / 2u;
    U32 move = inners[node].count - mid;
    for (U32 i = 0; i < move; ++i) {
        inners[neu].child[i] = inners[node].child[mid + i];
        inners[neu].size[i] = inners[node].size[mid + i];
        if (inners[node].leaf) multi_leaves(multi)[inners[neu].child[i]].parent = neu;
        else inners[inners[neu].child[i]].parent = neu;
    }
    inners[neu].count = move;
    inners[neu].leaf = inners[node].leaf;
    inners[neu].parent = inners[node].parent;
    inners[node].count = mid;
    return neu;
}

template<TypeID Parent, TypeID Child>
static Status multi_tree_insert(MultiComp<Parent, Child>* multi, MultiHead* head, U32 index, U32 packed) noexcept {
    U32 leaf = 0;
    U32 local = 0;
    if (!multi_find_leaf(multi, head->ref, false, index, &leaf, &local)) return Status::BadArg;
    MultiLeaf* leaves = multi_leaves(multi);
    if (leaves[leaf].count >= multi_leaf_width()) {
        if (multi_split_leaf(multi, leaf) != Status::Ok) return Status::Full;
        leaves = multi_leaves(multi);
        U32 neu = leaves[leaf].next;
        MultiHead tmp = *head;
        if (multi_insert_into_parent(multi, &tmp, leaves[leaf].parent, leaf, neu, true) != Status::Ok) return Status::Full;
        head->ref = tmp.ref;
        if (!multi_find_leaf(multi, head->ref, false, index, &leaf, &local)) return Status::BadArg;
        leaves = multi_leaves(multi);
    }
    for (U32 i = leaves[leaf].count; i > local; --i) leaves[leaf].child[i] = leaves[leaf].child[i - 1u];
    leaves[leaf].child[local] = packed;
    leaves[leaf].count += 1;
    multi_refresh_size(multi, leaf, true);
    head->count += 1;
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
static Void multi_remove_from_parent(MultiComp<Parent, Child>* multi, MultiHead* head, U32 parent, U32 child) noexcept {
    if (parent == id_none()) return;
    MultiInner* inners = multi_inners(multi);
    MultiInner* inner = &inners[parent];
    U32 pos = inner->count;
    for (U32 i = 0; i < inner->count; ++i) {
        if (inner->child[i] == child) {
            pos = i;
            break;
        }
    }
    if (pos == inner->count) return;
    for (U32 i = pos; i + 1u < inner->count; ++i) {
        inner->child[i] = inner->child[i + 1u];
        inner->size[i] = inner->size[i + 1u];
    }
    inner->count -= 1;
    if (inner->parent == id_none() && inner->count == 1u) {
        U32 only = inner->child[0];
        if (inner->leaf) {
            // keep single leaf under root until demote
        } else {
            inners[only].parent = id_none();
            head->ref = only;
            multi_inner_release(multi, parent);
            return;
        }
    }
    multi_refresh_size(multi, parent, false);
}

template<TypeID Parent, TypeID Child>
static Status multi_rebalance_leaf(MultiComp<Parent, Child>* multi, MultiHead* head, U32 leaf) noexcept {
    MultiLeaf* leaves = multi_leaves(multi);
    MultiInner* inners = multi_inners(multi);
    if (leaves[leaf].parent == id_none()) return Status::Ok;
    if (leaves[leaf].count >= multi_min_fill()) return Status::Ok;
    MultiInner* parent = &inners[leaves[leaf].parent];
    U32 pos = parent->count;
    for (U32 i = 0; i < parent->count; ++i) if (parent->child[i] == leaf) pos = i;
    if (pos > 0) {
        U32 left = parent->child[pos - 1u];
        if (leaves[left].count > multi_min_fill()) {
            for (U32 i = leaves[leaf].count; i > 0; --i) leaves[leaf].child[i] = leaves[leaf].child[i - 1u];
            leaves[leaf].child[0] = leaves[left].child[leaves[left].count - 1u];
            leaves[leaf].count += 1;
            leaves[left].count -= 1;
            multi_refresh_size(multi, leaf, true);
            multi_refresh_size(multi, left, true);
            return Status::Ok;
        }
    }
    if (pos + 1u < parent->count) {
        U32 right = parent->child[pos + 1u];
        if (leaves[right].count > multi_min_fill()) {
            leaves[leaf].child[leaves[leaf].count] = leaves[right].child[0];
            leaves[leaf].count += 1;
            for (U32 i = 0; i + 1u < leaves[right].count; ++i) leaves[right].child[i] = leaves[right].child[i + 1u];
            leaves[right].count -= 1;
            multi_refresh_size(multi, leaf, true);
            multi_refresh_size(multi, right, true);
            return Status::Ok;
        }
    }
    if (pos > 0) {
        U32 left = parent->child[pos - 1u];
        for (U32 i = 0; i < leaves[leaf].count; ++i) leaves[left].child[leaves[left].count + i] = leaves[leaf].child[i];
        leaves[left].count += leaves[leaf].count;
        leaves[left].next = leaves[leaf].next;
        multi_leaf_release(multi, leaf);
        multi_remove_from_parent(multi, head, leaves[left].parent, leaf);
        multi_refresh_size(multi, left, true);
        return Status::Ok;
    }
    if (pos + 1u < parent->count) {
        U32 right = parent->child[pos + 1u];
        for (U32 i = 0; i < leaves[right].count; ++i) leaves[leaf].child[leaves[leaf].count + i] = leaves[right].child[i];
        leaves[leaf].count += leaves[right].count;
        leaves[leaf].next = leaves[right].next;
        multi_leaf_release(multi, right);
        multi_remove_from_parent(multi, head, leaves[leaf].parent, right);
        multi_refresh_size(multi, leaf, true);
    }
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
static Void multi_collapse_inners(MultiComp<Parent, Child>* multi, MultiHead* head, U32 node) noexcept {
    while (node != id_none()) {
        MultiInner* inners = multi_inners(multi);
        if (inners == nullptr || node >= multi->inner_used) return;
        U32 parent = inners[node].parent;
        if (inners[node].count == 0u) {
            if (parent != id_none()) multi_remove_from_parent(multi, head, parent, node);
            multi_inner_release(multi, node);
            node = parent;
            continue;
        }
        if (inners[node].count == 1u && parent != id_none()) {
            U32 only = inners[node].child[0];
            Bool child_leaf = inners[node].leaf != 0;
            MultiInner* host = &multi_inners(multi)[parent];
            for (U32 i = 0; i < host->count; ++i) {
                if (host->child[i] == node) {
                    host->child[i] = only;
                    break;
                }
            }
            if (child_leaf) multi_leaves(multi)[only].parent = parent;
            else multi_inners(multi)[only].parent = parent;
            multi_inner_release(multi, node);
            multi_refresh_size(multi, only, child_leaf);
            node = parent;
            continue;
        }
        if (inners[node].count == 1u && parent == id_none() && inners[node].leaf == 0u) {
            U32 only = inners[node].child[0];
            multi_inners(multi)[only].parent = id_none();
            head->ref = only;
            multi_inner_release(multi, node);
            return;
        }
        node = parent;
    }
}

template<TypeID Parent, TypeID Child>
static Status multi_tree_remove(MultiComp<Parent, Child>* multi, MultiHead* head, U32 index) noexcept {
    U32 leaf = 0;
    U32 local = 0;
    if (!multi_find_leaf(multi, head->ref, false, index, &leaf, &local)) return Status::BadArg;
    MultiLeaf* leaves = multi_leaves(multi);
    if (local >= leaves[leaf].count) return Status::BadArg;
    for (U32 i = local; i + 1u < leaves[leaf].count; ++i) leaves[leaf].child[i] = leaves[leaf].child[i + 1u];
    leaves[leaf].count -= 1;
    head->count -= 1;
    multi_refresh_size(multi, leaf, true);
    return multi_rebalance_leaf(multi, head, leaf);
}

template<TypeID Parent, TypeID Child>
static Status multi_rebuild_tree(MultiComp<Parent, Child>* multi, MultiHead* head) noexcept {
    U32 n = head->count;
    if (n <= 32u) return multi_demote(multi, head);
    U32 off = ecs_arena_alloc(multi->arena, sizeof(U32) * n, 4);
    if (off == id_none()) return Status::Full;
    U32* tmp = static_cast<U32*>(ecs_arena_at(multi->arena, off));
    if (tmp == nullptr) return Status::Full;
    U32 got = 0;
    if (multi_collect(multi, head->ref, false, tmp, &got) != Status::Ok || got != n) return Status::BadArg;
    U32 leaf_n = (n + 15u) / 16u;
    U32 leaf_off = ecs_arena_alloc(multi->arena, sizeof(U32) * leaf_n, 4);
    if (leaf_off == id_none()) return Status::Full;
    for (U32 i = 0; i < leaf_n; ++i) {
        U32 leaf = multi_leaf_alloc(multi);
        if (leaf == id_none()) return Status::Full;
        U32* leaves = static_cast<U32*>(ecs_arena_at(multi->arena, leaf_off));
        tmp = static_cast<U32*>(ecs_arena_at(multi->arena, off));
        leaves[i] = leaf;
        MultiLeaf* slot = &multi_leaves(multi)[leaf];
        U32 take = n - i * 16u;
        if (take > 16u) take = 16u;
        slot->count = take;
        for (U32 k = 0; k < take; ++k) slot->child[k] = tmp[i * 16u + k];
        slot->next = id_none();
    }
    {
        U32* leaves = static_cast<U32*>(ecs_arena_at(multi->arena, leaf_off));
        for (U32 i = 0; i + 1u < leaf_n; ++i) multi_leaves(multi)[leaves[i]].next = leaves[i + 1u];
    }
    multi_release_tree(multi, head->ref, false);
    U32 level_n = leaf_n;
    U32 level_off = leaf_off;
    Bool leaf_level = true;
    while (level_n > 1u) {
        U32 parent_n = (level_n + 15u) / 16u;
        U32 parent_off = ecs_arena_alloc(multi->arena, sizeof(U32) * parent_n, 4);
        if (parent_off == id_none()) return Status::Full;
        for (U32 i = 0; i < parent_n; ++i) {
            U32 node = multi_inner_alloc(multi);
            if (node == id_none()) return Status::Full;
            U32* parents = static_cast<U32*>(ecs_arena_at(multi->arena, parent_off));
            U32* level = static_cast<U32*>(ecs_arena_at(multi->arena, level_off));
            parents[i] = node;
            MultiInner* inner = &multi_inners(multi)[node];
            U32 take = level_n - i * 16u;
            if (take > 16u) take = 16u;
            inner->count = take;
            inner->leaf = leaf_level ? 1u : 0u;
            inner->parent = id_none();
            for (U32 k = 0; k < take; ++k) {
                inner->child[k] = level[i * 16u + k];
                if (leaf_level) {
                    multi_leaves(multi)[inner->child[k]].parent = node;
                    inner->size[k] = multi_leaves(multi)[inner->child[k]].count;
                } else {
                    multi_inners(multi)[inner->child[k]].parent = node;
                    inner->size[k] = multi_inner_size(multi, inner->child[k]);
                }
            }
        }
        level_n = parent_n;
        level_off = parent_off;
        leaf_level = false;
    }
    head->ref = *static_cast<U32*>(ecs_arena_at(multi->arena, level_off));
    head->kind = multi_kind_tree();
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
static Status multi_promote(MultiComp<Parent, Child>* multi, MultiHead* head) noexcept {
    U32* src = multi_pool_data(multi, 6u);
    if (src == nullptr || head->ref >= multi->slab[5].used) return Status::BadArg;
    U32 tmp[32];
    src = src + head->ref * 32u;
    for (U32 i = 0; i < 32u; ++i) tmp[i] = src[i];
    U32 leaf0 = multi_leaf_alloc(multi);
    U32 leaf1 = multi_leaf_alloc(multi);
    U32 root = multi_inner_alloc(multi);
    if (leaf0 == id_none() || leaf1 == id_none() || root == id_none()) return Status::Full;
    MultiLeaf* leaves = multi_leaves(multi);
    MultiInner* inners = multi_inners(multi);
    for (U32 i = 0; i < 16u; ++i) leaves[leaf0].child[i] = tmp[i];
    for (U32 i = 0; i < 16u; ++i) leaves[leaf1].child[i] = tmp[16u + i];
    leaves[leaf0].count = 16u;
    leaves[leaf1].count = 16u;
    leaves[leaf0].next = leaf1;
    leaves[leaf0].parent = root;
    leaves[leaf1].parent = root;
    inners[root].count = 2u;
    inners[root].leaf = 1u;
    inners[root].child[0] = leaf0;
    inners[root].child[1] = leaf1;
    inners[root].size[0] = 16u;
    inners[root].size[1] = 16u;
    inners[root].parent = id_none();
    multi_pool_release(multi, 6u, head->ref);
    head->kind = multi_kind_tree();
    head->ref = root;
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
static Status multi_collect(const MultiComp<Parent, Child>* multi, U32 node, Bool leaf, U32* out, U32* n) noexcept {
    if (leaf) {
        const MultiLeaf* leaves = multi_leaves(multi);
        if (leaves == nullptr || node >= multi->leaf_used) return Status::BadArg;
        for (U32 i = 0; i < leaves[node].count; ++i) out[(*n)++] = leaves[node].child[i];
        return Status::Ok;
    }
    const MultiInner* inners = multi_inners(multi);
    if (inners == nullptr || node >= multi->inner_used) return Status::BadArg;
    for (U32 i = 0; i < inners[node].count; ++i) {
        if (multi_collect(multi, inners[node].child[i], inners[node].leaf != 0, out, n) != Status::Ok) return Status::BadArg;
    }
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
static Void multi_release_tree(MultiComp<Parent, Child>* multi, U32 node, Bool leaf) noexcept {
    if (leaf) {
        multi_leaf_release(multi, node);
        return;
    }
    MultiInner* inners = multi_inners(multi);
    if (inners == nullptr || node >= multi->inner_used) return;
    U32 count = inners[node].count;
    Bool child_leaf = inners[node].leaf != 0;
    U32 kids[16];
    for (U32 i = 0; i < count; ++i) kids[i] = inners[node].child[i];
    for (U32 i = 0; i < count; ++i) multi_release_tree(multi, kids[i], child_leaf);
    multi_inner_release(multi, node);
}

template<TypeID Parent, TypeID Child>
static Status multi_demote(MultiComp<Parent, Child>* multi, MultiHead* head) noexcept {
    U32 tmp[32];
    U32 n = 0;
    if (multi_collect(multi, head->ref, false, tmp, &n) != Status::Ok) return Status::BadArg;
    if (n > 32u) return Status::BadArg;
    U32 kind = multi_kind_for_count(n);
    U32 ref = id_none();
    if (n != 0) {
        ref = multi_pool_alloc(multi, kind);
        if (ref == id_none()) return Status::Full;
        U32* dst = multi_pool_data(multi, kind) + ref * multi_slab_width(kind);
        for (U32 i = 0; i < n; ++i) dst[i] = tmp[i];
    }
    multi_release_tree(multi, head->ref, false);
    head->count = n;
    head->kind = kind;
    head->ref = ref;
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
static Status multi_slab_insert(MultiComp<Parent, Child>* multi, MultiHead* head, U32 index, U32 packed) noexcept {
    U32 next_count = head->count + 1u;
    U32 next_kind = multi_kind_for_count(next_count);
    if (head->kind == multi_kind_empty()) {
        U32 ref = multi_pool_alloc(multi, next_kind);
        if (ref == id_none()) return Status::Full;
        U32* dst = multi_pool_data(multi, next_kind) + ref * multi_slab_width(next_kind);
        dst[0] = packed;
        head->count = 1u;
        head->kind = next_kind;
        head->ref = ref;
        return Status::Ok;
    }
    if (next_kind == multi_kind_tree()) {
        if (multi_promote(multi, head) != Status::Ok) return Status::Full;
        return multi_tree_insert(multi, head, index, packed);
    }
    U32 old_kind = head->kind;
    U32 old_ref = head->ref;
    U32 old_count = head->count;
    if (next_kind != old_kind) {
        U32 tmp[32];
        U32* src = multi_pool_data(multi, old_kind) + old_ref * multi_slab_width(old_kind);
        for (U32 i = 0; i < old_count; ++i) tmp[i] = src[i];
        U32 ref = multi_pool_alloc(multi, next_kind);
        if (ref == id_none()) return Status::Full;
        U32* dst = multi_pool_data(multi, next_kind) + ref * multi_slab_width(next_kind);
        for (U32 i = 0; i < index; ++i) dst[i] = tmp[i];
        dst[index] = packed;
        for (U32 i = index; i < old_count; ++i) dst[i + 1u] = tmp[i];
        multi_pool_release(multi, old_kind, old_ref);
        head->kind = next_kind;
        head->ref = ref;
        head->count = next_count;
        return Status::Ok;
    }
    U32* src = multi_pool_data(multi, head->kind) + head->ref * multi_slab_width(head->kind);
    for (U32 i = head->count; i > index; --i) src[i] = src[i - 1u];
    src[index] = packed;
    head->count = next_count;
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
static Status multi_slab_remove(MultiComp<Parent, Child>* multi, MultiHead* head, U32 index) noexcept {
    U32* src = multi_pool_data(multi, head->kind) + head->ref * multi_slab_width(head->kind);
    for (U32 i = index; i + 1u < head->count; ++i) src[i] = src[i + 1u];
    head->count -= 1;
    U32 next_kind = multi_kind_for_count(head->count);
    if (next_kind == multi_kind_empty()) {
        multi_pool_release(multi, head->kind, head->ref);
        head->kind = multi_kind_empty();
        head->ref = id_none();
        return Status::Ok;
    }
    if (next_kind != head->kind) {
        U32 tmp[32];
        U32 old_kind = head->kind;
        U32 old_ref = head->ref;
        src = multi_pool_data(multi, old_kind) + old_ref * multi_slab_width(old_kind);
        for (U32 i = 0; i < head->count; ++i) tmp[i] = src[i];
        U32 ref = multi_pool_alloc(multi, next_kind);
        if (ref == id_none()) return Status::Full;
        U32* dst = multi_pool_data(multi, next_kind) + ref * multi_slab_width(next_kind);
        for (U32 i = 0; i < head->count; ++i) dst[i] = tmp[i];
        multi_pool_release(multi, old_kind, old_ref);
        head->kind = next_kind;
        head->ref = ref;
    }
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
Status multi_init(MultiComp<Parent, Child>* multi, EcsArena* arena) noexcept {
    if (multi == nullptr || arena == nullptr || arena->ptr == nullptr) return Status::BadArg;
    mem_set(multi, 0, sizeof(MultiComp<Parent, Child>));
    multi->arena = arena;
    if (sparse_init(&multi->head) != Status::Ok) return Status::BadArg;
    for (U32 i = 0; i < 6u; ++i) {
        multi->slab[i].width = multi_slab_width(i + 1u);
        multi->slab[i].data = id_none();
        multi->slab[i].free = id_none();
    }
    multi->leaf = id_none();
    multi->inner = id_none();
    multi->leaf_free = id_none();
    multi->inner_free = id_none();
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
static MultiHead multi_head_of(const MultiComp<Parent, Child>* multi, Parent parent) noexcept {
    MultiHead head = sparse_get(&multi->head, multi->arena, id_index(parent), MultiHead{});
    if (head.count != 0 && head.gen != get_generation(parent)) return MultiHead{};
    return head;
}

template<TypeID Parent, TypeID Child>
U32 multi_count(const MultiComp<Parent, Child>* multi, Parent parent) noexcept {
    if (multi == nullptr || is_invalid(parent)) return 0;
    return multi_head_of(multi, parent).count;
}

template<TypeID Parent, TypeID Child>
Status multi_get(const MultiComp<Parent, Child>* multi, Parent parent, U32 index, Child* out) noexcept {
    if (out == nullptr) return Status::BadArg;
    *out = Child{};
    if (multi == nullptr || is_invalid(parent)) return Status::BadArg;
    MultiHead head = multi_head_of(multi, parent);
    if (index >= head.count) return Status::NotFound;
    U32 bits = id_none();
    if (head.kind == multi_kind_tree()) bits = multi_tree_at(multi, head.ref, index);
    else if (head.kind != multi_kind_empty()) {
        const U32* data = multi_pool_data(multi, head.kind);
        if (data != nullptr && head.ref < multi->slab[head.kind - 1u].used) bits = data[head.ref * multi_slab_width(head.kind) + index];
    }
    if (bits == id_none()) return Status::NotFound;
    *out = multi_unpack_child<Child>(bits);
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
Child multi_at(const MultiComp<Parent, Child>* multi, Parent parent, U32 index) noexcept {
    Child child{};
    if (multi_get(multi, parent, index, &child) != Status::Ok) return Child{};
    return child;
}

template<TypeID Parent, TypeID Child>
Status multi_insert(MultiComp<Parent, Child>* multi, Parent parent, U32 index, Child child) noexcept {
    if (multi == nullptr || multi->arena == nullptr || is_invalid(parent) || is_invalid(child)) return Status::BadArg;
    U32 key = id_index(parent);
    MultiHead stored = sparse_get(&multi->head, multi->arena, key, MultiHead{});
    if (stored.count != 0 && stored.gen != get_generation(parent)) {
        if (stored.kind == multi_kind_tree()) multi_release_tree(multi, stored.ref, false);
        else if (stored.kind != multi_kind_empty()) multi_pool_release(multi, stored.kind, stored.ref);
        stored = MultiHead{};
    }
    MultiHead head = stored;
    if (index > head.count) return Status::BadArg;
    U32 packed = multi_pack_child(child);
    Status st = Status::Ok;
    if (head.kind == multi_kind_tree()) st = multi_tree_insert(multi, &head, index, packed);
    else st = multi_slab_insert(multi, &head, index, packed);
    if (st != Status::Ok) return st;
    head.gen = get_generation(parent);
    return sparse_set(&multi->head, multi->arena, key, head);
}

template<TypeID Parent, TypeID Child>
Status multi_push(MultiComp<Parent, Child>* multi, Parent parent, Child child) noexcept {
    return multi_insert(multi, parent, multi_count(multi, parent), child);
}

template<TypeID Parent, TypeID Child>
Status multi_remove(MultiComp<Parent, Child>* multi, Parent parent, U32 index) noexcept {
    if (multi == nullptr || is_invalid(parent)) return Status::BadArg;
    U32 key = id_index(parent);
    MultiHead head = sparse_get(&multi->head, multi->arena, key, MultiHead{});
    if (head.count != 0 && head.gen != get_generation(parent)) return Status::BadArg;
    if (index >= head.count) return Status::BadArg;
    Status st = Status::Ok;
    if (head.kind == multi_kind_tree()) {
        st = multi_tree_remove(multi, &head, index);
        if (st == Status::Ok && head.count <= 32u) st = multi_demote(multi, &head);
        else if (st == Status::Ok) st = multi_rebuild_tree(multi, &head);
    } else {
        st = multi_slab_remove(multi, &head, index);
    }
    if (st != Status::Ok) return st;
    if (head.count == 0) return sparse_del(&multi->head, multi->arena, key);
    head.gen = get_generation(parent);
    return sparse_set(&multi->head, multi->arena, key, head);
}

template<TypeID Parent, TypeID Child>
Status multi_set(MultiComp<Parent, Child>* multi, Parent parent, U32 index, Child child) noexcept {
    if (multi == nullptr || is_invalid(parent) || is_invalid(child)) return Status::BadArg;
    MultiHead head = sparse_get(&multi->head, multi->arena, id_index(parent), MultiHead{});
    if (head.count != 0 && head.gen != get_generation(parent)) return Status::BadArg;
    if (index >= head.count) return Status::BadArg;
    U32 packed = multi_pack_child(child);
    if (head.kind == multi_kind_tree()) {
        U32 leaf = 0;
        U32 local = 0;
        if (!multi_find_leaf(multi, head.ref, false, index, &leaf, &local)) return Status::BadArg;
        MultiLeaf* leaves = multi_leaves(multi);
        if (leaves == nullptr || local >= leaves[leaf].count) return Status::BadArg;
        leaves[leaf].child[local] = packed;
        return Status::Ok;
    }
    U32* data = multi_pool_data(multi, head.kind);
    if (data == nullptr) return Status::BadArg;
    data[head.ref * multi_slab_width(head.kind) + index] = packed;
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
Status multi_clear(MultiComp<Parent, Child>* multi, Parent parent) noexcept {
    if (multi == nullptr || is_invalid(parent)) return Status::BadArg;
    U32 key = id_index(parent);
    MultiHead head = sparse_get(&multi->head, multi->arena, key, MultiHead{});
    if (head.count != 0 && head.gen != get_generation(parent)) return Status::BadArg;
    if (head.kind == multi_kind_empty()) return Status::Ok;
    if (head.kind == multi_kind_tree()) multi_release_tree(multi, head.ref, false);
    else multi_pool_release(multi, head.kind, head.ref);
    return sparse_del(&multi->head, multi->arena, key);
}

template<TypeID Parent, TypeID Child>
MultiStats multi_slab_stats(const MultiComp<Parent, Child>* multi, U32 kind) noexcept {
    if (multi == nullptr || kind == 0 || kind > 6u) return MultiStats{};
    return multi->slab[kind - 1u].stats;
}

template<TypeID Parent, TypeID Child>
static U32 multi_free_len_pool(const MultiComp<Parent, Child>* multi, U32 kind) noexcept {
    const MultiPool* pool = &multi->slab[kind - 1u];
    const U32* data = multi_pool_data(multi, kind);
    U32 n = 0;
    U32 ref = pool->free;
    while (ref != id_none() && data != nullptr && n <= pool->used) {
        if (ref >= pool->used) return id_none();
        ref = data[ref * pool->width];
        n += 1;
    }
    return n;
}

template<TypeID Parent, TypeID Child>
Bool multi_stats_ok(const MultiComp<Parent, Child>* multi) noexcept {
    if (multi == nullptr) return false;
    for (U32 kind = 1; kind <= 6u; ++kind) {
        const MultiPool* pool = &multi->slab[kind - 1u];
        U32 free_n = multi_free_len_pool(multi, kind);
        if (free_n == id_none()) return false;
        if (pool->stats.used != pool->used) return false;
        if (pool->stats.free != free_n) return false;
        if (pool->stats.live + pool->stats.free != pool->stats.used) return false;
        if (pool->stats.allocs < pool->stats.live) return false;
        if (pool->stats.releases > pool->stats.allocs) return false;
    }
    if (multi->leaf_stats.used != multi->leaf_used) return false;
    if (multi->inner_stats.used != multi->inner_used) return false;
    if (multi->leaf_stats.live + multi->leaf_stats.free != multi->leaf_stats.used) return false;
    if (multi->inner_stats.live + multi->inner_stats.free != multi->inner_stats.used) return false;
    return true;
}

template<TypeID Parent, TypeID Child>
Bool multi_check(const MultiComp<Parent, Child>* multi, Parent parent) noexcept {
    if (multi == nullptr || is_invalid(parent)) return false;
    MultiHead head = multi_head_of(multi, parent);
    if (head.count == 0) return head.kind == multi_kind_empty();
    if (head.kind != multi_kind_for_count(head.count) && !(head.kind == multi_kind_tree() && head.count > 32u)) return false;
    for (U32 i = 0; i < head.count; ++i) {
        if (is_invalid(multi_at(multi, parent, i))) return false;
    }
    return true;
}

} // namespace pe
