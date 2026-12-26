#pragma once

#include "pe/ast.hpp"
#include "pe/id.hpp"
#include "pe/ir.hpp"

namespace pe {

struct IdBitSet {
    Arena* arena;
    U64* words;
    U32 nwords;
};

struct IdMap {
    Arena* arena;
    Void* values;
    U32 elem_size;
    U32 cap;
};

struct AstExprList {
    Arena* arena;
    AstExprId* ids;
    U32 count;
    U32 cap;
};

struct AstStmtList {
    Arena* arena;
    AstStmtId* ids;
    U32 count;
    U32 cap;
};

struct IrStmtList {
    Arena* arena;
    IrStmtId* ids;
    U32 count;
    U32 cap;
};

Status id_bitset_init(IdBitSet* set, Arena* arena, U32 bits) noexcept;
Status id_map_init(IdMap* map, Arena* arena, U32 elem_size, U32 cap) noexcept;
Void id_bitset_mark_raw(IdBitSet* set, U32 idx) noexcept;
Bool id_bitset_marked_raw(const IdBitSet* set, U32 idx) noexcept;
Void id_map_set_raw(IdMap* map, U32 idx, const Void* value) noexcept;
Void id_map_get_raw(const IdMap* map, U32 idx, Void* value) noexcept;

} // namespace pe
