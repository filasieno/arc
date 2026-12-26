#pragma once

#include "pe/mem.hpp"
#include "pe/types.hpp"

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

struct IrStmtList {
    Arena* arena;
    struct IrStmtId* ids;
    U32 count;
    U32 cap;
};

Status id_bitset_init(IdBitSet* set, Arena* arena, U32 bits) noexcept;
Status id_map_init(IdMap* map, Arena* arena, U32 elem_size, U32 cap) noexcept;
Status ir_stmt_list_init(IrStmtList* list, Arena* arena, U32 cap) noexcept;
Status ir_stmt_list_push(IrStmtList* list, struct IrStmtId id) noexcept;

} // namespace pe
