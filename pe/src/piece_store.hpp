#pragma once
#include "pe/piece.hpp"

namespace pe {

U32 piece_root_idx(PieceRoot id) noexcept;
U32 piece_addr_idx(PieceAddr id) noexcept;
PieceRoot piece_root_from_idx(U32 idx) noexcept;
PieceAddr piece_addr_from_idx(U32 idx) noexcept;

inline U32 piece_root_idx(PieceRoot id) noexcept { return id.idx; }
inline U32 piece_addr_idx(PieceAddr id) noexcept { return id.idx; }
inline PieceRoot piece_root_from_idx(U32 idx) noexcept { return PieceRoot(idx); }
inline PieceAddr piece_addr_from_idx(U32 idx) noexcept { return PieceAddr(idx); }

} // namespace pe
