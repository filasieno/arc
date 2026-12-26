#include "pe/env.hpp"
#include "pe/ir.hpp"
#include "pe/sym.hpp"
#include "env_store.hpp"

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
    return env->nodes[EnvStore::root(root)].height;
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
    return static_cast<I32>(env_height(env, env->nodes[EnvStore::root(root)].left)) - static_cast<I32>(env_height(env, env->nodes[EnvStore::root(root)].right));
}

static Status env_rotate_right(Env* env, EnvRoot root, EnvRoot* out) noexcept {
    EnvRoot left = env->nodes[EnvStore::root(root)].left;
    EnvRoot new_right = EnvRoot{};
    if (env_make(env, env->nodes[EnvStore::root(root)].key, env->nodes[EnvStore::root(root)].addr, env->nodes[EnvStore::root(left)].right, env->nodes[EnvStore::root(root)].right, &new_right) != Status::Ok) return Status::Full;
    return env_make(env, env->nodes[EnvStore::root(left)].key, env->nodes[EnvStore::root(left)].addr, env->nodes[EnvStore::root(left)].left, new_right, out);
}

static Status env_rotate_left(Env* env, EnvRoot root, EnvRoot* out) noexcept {
    EnvRoot right = env->nodes[EnvStore::root(root)].right;
    EnvRoot new_left = EnvRoot{};
    if (env_make(env, env->nodes[EnvStore::root(root)].key, env->nodes[EnvStore::root(root)].addr, env->nodes[EnvStore::root(root)].left, env->nodes[EnvStore::root(right)].left, &new_left) != Status::Ok) return Status::Full;
    return env_make(env, env->nodes[EnvStore::root(right)].key, env->nodes[EnvStore::root(right)].addr, new_left, env->nodes[EnvStore::root(right)].right, out);
}

static Status env_rebalance(Env* env, EnvRoot root, EnvRoot* out) noexcept {
    I32 bal = env_balance(env, root);
    if (bal > 1) {
        EnvRoot left = env->nodes[EnvStore::root(root)].left;
        if (env_balance(env, left) < 0) {
            EnvRoot rotated = EnvRoot{};
            if (env_rotate_left(env, left, &rotated) != Status::Ok) return Status::Full;
            EnvRoot rebuilt = EnvRoot{};
            if (env_make(env, env->nodes[EnvStore::root(root)].key, env->nodes[EnvStore::root(root)].addr, rotated, env->nodes[EnvStore::root(root)].right, &rebuilt) != Status::Ok) return Status::Full;
            return env_rotate_right(env, rebuilt, out);
        }
        return env_rotate_right(env, root, out);
    }
    if (bal < -1) {
        EnvRoot right = env->nodes[EnvStore::root(root)].right;
        if (env_balance(env, right) > 0) {
            EnvRoot rotated = EnvRoot{};
            if (env_rotate_right(env, right, &rotated) != Status::Ok) return Status::Full;
            EnvRoot rebuilt = EnvRoot{};
            if (env_make(env, env->nodes[EnvStore::root(root)].key, env->nodes[EnvStore::root(root)].addr, env->nodes[EnvStore::root(root)].left, rotated, &rebuilt) != Status::Ok) return Status::Full;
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
        const EnvNode* node = &env->nodes[EnvStore::root(root)];
        if (key == node->key) return node->addr;
        root = key < node->key ? node->left : node->right;
    }
    return StoreAddr{};
}

Status env_insert(Env* env, EnvRoot root, EnvKey key, StoreAddr addr, EnvRoot* next_root) noexcept {
    if (env == nullptr || next_root == nullptr) return Status::BadArg;
    if (env_none(root)) return env_make(env, key, addr, EnvRoot{}, EnvRoot{}, next_root);
    const EnvNode node = env->nodes[EnvStore::root(root)];
    EnvRoot left = node.left;
    EnvRoot right = node.right;
    StoreAddr stored = node.addr;
    if (key == node.key) stored = addr;
    else if (key < node.key) {
        if (env_insert(env, node.left, key, addr, &left) != Status::Ok) return Status::Full;
    } else {
        if (env_insert(env, node.right, key, addr, &right) != Status::Ok) return Status::Full;
    }
    EnvRoot rebuilt = EnvRoot{};
    if (env_make(env, node.key, stored, left, right, &rebuilt) != Status::Ok) return Status::Full;
    return env_rebalance(env, rebuilt, next_root);
}

U32 env_count(const Env* env) noexcept { return env == nullptr ? 0 : env->count; }

Bool env_none(EnvRoot id) noexcept { return EnvStore::root(id) == id_none(); }
Bool store_addr_none(StoreAddr id) noexcept { return EnvStore::addr(id) == id_none(); }
Bool operator==(EnvRoot a, EnvRoot b) noexcept { return EnvStore::root(a) == EnvStore::root(b); }
Bool operator!=(EnvRoot a, EnvRoot b) noexcept { return EnvStore::root(a) != EnvStore::root(b); }
Bool operator==(EnvKey a, EnvKey b) noexcept { return EnvStore::key(a) == EnvStore::key(b); }
Bool operator!=(EnvKey a, EnvKey b) noexcept { return EnvStore::key(a) != EnvStore::key(b); }
Bool operator<(EnvKey a, EnvKey b) noexcept { return EnvStore::key(a) < EnvStore::key(b); }
Bool operator==(StoreAddr a, StoreAddr b) noexcept { return EnvStore::addr(a) == EnvStore::addr(b); }
Bool operator!=(StoreAddr a, StoreAddr b) noexcept { return EnvStore::addr(a) != EnvStore::addr(b); }
EnvRoot env_root(U32 idx) noexcept { return EnvStore::make_root(idx); }
EnvKey env_key(U32 bits) noexcept { return EnvStore::make_key(bits); }
StoreAddr store_addr(U32 idx) noexcept { return EnvStore::make_addr(idx); }
EnvRoot env_root_none() noexcept { return EnvRoot{}; }

EnvKey env_key_sym(SymId name) noexcept { return env_key(name_key(name)); }

EnvKey env_key_slot(IrSlotId slot) noexcept { return env_key(ir_slot_key(slot)); }

U32 store_addr_get(StoreAddr addr) noexcept { return EnvStore::addr(addr); }

Bool env_root_live(const Env* env, EnvRoot root) noexcept { return env != nullptr && !env_none(root) && EnvStore::root(root) < env->count; }

EnvRoot env_left(const Env* env, EnvRoot root) noexcept {
    if (env == nullptr || env_none(root) || EnvStore::root(root) >= env->count) return EnvRoot{};
    return env->nodes[EnvStore::root(root)].left;
}

EnvRoot env_right(const Env* env, EnvRoot root) noexcept {
    if (env == nullptr || env_none(root) || EnvStore::root(root) >= env->count) return EnvRoot{};
    return env->nodes[EnvStore::root(root)].right;
}

EnvKey env_node_key(const Env* env, EnvRoot root) noexcept {
    if (env == nullptr || env_none(root) || EnvStore::root(root) >= env->count) return EnvKey{};
    return env->nodes[EnvStore::root(root)].key;
}

StoreAddr env_node_addr(const Env* env, EnvRoot root) noexcept {
    if (env == nullptr || env_none(root) || EnvStore::root(root) >= env->count) return StoreAddr{};
    return env->nodes[EnvStore::root(root)].addr;
}

} // namespace pe
