#pragma once

#include "pe/mem.hpp"

namespace pe {

struct EnvRoot {
    U32 idx;
};

struct EnvKey {
    U32 bits;
};

struct StoreAddr {
    U32 idx;
};

struct EnvNode {
    EnvKey key;
    StoreAddr addr;
    EnvRoot left;
    EnvRoot right;
    U32 height;
};

struct Env {
    Arena* arena;
    EnvNode* nodes;
    U32 count;
    U32 cap;
};

Status env_init(Env* env, Arena* arena) noexcept;
StoreAddr env_find(const Env* env, EnvRoot root, EnvKey key) noexcept;
Status env_insert(Env* env, EnvRoot root, EnvKey key, StoreAddr addr, EnvRoot* next_root) noexcept;
U32 env_count(const Env* env) noexcept;
EnvNode env_node(const Env* env, EnvRoot root) noexcept;
inline constexpr EnvRoot kNoEnv{kNone};
inline constexpr StoreAddr kNoAddr{kNone};
inline Bool env_none(EnvRoot id) noexcept { return id.idx == kNone; }
inline Bool store_addr_none(StoreAddr id) noexcept { return id.idx == kNone; }
inline Bool operator==(EnvRoot a, EnvRoot b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(EnvRoot a, EnvRoot b) noexcept { return a.idx != b.idx; }
inline Bool operator==(EnvKey a, EnvKey b) noexcept { return a.bits == b.bits; }
inline Bool operator!=(EnvKey a, EnvKey b) noexcept { return a.bits != b.bits; }
inline Bool operator<(EnvKey a, EnvKey b) noexcept { return a.bits < b.bits; }
inline Bool operator==(StoreAddr a, StoreAddr b) noexcept { return a.idx == b.idx; }
inline Bool operator!=(StoreAddr a, StoreAddr b) noexcept { return a.idx != b.idx; }
inline EnvRoot env_root(U32 idx) noexcept { return EnvRoot{idx}; }
inline EnvKey env_key(U32 bits) noexcept { return EnvKey{bits}; }
inline StoreAddr store_addr(U32 idx) noexcept { return StoreAddr{idx}; }

} // namespace pe
