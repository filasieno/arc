#pragma once
#include "pe/env.hpp"
#include "id_none.hpp"

namespace pe {

struct EnvNode {
    SymId name;
    IrSlotId slot;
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

U32 env_root_idx(EnvRoot id) noexcept;
U32 store_addr_idx(StoreAddr id) noexcept;
EnvRoot env_root_from_idx(U32 idx) noexcept;
StoreAddr store_addr_from_idx(U32 idx) noexcept;

inline U32 env_root_idx(EnvRoot id) noexcept { return id.idx; }
inline U32 store_addr_idx(StoreAddr id) noexcept { return id.idx; }
inline EnvRoot env_root_from_idx(U32 idx) noexcept { return EnvRoot(idx); }
inline StoreAddr store_addr_from_idx(U32 idx) noexcept { return StoreAddr(idx); }


} // namespace pe
