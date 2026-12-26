#include "pe/env.hpp"
#include "pe/ir.hpp"
#include "pe/sym.hpp"
#include "env_store.hpp"
#include "piece_store.hpp"
#include "sym_store.hpp"
#include "ir_store.hpp"

namespace pe {

static_assert(sizeof(Env) == sizeof(EnvLayout));
static_assert(alignof(Env) == alignof(EnvLayout));

static Status env_grow(Env* env, U32 need) noexcept {
    if (need <= envstore(env)->cap) return Status::Ok;
    U32 cap = envstore(env)->cap == 0 ? 16u : envstore(env)->cap;
    while (cap < need) cap *= 2u;
    EnvNode* next = static_cast<EnvNode*>(arena_alloc(envstore(env)->arena, sizeof(EnvNode) * cap, alignof(EnvNode)));
    if (next == nullptr) return Status::Full;
    for (U32 i = 0; i < envstore(env)->count; ++i) next[i] = envstore(env)->nodes[i];
    envstore(env)->nodes = next;
    envstore(env)->cap = cap;
    return Status::Ok;
}

static U32 env_height(const Env* env, EnvRoot root) noexcept {
    if (env_none(root)) return 0;
    return envstore(env)->nodes[env_root_idx(root)].height;
}

static U32 env_max(U32 a, U32 b) noexcept { return a > b ? a : b; }

static Status env_make(Env* env, EnvKey key, StoreAddr addr, EnvRoot left, EnvRoot right, EnvRoot* out) noexcept {
    if (env_grow(env, envstore(env)->count + 1u) != Status::Ok) return Status::Full;
    U32 id = envstore(env)->count++;
    envstore(env)->nodes[id].key = key;
    envstore(env)->nodes[id].addr = addr;
    envstore(env)->nodes[id].left = left;
    envstore(env)->nodes[id].right = right;
    envstore(env)->nodes[id].height = env_max(env_height(env, left), env_height(env, right)) + 1u;
    *out = env_root(id);
    return Status::Ok;
}

static I32 env_balance(const Env* env, EnvRoot root) noexcept {
    if (env_none(root)) return 0;
    return static_cast<I32>(env_height(env, envstore(env)->nodes[env_root_idx(root)].left)) - static_cast<I32>(env_height(env, envstore(env)->nodes[env_root_idx(root)].right));
}

static Status env_rotate_right(Env* env, EnvRoot root, EnvRoot* out) noexcept {
    EnvRoot left = envstore(env)->nodes[env_root_idx(root)].left;
    EnvRoot new_right = EnvRoot{};
    if (env_make(env, envstore(env)->nodes[env_root_idx(root)].key, envstore(env)->nodes[env_root_idx(root)].addr, envstore(env)->nodes[env_root_idx(left)].right, envstore(env)->nodes[env_root_idx(root)].right, &new_right) != Status::Ok) return Status::Full;
    return env_make(env, envstore(env)->nodes[env_root_idx(left)].key, envstore(env)->nodes[env_root_idx(left)].addr, envstore(env)->nodes[env_root_idx(left)].left, new_right, out);
}

static Status env_rotate_left(Env* env, EnvRoot root, EnvRoot* out) noexcept {
    EnvRoot right = envstore(env)->nodes[env_root_idx(root)].right;
    EnvRoot new_left = EnvRoot{};
    if (env_make(env, envstore(env)->nodes[env_root_idx(root)].key, envstore(env)->nodes[env_root_idx(root)].addr, envstore(env)->nodes[env_root_idx(root)].left, envstore(env)->nodes[env_root_idx(right)].left, &new_left) != Status::Ok) return Status::Full;
    return env_make(env, envstore(env)->nodes[env_root_idx(right)].key, envstore(env)->nodes[env_root_idx(right)].addr, new_left, envstore(env)->nodes[env_root_idx(right)].right, out);
}

static Status env_rebalance(Env* env, EnvRoot root, EnvRoot* out) noexcept {
    I32 bal = env_balance(env, root);
    if (bal > 1) {
        EnvRoot left = envstore(env)->nodes[env_root_idx(root)].left;
        if (env_balance(env, left) < 0) {
            EnvRoot rotated = EnvRoot{};
            if (env_rotate_left(env, left, &rotated) != Status::Ok) return Status::Full;
            EnvRoot rebuilt = EnvRoot{};
            if (env_make(env, envstore(env)->nodes[env_root_idx(root)].key, envstore(env)->nodes[env_root_idx(root)].addr, rotated, envstore(env)->nodes[env_root_idx(root)].right, &rebuilt) != Status::Ok) return Status::Full;
            return env_rotate_right(env, rebuilt, out);
        }
        return env_rotate_right(env, root, out);
    }
    if (bal < -1) {
        EnvRoot right = envstore(env)->nodes[env_root_idx(root)].right;
        if (env_balance(env, right) > 0) {
            EnvRoot rotated = EnvRoot{};
            if (env_rotate_right(env, right, &rotated) != Status::Ok) return Status::Full;
            EnvRoot rebuilt = EnvRoot{};
            if (env_make(env, envstore(env)->nodes[env_root_idx(root)].key, envstore(env)->nodes[env_root_idx(root)].addr, envstore(env)->nodes[env_root_idx(root)].left, rotated, &rebuilt) != Status::Ok) return Status::Full;
            return env_rotate_left(env, rebuilt, out);
        }
        return env_rotate_left(env, root, out);
    }
    *out = root;
    return Status::Ok;
}

Status env_init(Env* env, Arena* arena) noexcept {
    if (env == nullptr || arena == nullptr) return Status::BadArg;
    envstore(env)->arena = arena;
    envstore(env)->nodes = nullptr;
    envstore(env)->count = 0;
    envstore(env)->cap = 0;
    return Status::Ok;
}

StoreAddr env_find(const Env* env, EnvRoot root, EnvKey key) noexcept {
    while (!env_none(root)) {
        const EnvNode* node = &envstore(env)->nodes[env_root_idx(root)];
        if (key == node->key) return node->addr;
        root = key < node->key ? node->left : node->right;
    }
    return StoreAddr{};
}

Status env_insert(Env* env, EnvRoot root, EnvKey key, StoreAddr addr, EnvRoot* next_root) noexcept {
    if (env == nullptr || next_root == nullptr) return Status::BadArg;
    if (env_none(root)) return env_make(env, key, addr, EnvRoot{}, EnvRoot{}, next_root);
    const EnvNode node = envstore(env)->nodes[env_root_idx(root)];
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

U32 env_count(const Env* env) noexcept { return env == nullptr ? 0 : envstore(env)->count; }

Bool env_none(EnvRoot id) noexcept { return env_root_idx(id) == id_none(); }
Bool store_addr_none(StoreAddr id) noexcept { return store_addr_idx(id) == id_none(); }
Bool operator==(EnvRoot a, EnvRoot b) noexcept { return env_root_idx(a) == env_root_idx(b); }
Bool operator!=(EnvRoot a, EnvRoot b) noexcept { return env_root_idx(a) != env_root_idx(b); }
Bool operator==(EnvKey a, EnvKey b) noexcept { return env_key_bits(a) == env_key_bits(b); }
Bool operator!=(EnvKey a, EnvKey b) noexcept { return env_key_bits(a) != env_key_bits(b); }
Bool operator<(EnvKey a, EnvKey b) noexcept { return env_key_bits(a) < env_key_bits(b); }
Bool operator==(StoreAddr a, StoreAddr b) noexcept { return store_addr_idx(a) == store_addr_idx(b); }
Bool operator!=(StoreAddr a, StoreAddr b) noexcept { return store_addr_idx(a) != store_addr_idx(b); }
EnvRoot env_root(U32 idx) noexcept { return env_root_from_idx(idx); }
EnvKey env_key(U32 bits) noexcept { return env_key_from_bits(bits); }
StoreAddr store_addr(U32 idx) noexcept { return store_addr_from_idx(idx); }
EnvRoot env_root_none() noexcept { return EnvRoot{}; }

EnvKey env_key_sym(SymId name) noexcept { return env_key_from_bits(sym_off(name)); }

EnvKey env_key_slot(IrSlotId slot) noexcept { return ir_slot_none(slot) ? EnvKey{} : env_key_from_bits(0x40000000u + ir_slot_idx(slot)); }

U32 store_addr_get(StoreAddr addr) noexcept { return store_addr_idx(addr); }

StoreAddr store_addr_piece(PieceAddr addr) noexcept { return store_addr_from_idx(piece_addr_idx(addr)); }

PieceAddr piece_addr_store(StoreAddr addr) noexcept { return piece_addr_from_idx(store_addr_idx(addr)); }

Bool env_root_live(const Env* env, EnvRoot root) noexcept { return env != nullptr && !env_none(root) && env_root_idx(root) < envstore(env)->count; }

EnvRoot env_left(const Env* env, EnvRoot root) noexcept {
    if (env == nullptr || env_none(root) || env_root_idx(root) >= envstore(env)->count) return EnvRoot{};
    return envstore(env)->nodes[env_root_idx(root)].left;
}

EnvRoot env_right(const Env* env, EnvRoot root) noexcept {
    if (env == nullptr || env_none(root) || env_root_idx(root) >= envstore(env)->count) return EnvRoot{};
    return envstore(env)->nodes[env_root_idx(root)].right;
}

EnvKey env_node_key(const Env* env, EnvRoot root) noexcept {
    if (env == nullptr || env_none(root) || env_root_idx(root) >= envstore(env)->count) return EnvKey{};
    return envstore(env)->nodes[env_root_idx(root)].key;
}

StoreAddr env_node_addr(const Env* env, EnvRoot root) noexcept {
    if (env == nullptr || env_none(root) || env_root_idx(root) >= envstore(env)->count) return StoreAddr{};
    return envstore(env)->nodes[env_root_idx(root)].addr;
}

} // namespace pe
