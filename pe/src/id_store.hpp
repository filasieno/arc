#pragma once

#include "pe/ast.hpp"
#include "pe/id.hpp"
#include "pe/ir.hpp"

namespace pe {

struct IdBitSetLayout {
    Arena* arena;
    U64* words;
    U32 nwords;
};

struct IdMapLayout {
    Arena* arena;
    Void* values;
    U32 elem_size;
    U32 cap;
};

struct AstExprListLayout {
    Arena* arena;
    AstExprId* ids;
    U32 count;
    U32 cap;
};

struct AstStmtListLayout {
    Arena* arena;
    AstStmtId* ids;
    U32 count;
    U32 cap;
};

struct IrStmtListLayout {
    Arena* arena;
    IrStmtId* ids;
    U32 count;
    U32 cap;
};

inline IdBitSetLayout* bitstore(IdBitSet* set) noexcept { return reinterpret_cast<IdBitSetLayout*>(set); }
inline const IdBitSetLayout* bitstore(const IdBitSet* set) noexcept { return reinterpret_cast<const IdBitSetLayout*>(set); }
inline IdMapLayout* mapstore(IdMap* map) noexcept { return reinterpret_cast<IdMapLayout*>(map); }
inline const IdMapLayout* mapstore(const IdMap* map) noexcept { return reinterpret_cast<const IdMapLayout*>(map); }
inline AstExprListLayout* exprlist(AstExprList* list) noexcept { return reinterpret_cast<AstExprListLayout*>(list); }
inline const AstExprListLayout* exprlist(const AstExprList* list) noexcept { return reinterpret_cast<const AstExprListLayout*>(list); }
inline AstStmtListLayout* stmtlist(AstStmtList* list) noexcept { return reinterpret_cast<AstStmtListLayout*>(list); }
inline const AstStmtListLayout* stmtlist(const AstStmtList* list) noexcept { return reinterpret_cast<const AstStmtListLayout*>(list); }
inline IrStmtListLayout* irstmtlist(IrStmtList* list) noexcept { return reinterpret_cast<IrStmtListLayout*>(list); }
inline const IrStmtListLayout* irstmtlist(const IrStmtList* list) noexcept { return reinterpret_cast<const IrStmtListLayout*>(list); }

Status id_bitset_init(IdBitSet* set, Arena* arena, U32 bits) noexcept;
Status id_map_init(IdMap* map, Arena* arena, U32 elem_size, U32 cap) noexcept;
Void id_bitset_mark_raw(IdBitSet* set, U32 idx) noexcept;
Bool id_bitset_marked_raw(const IdBitSet* set, U32 idx) noexcept;
Void id_map_set_raw(IdMap* map, U32 idx, const Void* value) noexcept;
Void id_map_get_raw(const IdMap* map, U32 idx, Void* value) noexcept;

} // namespace pe
