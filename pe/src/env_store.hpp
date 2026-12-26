#pragma once
#include "pe/env.hpp"

namespace pe {

struct EnvNode {
    EnvKey key;
    StoreAddr addr;
    EnvRoot left;
    EnvRoot right;
    U32 height;
};

struct EnvLayout {
    Arena* arena;
    EnvNode* nodes;
    U32 count;
    U32 cap;
};

U32 env_root_idx(EnvRoot id) noexcept;
U32 env_key_bits(EnvKey id) noexcept;
U32 store_addr_idx(StoreAddr id) noexcept;
EnvRoot env_root_from_idx(U32 idx) noexcept;
EnvKey env_key_from_bits(U32 bits) noexcept;
StoreAddr store_addr_from_idx(U32 idx) noexcept;

inline U32 env_root_idx(EnvRoot id) noexcept { return id.idx; }
inline U32 env_key_bits(EnvKey id) noexcept { return id.bits; }
inline U32 store_addr_idx(StoreAddr id) noexcept { return id.idx; }
inline EnvRoot env_root_from_idx(U32 idx) noexcept { return EnvRoot(idx); }
inline EnvKey env_key_from_bits(U32 bits) noexcept { return EnvKey(bits); }
inline StoreAddr store_addr_from_idx(U32 idx) noexcept { return StoreAddr(idx); }

inline EnvLayout* envstore(Env* env) noexcept { return reinterpret_cast<EnvLayout*>(env); }
inline const EnvLayout* envstore(const Env* env) noexcept { return reinterpret_cast<const EnvLayout*>(env); }

} // namespace pe
