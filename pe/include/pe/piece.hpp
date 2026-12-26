#pragma once

#include "pe/mem.hpp"

namespace pe {

enum class PieceBuf : U8 { Orig = 0, Add = 1 };

struct PieceRoot {
private:
    U32 idx;
    constexpr explicit PieceRoot(U32 v) : idx(v) {}
    friend U32 piece_root_idx(PieceRoot id) noexcept;
    friend PieceRoot piece_root_from_idx(U32 idx) noexcept;
public:
    constexpr PieceRoot() : idx(id_none()) {}
};

struct PieceAddr {
private:
    U32 idx;
    constexpr explicit PieceAddr(U32 v) : idx(v) {}
    friend U32 piece_addr_idx(PieceAddr id) noexcept;
    friend PieceAddr piece_addr_from_idx(U32 idx) noexcept;
public:
    constexpr PieceAddr() : idx(id_none()) {}
};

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
Status piece_get(const PieceTable* table, PieceRoot root, PieceAddr addr, Cell* out) noexcept;
Status piece_set(PieceTable* table, PieceRoot root, PieceAddr addr, Cell value, PieceRoot* next_root) noexcept;
Status piece_push(PieceTable* table, PieceRoot root, Cell value, PieceRoot* next_root, PieceAddr* addr) noexcept;
U32 piece_length(const PieceTable* table, PieceRoot root) noexcept;
PieceAddr piece_store_end(const PieceTable* table, PieceRoot root) noexcept;
Status piece_rebuild(PieceTable* table, const Cell* cells, U32 count, PieceRoot* root) noexcept;
Status piece_load_text(PieceTable* table, const Char* text, U32 len) noexcept;
Status piece_append_text(PieceTable* table, PieceRoot root, const Char* text, U32 len, PieceRoot* next_root) noexcept;
Status piece_flatten_text(const PieceTable* table, PieceRoot root, Char* out, U32 cap, U32* len) noexcept;
Bool piece_root_none(PieceRoot id) noexcept;
Bool piece_addr_none(PieceAddr id) noexcept;
PieceRoot piece_table_root(const PieceTable* table) noexcept;
PieceAddr piece_addr_begin() noexcept;
PieceAddr piece_addr_add(PieceAddr addr, U32 n) noexcept;
PieceAddr piece_addr_from_payload(I64 value) noexcept;
I64 piece_addr_payload(PieceAddr addr) noexcept;
Bool operator==(PieceRoot a, PieceRoot b) noexcept;
Bool operator!=(PieceRoot a, PieceRoot b) noexcept;
Bool operator==(PieceAddr a, PieceAddr b) noexcept;
Bool operator!=(PieceAddr a, PieceAddr b) noexcept;

} // namespace pe
