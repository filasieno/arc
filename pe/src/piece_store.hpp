#pragma once
#include "pe/piece.hpp"

namespace pe {

struct PieceStore {
    static U32 root(PieceRoot id) noexcept { return id.idx; }
    static U32 addr(PieceAddr id) noexcept { return id.idx; }
    static PieceRoot make_root(U32 v) noexcept { return PieceRoot(v); }
    static PieceAddr make_addr(U32 v) noexcept { return PieceAddr(v); }
};

} // namespace pe
