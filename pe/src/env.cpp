#include "pe/env.hpp"
#include "pe/ir.hpp"
#include "pe/sym.hpp"
#include "env_store.hpp"
#include "piece_store.hpp"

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

static Bool env_bind_slot(IrSlotId slot) noexcept { return !ir_slot_none(slot); }

static Bool env_key_eq(SymId an, IrSlotId as, SymId bn, IrSlotId bs) noexcept {
    if (env_bind_slot(as) != env_bind_slot(bs)) return false;
    if (env_bind_slot(as)) return as == bs;
    return sym_eq(an, bn);
}

static Bool env_key_lt(SymId an, IrSlotId as, SymId bn, IrSlotId bs) noexcept {
    if (env_bind_slot(as) != env_bind_slot(bs)) return !env_bind_slot(as);
    if (env_bind_slot(as)) return ir_slot_lt(as, bs);
    return sym_lt(an, bn);
}

static U32 env_height(const Env* env, EnvRoot root) noexcept {
    if (env_none(root)) return 0;
    return env->nodes[env_root_idx(root)].height;
}

static U32 env_max(U32 a, U32 b) noexcept { return a > b ? a : b; }

static Status env_make(Env* env, SymId name, IrSlotId slot, StoreAddr addr, EnvRoot left, EnvRoot right, EnvRoot* out) noexcept {
    if (env_grow(env, env->count + 1u) != Status::Ok) return Status::Full;
    U32 id = env->count++;
    env->nodes[id].name = name;
    env->nodes[id].slot = slot;
    env->nodes[id].addr = addr;
    env->nodes[id].left = left;
    env->nodes[id].right = right;
    env->nodes[id].height = env_max(env_height(env, left), env_height(env, right)) + 1u;
    *out = env_root_from_idx(id);
    return Status::Ok;
}

static I32 env_balance(const Env* env, EnvRoot root) noexcept {
    if (env_none(root)) return 0;
    return static_cast<I32>(env_height(env, env->nodes[env_root_idx(root)].left)) - static_cast<I32>(env_height(env, env->nodes[env_root_idx(root)].right));
}

static Status env_rotate_right(Env* env, EnvRoot root, EnvRoot* out) noexcept {
    EnvRoot left = env->nodes[env_root_idx(root)].left;
    EnvRoot new_right = EnvRoot{};
    if (env_make(env, env->nodes[env_root_idx(root)].name, env->nodes[env_root_idx(root)].slot, env->nodes[env_root_idx(root)].addr, env->nodes[env_root_idx(left)].right, env->nodes[env_root_idx(root)].right, &new_right) != Status::Ok) return Status::Full;
    return env_make(env, env->nodes[env_root_idx(left)].name, env->nodes[env_root_idx(left)].slot, env->nodes[env_root_idx(left)].addr, env->nodes[env_root_idx(left)].left, new_right, out);
}

static Status env_rotate_left(Env* env, EnvRoot root, EnvRoot* out) noexcept {
    EnvRoot right = env->nodes[env_root_idx(root)].right;
    EnvRoot new_left = EnvRoot{};
    if (env_make(env, env->nodes[env_root_idx(root)].name, env->nodes[env_root_idx(root)].slot, env->nodes[env_root_idx(root)].addr, env->nodes[env_root_idx(root)].left, env->nodes[env_root_idx(right)].left, &new_left) != Status::Ok) return Status::Full;
    return env_make(env, env->nodes[env_root_idx(right)].name, env->nodes[env_root_idx(right)].slot, env->nodes[env_root_idx(right)].addr, new_left, env->nodes[env_root_idx(right)].right, out);
}

static Status env_rebalance(Env* env, EnvRoot root, EnvRoot* out) noexcept {
    I32 bal = env_balance(env, root);
    if (bal > 1) {
        EnvRoot left = env->nodes[env_root_idx(root)].left;
        if (env_balance(env, left) < 0) {
            EnvRoot rotated = EnvRoot{};
            if (env_rotate_left(env, left, &rotated) != Status::Ok) return Status::Full;
            EnvRoot rebuilt = EnvRoot{};
            if (env_make(env, env->nodes[env_root_idx(root)].name, env->nodes[env_root_idx(root)].slot, env->nodes[env_root_idx(root)].addr, rotated, env->nodes[env_root_idx(root)].right, &rebuilt) != Status::Ok) return Status::Full;
            return env_rotate_right(env, rebuilt, out);
        }
        return env_rotate_right(env, root, out);
    }
    if (bal < -1) {
        EnvRoot right = env->nodes[env_root_idx(root)].right;
        if (env_balance(env, right) > 0) {
            EnvRoot rotated = EnvRoot{};
            if (env_rotate_right(env, right, &rotated) != Status::Ok) return Status::Full;
            EnvRoot rebuilt = EnvRoot{};
            if (env_make(env, env->nodes[env_root_idx(root)].name, env->nodes[env_root_idx(root)].slot, env->nodes[env_root_idx(root)].addr, env->nodes[env_root_idx(root)].left, rotated, &rebuilt) != Status::Ok) return Status::Full;
            return env_rotate_left(env, rebuilt, out);
        }
        return env_rotate_left(env, root, out);
    }
    *out = root;
    return Status::Ok;
}

static StoreAddr env_find_key(const Env* env, EnvRoot root, SymId name, IrSlotId slot) noexcept {
    while (!env_none(root)) {
        const EnvNode* node = &env->nodes[env_root_idx(root)];
        if (env_key_eq(name, slot, node->name, node->slot)) return node->addr;
        root = env_key_lt(name, slot, node->name, node->slot) ? node->left : node->right;
    }
    return StoreAddr{};
}

static Status env_insert_key(Env* env, EnvRoot root, SymId name, IrSlotId slot, StoreAddr addr, EnvRoot* next_root) noexcept {
    if (env == nullptr || next_root == nullptr) return Status::BadArg;
    if (env_none(root)) return env_make(env, name, slot, addr, EnvRoot{}, EnvRoot{}, next_root);
    const EnvNode node = env->nodes[env_root_idx(root)];
    EnvRoot left = node.left;
    EnvRoot right = node.right;
    StoreAddr stored = node.addr;
    if (env_key_eq(name, slot, node.name, node.slot)) stored = addr;
    else if (env_key_lt(name, slot, node.name, node.slot)) {
        if (env_insert_key(env, node.left, name, slot, addr, &left) != Status::Ok) return Status::Full;
    } else {
        if (env_insert_key(env, node.right, name, slot, addr, &right) != Status::Ok) return Status::Full;
    }
    EnvRoot rebuilt = EnvRoot{};
    if (env_make(env, node.name, node.slot, stored, left, right, &rebuilt) != Status::Ok) return Status::Full;
    return env_rebalance(env, rebuilt, next_root);
}

static U32 env_walk_count(const Env* env, EnvRoot root) noexcept {
    if (env == nullptr || env_none(root) || env_root_idx(root) >= env->count) return 0;
    return 1u + env_walk_count(env, env->nodes[env_root_idx(root)].left) + env_walk_count(env, env->nodes[env_root_idx(root)].right);
}

Env* env_alloc(Arena* arena) noexcept {
    if (arena == nullptr) return nullptr;
    return static_cast<Env*>(arena_alloc(arena, sizeof(Env), alignof(Env)));
}

Status env_init(Env* env, Arena* arena) noexcept {
    if (env == nullptr || arena == nullptr) return Status::BadArg;
    env->arena = arena;
    env->nodes = nullptr;
    env->count = 0;
    env->cap = 0;
    return Status::Ok;
}

StoreAddr env_find(const Env* env, EnvRoot root, SymId name) noexcept {
    if (env == nullptr || sym_none(name)) return StoreAddr{};
    return env_find_key(env, root, name, IrSlotId{});
}

StoreAddr env_find_slot(const Env* env, EnvRoot root, IrSlotId slot) noexcept {
    if (env == nullptr || ir_slot_none(slot)) return StoreAddr{};
    return env_find_key(env, root, SymId{}, slot);
}

Status env_insert(Env* env, EnvRoot root, SymId name, StoreAddr addr, EnvRoot* next_root) noexcept {
    if (sym_none(name)) return Status::BadArg;
    return env_insert_key(env, root, name, IrSlotId{}, addr, next_root);
}

Status env_insert_slot(Env* env, EnvRoot root, IrSlotId slot, StoreAddr addr, EnvRoot* next_root) noexcept {
    if (ir_slot_none(slot)) return Status::BadArg;
    return env_insert_key(env, root, SymId{}, slot, addr, next_root);
}

Status env_insert_bind(Env* env, EnvRoot root, EnvBind bind, EnvRoot* next_root) noexcept {
    if (!ir_slot_none(bind.slot)) return env_insert_slot(env, root, bind.slot, bind.addr, next_root);
    return env_insert(env, root, bind.name, bind.addr, next_root);
}

Status env_collect(const Env* env, EnvRoot root, EnvBind* out, U32 cap, U32* count) noexcept {
    if (env == nullptr || count == nullptr) return Status::BadArg;
    U32 n = 0;
    U32 sp = 0;
    EnvRoot at = root;
    EnvRoot* stack = nullptr;
    if (env->count != 0) {
        stack = static_cast<EnvRoot*>(arena_alloc(env->arena, sizeof(EnvRoot) * env->count, alignof(EnvRoot)));
        if (stack == nullptr) return Status::Full;
    }
    while (!env_none(at) || sp != 0) {
        while (!env_none(at)) {
            if (!env_root_live(env, at) || stack == nullptr || sp >= env->count) return Status::Runtime;
            stack[sp++] = at;
            at = env->nodes[env_root_idx(at)].left;
        }
        at = stack[--sp];
        if (n >= cap) return Status::Full;
        if (out != nullptr) {
            out[n].name = env->nodes[env_root_idx(at)].name;
            out[n].slot = env->nodes[env_root_idx(at)].slot;
            out[n].addr = env->nodes[env_root_idx(at)].addr;
        }
        ++n;
        at = env->nodes[env_root_idx(at)].right;
    }
    *count = n;
    return Status::Ok;
}

U32 env_count(const Env* env) noexcept { return env == nullptr ? 0 : env->count; }

U32 env_bind_count(const Env* env, EnvRoot root) noexcept { return env_walk_count(env, root); }

Bool env_none(EnvRoot id) noexcept { return env_root_idx(id) == id_none(); }
Bool store_addr_none(StoreAddr id) noexcept { return store_addr_idx(id) == id_none(); }
Bool operator==(EnvRoot a, EnvRoot b) noexcept { return env_root_idx(a) == env_root_idx(b); }
Bool operator!=(EnvRoot a, EnvRoot b) noexcept { return env_root_idx(a) != env_root_idx(b); }
Bool operator==(StoreAddr a, StoreAddr b) noexcept { return store_addr_idx(a) == store_addr_idx(b); }
Bool operator!=(StoreAddr a, StoreAddr b) noexcept { return store_addr_idx(a) != store_addr_idx(b); }
EnvRoot env_root_none() noexcept { return EnvRoot{}; }

StoreAddr store_addr_piece(PieceAddr addr) noexcept { return store_addr_from_idx(piece_addr_idx(addr)); }

PieceAddr piece_addr_store(StoreAddr addr) noexcept { return piece_addr_from_idx(store_addr_idx(addr)); }

Bool env_root_live(const Env* env, EnvRoot root) noexcept { return env != nullptr && !env_none(root) && env_root_idx(root) < env->count; }

} // namespace pe
