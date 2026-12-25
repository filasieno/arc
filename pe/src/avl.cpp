#include "pe/avl.hpp"

namespace pe {

static Status avl_grow(AvlTree* tree, U32 need) noexcept {
    if (need <= tree->cap) return Status::Ok;
    U32 cap = tree->cap == 0 ? 16u : tree->cap;
    while (cap < need) cap *= 2u;
    AvlNode* next = static_cast<AvlNode*>(arena_alloc(tree->arena, sizeof(AvlNode) * cap, alignof(AvlNode)));
    if (next == nullptr) return Status::Full;
    for (U32 i = 0; i < tree->count; ++i) next[i] = tree->nodes[i];
    tree->nodes = next;
    tree->cap = cap;
    return Status::Ok;
}

static U32 avl_height(const AvlTree* tree, U32 root) noexcept {
    if (root == kNone) return 0;
    return tree->nodes[root].height;
}

static U32 avl_max(U32 a, U32 b) noexcept { return a > b ? a : b; }

static Status avl_make(AvlTree* tree, U32 key, U32 addr, U32 left, U32 right, U32* out) noexcept {
    if (avl_grow(tree, tree->count + 1u) != Status::Ok) return Status::Full;
    U32 id = tree->count++;
    tree->nodes[id].key = key;
    tree->nodes[id].addr = addr;
    tree->nodes[id].left = left;
    tree->nodes[id].right = right;
    tree->nodes[id].height = avl_max(avl_height(tree, left), avl_height(tree, right)) + 1u;
    *out = id;
    return Status::Ok;
}

static I32 avl_balance(const AvlTree* tree, U32 root) noexcept {
    if (root == kNone) return 0;
    return static_cast<I32>(avl_height(tree, tree->nodes[root].left)) - static_cast<I32>(avl_height(tree, tree->nodes[root].right));
}

static Status avl_rotate_right(AvlTree* tree, U32 root, U32* out) noexcept {
    U32 left = tree->nodes[root].left;
    U32 new_right = kNone;
    if (avl_make(tree, tree->nodes[root].key, tree->nodes[root].addr, tree->nodes[left].right, tree->nodes[root].right, &new_right) != Status::Ok) return Status::Full;
    return avl_make(tree, tree->nodes[left].key, tree->nodes[left].addr, tree->nodes[left].left, new_right, out);
}

static Status avl_rotate_left(AvlTree* tree, U32 root, U32* out) noexcept {
    U32 right = tree->nodes[root].right;
    U32 new_left = kNone;
    if (avl_make(tree, tree->nodes[root].key, tree->nodes[root].addr, tree->nodes[root].left, tree->nodes[right].left, &new_left) != Status::Ok) return Status::Full;
    return avl_make(tree, tree->nodes[right].key, tree->nodes[right].addr, new_left, tree->nodes[right].right, out);
}

static Status avl_rebalance(AvlTree* tree, U32 root, U32* out) noexcept {
    I32 bal = avl_balance(tree, root);
    if (bal > 1) {
        U32 left = tree->nodes[root].left;
        if (avl_balance(tree, left) < 0) {
            U32 rotated = kNone;
            if (avl_rotate_left(tree, left, &rotated) != Status::Ok) return Status::Full;
            U32 rebuilt = kNone;
            if (avl_make(tree, tree->nodes[root].key, tree->nodes[root].addr, rotated, tree->nodes[root].right, &rebuilt) != Status::Ok) return Status::Full;
            return avl_rotate_right(tree, rebuilt, out);
        }
        return avl_rotate_right(tree, root, out);
    }
    if (bal < -1) {
        U32 right = tree->nodes[root].right;
        if (avl_balance(tree, right) > 0) {
            U32 rotated = kNone;
            if (avl_rotate_right(tree, right, &rotated) != Status::Ok) return Status::Full;
            U32 rebuilt = kNone;
            if (avl_make(tree, tree->nodes[root].key, tree->nodes[root].addr, tree->nodes[root].left, rotated, &rebuilt) != Status::Ok) return Status::Full;
            return avl_rotate_left(tree, rebuilt, out);
        }
        return avl_rotate_left(tree, root, out);
    }
    *out = root;
    return Status::Ok;
}

Status avl_init(AvlTree* tree, Arena* arena) noexcept {
    if (tree == nullptr || arena == nullptr) return Status::BadArg;
    tree->arena = arena;
    tree->nodes = nullptr;
    tree->count = 0;
    tree->cap = 0;
    return Status::Ok;
}

U32 avl_find(const AvlTree* tree, U32 root, U32 key) noexcept {
    while (root != kNone) {
        const AvlNode* node = &tree->nodes[root];
        if (key == node->key) return node->addr;
        root = key < node->key ? node->left : node->right;
    }
    return kNone;
}

Status avl_insert(AvlTree* tree, U32 root, U32 key, U32 addr, U32* next_root) noexcept {
    if (tree == nullptr || next_root == nullptr) return Status::BadArg;
    if (root == kNone) return avl_make(tree, key, addr, kNone, kNone, next_root);
    const AvlNode node = tree->nodes[root];
    U32 left = node.left;
    U32 right = node.right;
    U32 stored = node.addr;
    if (key == node.key) stored = addr;
    else if (key < node.key) {
        if (avl_insert(tree, node.left, key, addr, &left) != Status::Ok) return Status::Full;
    } else {
        if (avl_insert(tree, node.right, key, addr, &right) != Status::Ok) return Status::Full;
    }
    U32 rebuilt = kNone;
    if (avl_make(tree, node.key, stored, left, right, &rebuilt) != Status::Ok) return Status::Full;
    return avl_rebalance(tree, rebuilt, next_root);
}

} // namespace pe
