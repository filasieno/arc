#pragma once

#include "pe/mem.hpp"
#include "pe/types.hpp"

namespace pe {

struct IdBitSet;
struct IdMap;
struct AstExprList;
struct AstStmtList;
struct IrStmtList;

IdBitSet* id_bitset_alloc(Arena* arena) noexcept;
IdMap* id_map_alloc(Arena* arena) noexcept;
AstExprList* ast_expr_list_alloc(Arena* arena) noexcept;
AstStmtList* ast_stmt_list_alloc(Arena* arena) noexcept;
IrStmtList* ir_stmt_list_alloc(Arena* arena) noexcept;

Bool id_bitset_ready(const IdBitSet* set) noexcept;
Void id_bitset_clear(IdBitSet* set) noexcept;
Bool id_map_ready(const IdMap* map) noexcept;

} // namespace pe
