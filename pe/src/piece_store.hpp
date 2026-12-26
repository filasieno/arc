#pragma once
#include "pe/piece.hpp"

namespace pe {

struct Piece {
    U8 buf;
    U8 pad[3];
    U32 start;
    U32 len;
};

struct PieceNode {
    U32 left;
    U32 right;
    U32 height;
    U32 span;
    Piece piece;
};

struct PieceTableLayout {
    Arena* arena;
    Cell* orig;
    U32 orig_len;
    Cell* add;
    U32 add_len;
    U32 add_cap;
    PieceNode* nodes;
    U32 node_count;
    U32 node_cap;
    U32 root;
    U32 length;
};

U32 piece_root_idx(PieceRoot id) noexcept;
U32 piece_addr_idx(PieceAddr id) noexcept;
PieceRoot piece_root_from_idx(U32 idx) noexcept;
PieceAddr piece_addr_from_idx(U32 idx) noexcept;

inline U32 piece_root_idx(PieceRoot id) noexcept { return id.idx; }
inline U32 piece_addr_idx(PieceAddr id) noexcept { return id.idx; }
inline PieceRoot piece_root_from_idx(U32 idx) noexcept { return PieceRoot(idx); }
inline PieceAddr piece_addr_from_idx(U32 idx) noexcept { return PieceAddr(idx); }

inline PieceTableLayout* ptstore(PieceTable* table) noexcept { return reinterpret_cast<PieceTableLayout*>(table); }
inline const PieceTableLayout* ptstore(const PieceTable* table) noexcept { return reinterpret_cast<const PieceTableLayout*>(table); }

} // namespace pe
