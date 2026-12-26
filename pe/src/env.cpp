#include "pe/env.hpp"
#include "pe/ir.hpp"
#include "pe/sym.hpp"

namespace pe {

static Status env_grow(Env* env, U32 need) noexcept {
    if (need <= env->cap) return Status::Ok;
    U32 cap = env->cap == 0 ? 16u : env->cap;
    while (cap < need) cap *= 2u;
    EnvNode* next = static_cast<EnvNode*>(arena_alloc(env->arena, sizeof(EnvNode) * cap, alignof(EnvNode)));
    if (next == nullptr) return Status::Full;
    for (U32 i = 0; i < env->count; ++i) next[i] = env->nodes[i];
    env->nodes = next;
    env->cap = cap;
    return Status::Ok;
}

static U32 env_height(const Env* env, EnvRoot root) noexcept {
    if (env_none(root)) return 0;
    return env->nodes[root.idx].height;
}

static U32 env_max(U32 a, U32 b) noexcept { return a > b ? a : b; }

static Status env_make(Env* env, EnvKey key, StoreAddr addr, EnvRoot left, EnvRoot right, EnvRoot* out) noexcept {
    if (env_grow(env, env->count + 1u) != Status::Ok) return Status::Full;
    U32 id = env->count++;
    env->nodes[id].key = key;
    env->nodes[id].addr = addr;
    env->nodes[id].left = left;
    env->nodes[id].right = right;
    env->nodes[id].height = env_max(env_height(env, left), env_height(env, right)) + 1u;
    *out = env_root(id);
    return Status::Ok;
}

static I32 env_balance(const Env* env, EnvRoot root) noexcept {
    if (env_none(root)) return 0;
    return static_cast<I32>(env_height(env, env->nodes[root.idx].left)) - static_cast<I32>(env_height(env, env->nodes[root.idx].right));
}

static Status env_rotate_right(Env* env, EnvRoot root, EnvRoot* out) noexcept {
    EnvRoot left = env->nodes[root.idx].left;
    EnvRoot new_right = EnvRoot{0xffffffffu};
    if (env_make(env, env->nodes[root.idx].key, env->nodes[root.idx].addr, env->nodes[left.idx].right, env->nodes[root.idx].right, &new_right) != Status::Ok) return Status::Full;
    return env_make(env, env->nodes[left.idx].key, env->nodes[left.idx].addr, env->nodes[left.idx].left, new_right, out);
}

static Status env_rotate_left(Env* env, EnvRoot root, EnvRoot* out) noexcept {
    EnvRoot right = env->nodes[root.idx].right;
    EnvRoot new_left = EnvRoot{0xffffffffu};
    if (env_make(env, env->nodes[root.idx].key, env->nodes[root.idx].addr, env->nodes[root.idx].left, env->nodes[right.idx].left, &new_left) != Status::Ok) return Status::Full;
    return env_make(env, env->nodes[right.idx].key, env->nodes[right.idx].addr, new_left, env->nodes[right.idx].right, out);
}

static Status env_rebalance(Env* env, EnvRoot root, EnvRoot* out) noexcept {
    I32 bal = env_balance(env, root);
    if (bal > 1) {
        EnvRoot left = env->nodes[root.idx].left;
        if (env_balance(env, left) < 0) {
            EnvRoot rotated = EnvRoot{0xffffffffu};
            if (env_rotate_left(env, left, &rotated) != Status::Ok) return Status::Full;
            EnvRoot rebuilt = EnvRoot{0xffffffffu};
            if (env_make(env, env->nodes[root.idx].key, env->nodes[root.idx].addr, rotated, env->nodes[root.idx].right, &rebuilt) != Status::Ok) return Status::Full;
            return env_rotate_right(env, rebuilt, out);
        }
        return env_rotate_right(env, root, out);
    }
    if (bal < -1) {
        EnvRoot right = env->nodes[root.idx].right;
        if (env_balance(env, right) > 0) {
            EnvRoot rotated = EnvRoot{0xffffffffu};
            if (env_rotate_right(env, right, &rotated) != Status::Ok) return Status::Full;
            EnvRoot rebuilt = EnvRoot{0xffffffffu};
            if (env_make(env, env->nodes[root.idx].key, env->nodes[root.idx].addr, env->nodes[root.idx].left, rotated, &rebuilt) != Status::Ok) return Status::Full;
            return env_rotate_left(env, rebuilt, out);
        }
        return env_rotate_left(env, root, out);
    }
    *out = root;
    return Status::Ok;
}

Status env_init(Env* env, Arena* arena) noexcept {
    if (env == nullptr || arena == nullptr) return Status::BadArg;
    env->arena = arena;
    env->nodes = nullptr;
    env->count = 0;
    env->cap = 0;
    return Status::Ok;
}

StoreAddr env_find(const Env* env, EnvRoot root, EnvKey key) noexcept {
    while (!env_none(root)) {
        const EnvNode* node = &env->nodes[root.idx];
        if (key == node->key) return node->addr;
        root = key < node->key ? node->left : node->right;
    }
    return StoreAddr{0xffffffffu};
}

Status env_insert(Env* env, EnvRoot root, EnvKey key, StoreAddr addr, EnvRoot* next_root) noexcept {
    if (env == nullptr || next_root == nullptr) return Status::BadArg;
    if (env_none(root)) return env_make(env, key, addr, EnvRoot{0xffffffffu}, EnvRoot{0xffffffffu}, next_root);
    const EnvNode node = env->nodes[root.idx];
    EnvRoot left = node.left;
    EnvRoot right = node.right;
    StoreAddr stored = node.addr;
    if (key == node.key) stored = addr;
    else if (key < node.key) {
        if (env_insert(env, node.left, key, addr, &left) != Status::Ok) return Status::Full;
    } else {
        if (env_insert(env, node.right, key, addr, &right) != Status::Ok) return Status::Full;
    }
    EnvRoot rebuilt = EnvRoot{0xffffffffu};
    if (env_make(env, node.key, stored, left, right, &rebuilt) != Status::Ok) return Status::Full;
    return env_rebalance(env, rebuilt, next_root);
}

U32 env_count(const Env* env) noexcept { return env == nullptr ? 0 : env->count; }

EnvKey env_key_sym(SymId name) noexcept { return env_key(name_key(name)); }

EnvKey env_key_slot(IrSlotId slot) noexcept { return env_key(ir_slot_key(slot)); }

U32 store_addr_get(StoreAddr addr) noexcept { return addr.idx; }

Bool env_root_live(const Env* env, EnvRoot root) noexcept { return env != nullptr && !env_none(root) && root.idx < env->count; }

EnvNode env_node(const Env* env, EnvRoot root) noexcept {
    EnvNode empty{};
    empty.key = env_key(0);
    empty.addr = StoreAddr{0xffffffffu};
    empty.left = EnvRoot{0xffffffffu};
    empty.right = EnvRoot{0xffffffffu};
    empty.height = 0;
    if (env == nullptr || env_none(root) || root.idx >= env->count) return empty;
    return env->nodes[root.idx];
}

} // namespace pe
