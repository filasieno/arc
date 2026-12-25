#pragma once

#include "pe/mem.hpp"

namespace pe {

enum class PieceBuf : U8 { Orig = 0, Add = 1 };

struct Cell {
    I64 data;
    U8 kind;
};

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

struct PieceTable {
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

Status piece_init(PieceTable* table, Arena* arena) noexcept;
Status piece_get(const PieceTable* table, U32 root, U32 addr, Cell* out) noexcept;
Status piece_set(PieceTable* table, U32 root, U32 addr, Cell value, U32* next_root) noexcept;
Status piece_push(PieceTable* table, U32 root, Cell value, U32* next_root, U32* addr) noexcept;
U32 piece_length(const PieceTable* table, U32 root) noexcept;
Status piece_rebuild(PieceTable* table, const Cell* cells, U32 count, U32* root) noexcept;
Status piece_load_text(PieceTable* table, const Char* text, U32 len) noexcept;
Status piece_append_text(PieceTable* table, U32 root, const Char* text, U32 len, U32* next_root) noexcept;
Status piece_flatten_text(const PieceTable* table, U32 root, Char* out, U32 cap, U32* len) noexcept;

} // namespace pe
