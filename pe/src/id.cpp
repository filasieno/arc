#include "id_store.hpp"
#include "id_none.hpp"
#include "pe/ast.hpp"
#include "pe/ir.hpp"

namespace pe {

static_assert(sizeof(IdBitSet) == sizeof(IdBitSetLayout));
static_assert(alignof(IdBitSet) == alignof(IdBitSetLayout));
static_assert(sizeof(IdMap) == sizeof(IdMapLayout));
static_assert(alignof(IdMap) == alignof(IdMapLayout));
static_assert(sizeof(AstExprList) == sizeof(AstExprListLayout));
static_assert(alignof(AstExprList) == alignof(AstExprListLayout));
static_assert(sizeof(AstStmtList) == sizeof(AstStmtListLayout));
static_assert(alignof(AstStmtList) == alignof(AstStmtListLayout));
static_assert(sizeof(IrStmtList) == sizeof(IrStmtListLayout));
static_assert(alignof(IrStmtList) == alignof(IrStmtListLayout));

Status id_bitset_init(IdBitSet* set, Arena* arena, U32 bits) noexcept {
    if (set == nullptr || arena == nullptr) return Status::BadArg;
    U32 nwords = bits == 0 ? 1u : (bits + 63u) / 64u;
    U64* words = static_cast<U64*>(arena_alloc(arena, sizeof(U64) * nwords, 8));
    if (words == nullptr) return Status::Full;
    mem_set(set, 0, sizeof(IdBitSet));
    bitstore(set)->arena = arena;
    bitstore(set)->words = words;
    bitstore(set)->nwords = nwords;
    return Status::Ok;
}

static Bool id_bitset_idx_ready(const IdBitSet* set, U32 idx) noexcept {
    return set != nullptr && bitstore(set)->words != nullptr && idx != id_none() && (idx / 64u) < bitstore(set)->nwords;
}

Bool id_bitset_ready(const IdBitSet* set) noexcept { return set != nullptr && bitstore(set)->words != nullptr; }

Void id_bitset_clear(IdBitSet* set) noexcept {
    if (!id_bitset_ready(set)) return;
    mem_set(bitstore(set)->words, 0, sizeof(U64) * bitstore(set)->nwords);
}

Void id_bitset_mark_raw(IdBitSet* set, U32 idx) noexcept {
    if (!id_bitset_idx_ready(set, idx)) return;
    bitstore(set)->words[idx / 64u] |= (1ull << (idx % 64u));
}

Bool id_bitset_marked_raw(const IdBitSet* set, U32 idx) noexcept {
    if (!id_bitset_idx_ready(set, idx)) return false;
    return (bitstore(set)->words[idx / 64u] & (1ull << (idx % 64u))) != 0;
}

Status id_map_init(IdMap* map, Arena* arena, U32 elem_size, U32 cap) noexcept {
    if (map == nullptr || arena == nullptr || elem_size == 0) return Status::BadArg;
    U32 n = cap == 0 ? 1u : cap;
    Void* values = arena_alloc(arena, static_cast<Size>(elem_size) * n, 8);
    if (values == nullptr) return Status::Full;
    mem_set(map, 0, sizeof(IdMap));
    mapstore(map)->arena = arena;
    mapstore(map)->values = values;
    mapstore(map)->elem_size = elem_size;
    mapstore(map)->cap = n;
    return Status::Ok;
}

Bool id_map_ready(const IdMap* map) noexcept { return map != nullptr && mapstore(map)->values != nullptr; }

Void id_map_set_raw(IdMap* map, U32 idx, const Void* value) noexcept {
    if (map == nullptr || mapstore(map)->values == nullptr || value == nullptr || idx == id_none() || idx >= mapstore(map)->cap) return;
    mem_copy(static_cast<U8*>(mapstore(map)->values) + static_cast<Size>(idx) * mapstore(map)->elem_size, value, mapstore(map)->elem_size);
}

Void id_map_get_raw(const IdMap* map, U32 idx, Void* value) noexcept {
    if (map == nullptr || mapstore(map)->values == nullptr || value == nullptr || idx == id_none() || idx >= mapstore(map)->cap) return;
    mem_copy(value, static_cast<const U8*>(mapstore(map)->values) + static_cast<Size>(idx) * mapstore(map)->elem_size, mapstore(map)->elem_size);
}

static Status id_list_grow(Arena* arena, Void** ids, U32 elem, U32 count, U32* cap) noexcept {
    U32 next_cap = *cap == 0 ? 8u : *cap * 2u;
    Void* next = arena_alloc(arena, static_cast<Size>(elem) * next_cap, 4);
    if (next == nullptr) return Status::Full;
    if (*ids != nullptr && count != 0) mem_copy(next, *ids, static_cast<Size>(elem) * count);
    *ids = next;
    *cap = next_cap;
    return Status::Ok;
}

Status ast_expr_list_init(AstExprList* list, const Ast* ast) noexcept {
    if (list == nullptr || ast == nullptr || ast_arena(ast) == nullptr) return Status::BadArg;
    mem_set(list, 0, sizeof(AstExprList));
    exprlist(list)->arena = ast_arena(ast);
    return id_list_grow(exprlist(list)->arena, reinterpret_cast<Void**>(&exprlist(list)->ids), sizeof(AstExprId), 0, &exprlist(list)->cap);
}

Status ast_expr_list_push(AstExprList* list, AstExprId id) noexcept {
    if (list == nullptr || exprlist(list)->arena == nullptr) return Status::BadArg;
    if (exprlist(list)->count >= exprlist(list)->cap) {
        if (id_list_grow(exprlist(list)->arena, reinterpret_cast<Void**>(&exprlist(list)->ids), sizeof(AstExprId), exprlist(list)->count, &exprlist(list)->cap) != Status::Ok) return Status::Full;
    }
    exprlist(list)->ids[exprlist(list)->count++] = id;
    return Status::Ok;
}

AstExprId ast_expr_list_pop(AstExprList* list) noexcept {
    if (list == nullptr || exprlist(list)->count == 0) return AstExprId{};
    return exprlist(list)->ids[--exprlist(list)->count];
}

AstExprId ast_expr_list_peek(const AstExprList* list) noexcept {
    if (list == nullptr || exprlist(list)->count == 0) return AstExprId{};
    return exprlist(list)->ids[exprlist(list)->count - 1u];
}

Bool ast_expr_list_empty(const AstExprList* list) noexcept { return list == nullptr || exprlist(list)->count == 0; }

Status ast_stmt_list_init(AstStmtList* list, const Ast* ast) noexcept {
    if (list == nullptr || ast == nullptr || ast_arena(ast) == nullptr) return Status::BadArg;
    mem_set(list, 0, sizeof(AstStmtList));
    stmtlist(list)->arena = ast_arena(ast);
    return id_list_grow(stmtlist(list)->arena, reinterpret_cast<Void**>(&stmtlist(list)->ids), sizeof(AstStmtId), 0, &stmtlist(list)->cap);
}

Status ast_stmt_list_push(AstStmtList* list, AstStmtId id) noexcept {
    if (list == nullptr || stmtlist(list)->arena == nullptr) return Status::BadArg;
    if (stmtlist(list)->count >= stmtlist(list)->cap) {
        if (id_list_grow(stmtlist(list)->arena, reinterpret_cast<Void**>(&stmtlist(list)->ids), sizeof(AstStmtId), stmtlist(list)->count, &stmtlist(list)->cap) != Status::Ok) return Status::Full;
    }
    stmtlist(list)->ids[stmtlist(list)->count++] = id;
    return Status::Ok;
}

AstStmtId ast_stmt_list_pop(AstStmtList* list) noexcept {
    if (list == nullptr || stmtlist(list)->count == 0) return AstStmtId{};
    return stmtlist(list)->ids[--stmtlist(list)->count];
}

AstStmtId ast_stmt_list_peek(const AstStmtList* list) noexcept {
    if (list == nullptr || stmtlist(list)->count == 0) return AstStmtId{};
    return stmtlist(list)->ids[stmtlist(list)->count - 1u];
}

Bool ast_stmt_list_empty(const AstStmtList* list) noexcept { return list == nullptr || stmtlist(list)->count == 0; }

Status ir_stmt_list_init(IrStmtList* list, const Program* program) noexcept {
    if (list == nullptr || program == nullptr || program_arena(program) == nullptr) return Status::BadArg;
    mem_set(list, 0, sizeof(IrStmtList));
    irstmtlist(list)->arena = program_arena(program);
    return id_list_grow(irstmtlist(list)->arena, reinterpret_cast<Void**>(&irstmtlist(list)->ids), sizeof(IrStmtId), 0, &irstmtlist(list)->cap);
}

Status ir_stmt_list_push(IrStmtList* list, IrStmtId id) noexcept {
    if (list == nullptr || irstmtlist(list)->arena == nullptr) return Status::BadArg;
    if (irstmtlist(list)->count >= irstmtlist(list)->cap) {
        if (id_list_grow(irstmtlist(list)->arena, reinterpret_cast<Void**>(&irstmtlist(list)->ids), sizeof(IrStmtId), irstmtlist(list)->count, &irstmtlist(list)->cap) != Status::Ok) return Status::Full;
    }
    irstmtlist(list)->ids[irstmtlist(list)->count++] = id;
    return Status::Ok;
}

IrStmtId ir_stmt_list_pop(IrStmtList* list) noexcept {
    if (list == nullptr || irstmtlist(list)->count == 0) return IrStmtId{};
    return irstmtlist(list)->ids[--irstmtlist(list)->count];
}

IrStmtId ir_stmt_list_peek(const IrStmtList* list) noexcept {
    if (list == nullptr || irstmtlist(list)->count == 0) return IrStmtId{};
    return irstmtlist(list)->ids[irstmtlist(list)->count - 1u];
}

Bool ir_stmt_list_empty(const IrStmtList* list) noexcept { return list == nullptr || irstmtlist(list)->count == 0; }

Void ir_stmt_list_clear(IrStmtList* list) noexcept {
    if (list == nullptr || irstmtlist(list)->arena == nullptr) return;
    irstmtlist(list)->count = 0;
}

IrStmtId ir_stmt_list_first(const IrStmtList* list) noexcept {
    if (ir_stmt_list_empty(list)) return IrStmtId{};
    return irstmtlist(list)->ids[0];
}

IrStmtId ir_stmt_list_next(const IrStmtList* list, IrStmtId id) noexcept {
    if (ir_stmt_list_empty(list) || ir_stmt_none(id)) return IrStmtId{};
    const IrStmtListLayout* store = irstmtlist(list);
    for (U32 i = 0; i + 1u < store->count; ++i) {
        if (store->ids[i] == id) return store->ids[i + 1u];
    }
    return IrStmtId{};
}

} // namespace pe
