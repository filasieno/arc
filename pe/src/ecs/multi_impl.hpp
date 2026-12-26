#pragma once

#include "ecs/multi.hpp"
#include "ecs/sparse_impl.hpp"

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

static inline Status multi_pool_grow(MultiPool* pool, Arena* arena, U32 new_cap) noexcept {
    if (pool == nullptr || arena == nullptr) return Status::BadArg;
    if (new_cap <= pool->cap) return Status::Ok;
    U32* next = static_cast<U32*>(arena_alloc(arena, sizeof(U32) * new_cap * pool->width, 4));
    if (next == nullptr) return Status::Full;
    mem_set(next, 0, sizeof(U32) * new_cap * pool->width);
    if (pool->data != nullptr && pool->used != 0) mem_copy(next, pool->data, sizeof(U32) * pool->used * pool->width);
    pool->data = next;
    pool->cap = new_cap;
    return Status::Ok;
}

static inline U32 multi_pool_alloc(MultiPool* pool, Arena* arena) noexcept {
    if (pool->free != id_none()) {
        U32 ref = pool->free;
        pool->free = pool->data[ref * pool->width];
        mem_set(pool->data + ref * pool->width, 0, sizeof(U32) * pool->width);
        return ref;
    }
    if (pool->used >= pool->cap) {
        U32 next = pool->cap == 0 ? 8u : pool->cap * 2u;
        if (multi_pool_grow(pool, arena, next) != Status::Ok) return id_none();
    }
    U32 ref = pool->used;
    pool->used += 1;
    mem_set(pool->data + ref * pool->width, 0, sizeof(U32) * pool->width);
    return ref;
}

static inline Void multi_pool_release(MultiPool* pool, U32 ref) noexcept {
    if (pool == nullptr || pool->data == nullptr || ref >= pool->used) return;
    pool->data[ref * pool->width] = pool->free;
    pool->free = ref;
}

static inline Status multi_leaf_grow(MultiLeaf** leaf, U32* cap, Arena* arena, U32 new_cap) noexcept {
    if (new_cap <= *cap) return Status::Ok;
    MultiLeaf* next = static_cast<MultiLeaf*>(arena_alloc(arena, sizeof(MultiLeaf) * new_cap, alignof(MultiLeaf)));
    if (next == nullptr) return Status::Full;
    mem_set(next, 0, sizeof(MultiLeaf) * new_cap);
    if (*leaf != nullptr && *cap != 0) mem_copy(next, *leaf, sizeof(MultiLeaf) * *cap);
    *leaf = next;
    *cap = new_cap;
    return Status::Ok;
}

static inline Status multi_inner_grow(MultiInner** inner, U32* cap, Arena* arena, U32 new_cap) noexcept {
    if (new_cap <= *cap) return Status::Ok;
    MultiInner* next = static_cast<MultiInner*>(arena_alloc(arena, sizeof(MultiInner) * new_cap, alignof(MultiInner)));
    if (next == nullptr) return Status::Full;
    mem_set(next, 0, sizeof(MultiInner) * new_cap);
    if (*inner != nullptr && *cap != 0) mem_copy(next, *inner, sizeof(MultiInner) * *cap);
    *inner = next;
    *cap = new_cap;
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
static U32 multi_leaf_alloc(MultiComp<Parent, Child>* multi) noexcept {
    if (multi->leaf_free != id_none()) {
        U32 ref = multi->leaf_free;
        multi->leaf_free = multi->leaf[ref].next;
        mem_set(&multi->leaf[ref], 0, sizeof(MultiLeaf));
        multi->leaf[ref].next = id_none();
        return ref;
    }
    if (multi->leaf_used >= multi->leaf_cap) {
        U32 next = multi->leaf_cap == 0 ? 8u : multi->leaf_cap * 2u;
        if (multi_leaf_grow(&multi->leaf, &multi->leaf_cap, multi->arena, next) != Status::Ok) return id_none();
    }
    U32 ref = multi->leaf_used;
    multi->leaf_used += 1;
    mem_set(&multi->leaf[ref], 0, sizeof(MultiLeaf));
    multi->leaf[ref].next = id_none();
    return ref;
}

template<TypeID Parent, TypeID Child>
static U32 multi_inner_alloc(MultiComp<Parent, Child>* multi) noexcept {
    if (multi->inner_free != id_none()) {
        U32 ref = multi->inner_free;
        multi->inner_free = multi->inner[ref].child[0];
        mem_set(&multi->inner[ref], 0, sizeof(MultiInner));
        return ref;
    }
    if (multi->inner_used >= multi->inner_cap) {
        U32 next = multi->inner_cap == 0 ? 8u : multi->inner_cap * 2u;
        if (multi_inner_grow(&multi->inner, &multi->inner_cap, multi->arena, next) != Status::Ok) return id_none();
    }
    U32 ref = multi->inner_used;
    multi->inner_used += 1;
    mem_set(&multi->inner[ref], 0, sizeof(MultiInner));
    return ref;
}

template<TypeID Parent, TypeID Child>
static U32 multi_tree_at(const MultiComp<Parent, Child>* multi, U32 node, Bool leaf, U32 index) noexcept {
    if (leaf) {
        if (node >= multi->leaf_used || index >= multi->leaf[node].count) return id_none();
        return multi->leaf[node].child[index];
    }
    if (node >= multi->inner_used) return id_none();
    const MultiInner* inner = &multi->inner[node];
    for (U32 i = 0; i < inner->count; ++i) {
        if (index < inner->size[i]) return multi_tree_at(multi, inner->child[i], inner->leaf != 0, index);
        index -= inner->size[i];
    }
    return id_none();
}

template<TypeID Parent, TypeID Child>
static Status multi_tree_set(MultiComp<Parent, Child>* multi, U32 node, Bool leaf, U32 index, U32 child) noexcept {
    if (leaf) {
        if (node >= multi->leaf_used || index >= multi->leaf[node].count) return Status::BadArg;
        multi->leaf[node].child[index] = child;
        return Status::Ok;
    }
    if (node >= multi->inner_used) return Status::BadArg;
    MultiInner* inner = &multi->inner[node];
    for (U32 i = 0; i < inner->count; ++i) {
        if (index < inner->size[i]) return multi_tree_set(multi, inner->child[i], inner->leaf != 0, index, child);
        index -= inner->size[i];
    }
    return Status::BadArg;
}

template<TypeID Parent, TypeID Child>
static Status multi_promote(MultiComp<Parent, Child>* multi, MultiHead* head) noexcept {
    MultiPool* pool = &multi->slab[5];
    if (head->ref >= pool->used) return Status::BadArg;
    U32* src = pool->data + head->ref * pool->width;
    U32 leaf0 = multi_leaf_alloc(multi);
    U32 leaf1 = multi_leaf_alloc(multi);
    U32 root = multi_inner_alloc(multi);
    if (leaf0 == id_none() || leaf1 == id_none() || root == id_none()) return Status::Full;
    for (U32 i = 0; i < 16u; ++i) multi->leaf[leaf0].child[i] = src[i];
    for (U32 i = 0; i < 16u; ++i) multi->leaf[leaf1].child[i] = src[16u + i];
    multi->leaf[leaf0].count = 16u;
    multi->leaf[leaf1].count = 16u;
    multi->leaf[leaf0].next = leaf1;
    multi->inner[root].count = 2u;
    multi->inner[root].leaf = 1u;
    multi->inner[root].child[0] = leaf0;
    multi->inner[root].child[1] = leaf1;
    multi->inner[root].size[0] = 16u;
    multi->inner[root].size[1] = 16u;
    multi_pool_release(pool, head->ref);
    head->kind = multi_kind_tree();
    head->ref = root;
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
static Status multi_tree_push(MultiComp<Parent, Child>* multi, MultiHead* head, U32 child) noexcept {
    if (head->ref >= multi->inner_used) return Status::BadArg;
    MultiInner* root = &multi->inner[head->ref];
    if (root->leaf == 0) return Status::Full;
    U32 last = root->child[root->count - 1u];
    if (multi->leaf[last].count < multi_leaf_width()) {
        multi->leaf[last].child[multi->leaf[last].count] = child;
        multi->leaf[last].count += 1;
        root->size[root->count - 1u] += 1;
        head->count += 1;
        return Status::Ok;
    }
    if (root->count >= 16u) return Status::Full;
    U32 leaf = multi_leaf_alloc(multi);
    if (leaf == id_none()) return Status::Full;
    multi->leaf[leaf].child[0] = child;
    multi->leaf[leaf].count = 1u;
    multi->leaf[last].next = leaf;
    root->child[root->count] = leaf;
    root->size[root->count] = 1u;
    root->count += 1;
    head->count += 1;
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
Status multi_init(MultiComp<Parent, Child>* multi, Arena* arena) noexcept {
    if (multi == nullptr || arena == nullptr) return Status::BadArg;
    mem_set(multi, 0, sizeof(MultiComp<Parent, Child>));
    multi->arena = arena;
    if (sparse_init(&multi->head) != Status::Ok) return Status::BadArg;
    for (U32 i = 0; i < 6u; ++i) {
        multi->slab[i].width = multi_slab_width(i + 1u);
        multi->slab[i].free = id_none();
    }
    multi->leaf_free = id_none();
    multi->inner_free = id_none();
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
U32 multi_count(const MultiComp<Parent, Child>* multi, Parent parent) noexcept {
    if (multi == nullptr || is_invalid(parent)) return 0;
    MultiHead head = sparse_get(&multi->head, id_index(parent), MultiHead{});
    return head.count;
}

template<TypeID Parent, TypeID Child>
Child multi_at(const MultiComp<Parent, Child>* multi, Parent parent, U32 index) noexcept {
    if (multi == nullptr || is_invalid(parent)) return Child{};
    MultiHead head = sparse_get(&multi->head, id_index(parent), MultiHead{});
    if (index >= head.count) return Child{};
    U32 bits = id_none();
    if (head.kind == multi_kind_tree()) bits = multi_tree_at(multi, head.ref, false, index);
    else if (head.kind != multi_kind_empty()) {
        MultiPool pool = multi->slab[head.kind - 1u];
        if (head.ref < pool.used) bits = pool.data[head.ref * pool.width + index];
    }
    if (bits == id_none()) return Child{};
    return id_pack<Child>(bits & id_index_mask(), (bits >> id_gen_shift()) & id_gen_mask());
}

template<TypeID Parent, TypeID Child>
Status multi_push(MultiComp<Parent, Child>* multi, Parent parent, Child child) noexcept {
    if (multi == nullptr || multi->arena == nullptr || is_invalid(parent) || is_invalid(child)) return Status::BadArg;
    U32 key = id_index(parent);
    MultiHead head = sparse_get(&multi->head, key, MultiHead{});
    U32 packed = (get_generation(child) << id_gen_shift()) | id_index(child);
    if (head.kind == multi_kind_tree()) {
        Status st = multi_tree_push(multi, &head, packed);
        if (st != Status::Ok) return st;
        return sparse_set(&multi->head, multi->arena, key, head);
    }
    U32 next_count = head.count + 1u;
    U32 next_kind = multi_kind_for_count(next_count);
    if (head.kind == multi_kind_empty()) {
        MultiPool* pool = &multi->slab[next_kind - 1u];
        U32 ref = multi_pool_alloc(pool, multi->arena);
        if (ref == id_none()) return Status::Full;
        pool->data[ref * pool->width] = packed;
        head.count = 1u;
        head.kind = next_kind;
        head.ref = ref;
        return sparse_set(&multi->head, multi->arena, key, head);
    }
    if (next_kind == multi_kind_tree()) {
        if (multi_promote(multi, &head) != Status::Ok) return Status::Full;
        Status st = multi_tree_push(multi, &head, packed);
        if (st != Status::Ok) return st;
        return sparse_set(&multi->head, multi->arena, key, head);
    }
    if (next_kind != head.kind) {
        MultiPool* old_pool = &multi->slab[head.kind - 1u];
        MultiPool* new_pool = &multi->slab[next_kind - 1u];
        U32 ref = multi_pool_alloc(new_pool, multi->arena);
        if (ref == id_none()) return Status::Full;
        mem_copy(new_pool->data + ref * new_pool->width, old_pool->data + head.ref * old_pool->width, sizeof(U32) * head.count);
        new_pool->data[ref * new_pool->width + head.count] = packed;
        multi_pool_release(old_pool, head.ref);
        head.kind = next_kind;
        head.ref = ref;
        head.count = next_count;
        return sparse_set(&multi->head, multi->arena, key, head);
    }
    MultiPool* pool = &multi->slab[head.kind - 1u];
    pool->data[head.ref * pool->width + head.count] = packed;
    head.count = next_count;
    return sparse_set(&multi->head, multi->arena, key, head);
}

template<TypeID Parent, TypeID Child>
Status multi_set(MultiComp<Parent, Child>* multi, Parent parent, U32 index, Child child) noexcept {
    if (multi == nullptr || is_invalid(parent) || is_invalid(child)) return Status::BadArg;
    MultiHead head = sparse_get(&multi->head, id_index(parent), MultiHead{});
    if (index >= head.count) return Status::BadArg;
    U32 packed = (get_generation(child) << id_gen_shift()) | id_index(child);
    if (head.kind == multi_kind_tree()) return multi_tree_set(multi, head.ref, false, index, packed);
    MultiPool* pool = &multi->slab[head.kind - 1u];
    pool->data[head.ref * pool->width + index] = packed;
    return Status::Ok;
}

template<TypeID Parent, TypeID Child>
Status multi_clear(MultiComp<Parent, Child>* multi, Parent parent) noexcept {
    if (multi == nullptr || is_invalid(parent)) return Status::BadArg;
    U32 key = id_index(parent);
    MultiHead head = sparse_get(&multi->head, key, MultiHead{});
    if (head.kind == multi_kind_empty()) return Status::Ok;
    if (head.kind == multi_kind_tree()) {
        if (head.ref < multi->inner_used) {
            MultiInner* root = &multi->inner[head.ref];
            for (U32 i = 0; i < root->count; ++i) {
                U32 leaf = root->child[i];
                if (leaf < multi->leaf_used) {
                    multi->leaf[leaf].next = multi->leaf_free;
                    multi->leaf_free = leaf;
                }
            }
            root->child[0] = multi->inner_free;
            multi->inner_free = head.ref;
        }
    } else {
        multi_pool_release(&multi->slab[head.kind - 1u], head.ref);
    }
    return sparse_del(&multi->head, key);
}

} // namespace pe
