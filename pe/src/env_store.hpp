#pragma once
#include "pe/env.hpp"

namespace pe {

struct EnvStore {
    static U32 root(EnvRoot id) noexcept { return id.idx; }
    static U32 key(EnvKey id) noexcept { return id.bits; }
    static U32 addr(StoreAddr id) noexcept { return id.idx; }
    static EnvRoot make_root(U32 v) noexcept { return EnvRoot(v); }
    static EnvKey make_key(U32 v) noexcept { return EnvKey(v); }
    static StoreAddr make_addr(U32 v) noexcept { return StoreAddr(v); }
};

} // namespace pe
