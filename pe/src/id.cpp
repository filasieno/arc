#include "id_store.hpp"
#include "id_none.hpp"
#include "pe/ast.hpp"
#include "pe/ir.hpp"

namespace pe {

IdBitSet* id_bitset_alloc(Arena* arena) noexcept {
    if (arena == nullptr) return nullptr;
    IdBitSet* set = static_cast<IdBitSet*>(arena_alloc(arena, sizeof(IdBitSet), alignof(IdBitSet)));
    if (set == nullptr) return nullptr;
    mem_set(set, 0, sizeof(IdBitSet));
    return set;
}

IdMap* id_map_alloc(Arena* arena) noexcept {
    if (arena == nullptr) return nullptr;
    IdMap* map = static_cast<IdMap*>(arena_alloc(arena, sizeof(IdMap), alignof(IdMap)));
    if (map == nullptr) return nullptr;
    mem_set(map, 0, sizeof(IdMap));
    return map;
}

AstExprList* ast_expr_list_alloc(Arena* arena) noexcept {
    if (arena == nullptr) return nullptr;
    AstExprList* list = static_cast<AstExprList*>(arena_alloc(arena, sizeof(AstExprList), alignof(AstExprList)));
    if (list == nullptr) return nullptr;
    mem_set(list, 0, sizeof(AstExprList));
    return list;
}

AstStmtList* ast_stmt_list_alloc(Arena* arena) noexcept {
    if (arena == nullptr) return nullptr;
    AstStmtList* list = static_cast<AstStmtList*>(arena_alloc(arena, sizeof(AstStmtList), alignof(AstStmtList)));
    if (list == nullptr) return nullptr;
    mem_set(list, 0, sizeof(AstStmtList));
    return list;
}

IrStmtList* ir_stmt_list_alloc(Arena* arena) noexcept {
    if (arena == nullptr) return nullptr;
    IrStmtList* list = static_cast<IrStmtList*>(arena_alloc(arena, sizeof(IrStmtList), alignof(IrStmtList)));
    if (list == nullptr) return nullptr;
    mem_set(list, 0, sizeof(IrStmtList));
    return list;
}

Status id_bitset_init(IdBitSet* set, Arena* arena, U32 bits) noexcept {
    if (set == nullptr || arena == nullptr) return Status::BadArg;
    U32 nwords = bits == 0 ? 1u : (bits + 63u) / 64u;
    U64* words = static_cast<U64*>(arena_alloc(arena, sizeof(U64) * nwords, 8));
    if (words == nullptr) return Status::Full;
    mem_set(set, 0, sizeof(IdBitSet));
    set->arena = arena;
    set->words = words;
    set->nwords = nwords;
    return Status::Ok;
}

static Bool id_bitset_idx_ready(const IdBitSet* set, U32 idx) noexcept {
    return set != nullptr && set->words != nullptr && idx != id_none() && (idx / 64u) < set->nwords;
}

Bool id_bitset_ready(const IdBitSet* set) noexcept { return set != nullptr && set->words != nullptr; }

Void id_bitset_clear(IdBitSet* set) noexcept {
    if (!id_bitset_ready(set)) return;
    mem_set(set->words, 0, sizeof(U64) * set->nwords);
}

Void id_bitset_mark_raw(IdBitSet* set, U32 idx) noexcept {
    if (!id_bitset_idx_ready(set, idx)) return;
    set->words[idx / 64u] |= (1ull << (idx % 64u));
}

Bool id_bitset_marked_raw(const IdBitSet* set, U32 idx) noexcept {
    if (!id_bitset_idx_ready(set, idx)) return false;
    return (set->words[idx / 64u] & (1ull << (idx % 64u))) != 0;
}

Status id_map_init(IdMap* map, Arena* arena, U32 elem_size, U32 cap) noexcept {
    if (map == nullptr || arena == nullptr || elem_size == 0) return Status::BadArg;
    U32 n = cap == 0 ? 1u : cap;
    Void* values = arena_alloc(arena, static_cast<Size>(elem_size) * n, 8);
    if (values == nullptr) return Status::Full;
    mem_set(map, 0, sizeof(IdMap));
    map->arena = arena;
    map->values = values;
    map->elem_size = elem_size;
    map->cap = n;
    return Status::Ok;
}

Bool id_map_ready(const IdMap* map) noexcept { return map != nullptr && map->values != nullptr; }

Void id_map_set_raw(IdMap* map, U32 idx, const Void* value) noexcept {
    if (map == nullptr || map->values == nullptr || value == nullptr || idx == id_none() || idx >= map->cap) return;
    mem_copy(static_cast<U8*>(map->values) + static_cast<Size>(idx) * map->elem_size, value, map->elem_size);
}

Void id_map_get_raw(const IdMap* map, U32 idx, Void* value) noexcept {
    if (map == nullptr || map->values == nullptr || value == nullptr || idx == id_none() || idx >= map->cap) return;
    mem_copy(value, static_cast<const U8*>(map->values) + static_cast<Size>(idx) * map->elem_size, map->elem_size);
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
    list->arena = ast_arena(ast);
    return id_list_grow(list->arena, reinterpret_cast<Void**>(&list->ids), sizeof(AstExprId), 0, &list->cap);
}

Status ast_expr_list_push(AstExprList* list, AstExprId id) noexcept {
    if (list == nullptr || list->arena == nullptr) return Status::BadArg;
    if (list->count >= list->cap) {
        if (id_list_grow(list->arena, reinterpret_cast<Void**>(&list->ids), sizeof(AstExprId), list->count, &list->cap) != Status::Ok) return Status::Full;
    }
    list->ids[list->count++] = id;
    return Status::Ok;
}

AstExprId ast_expr_list_pop(AstExprList* list) noexcept {
    if (list == nullptr || list->count == 0) return AstExprId{};
    return list->ids[--list->count];
}

AstExprId ast_expr_list_peek(const AstExprList* list) noexcept {
    if (list == nullptr || list->count == 0) return AstExprId{};
    return list->ids[list->count - 1u];
}

Bool ast_expr_list_empty(const AstExprList* list) noexcept { return list == nullptr || list->count == 0; }

Status ast_stmt_list_init(AstStmtList* list, const Ast* ast) noexcept {
    if (list == nullptr || ast == nullptr || ast_arena(ast) == nullptr) return Status::BadArg;
    mem_set(list, 0, sizeof(AstStmtList));
    list->arena = ast_arena(ast);
    return id_list_grow(list->arena, reinterpret_cast<Void**>(&list->ids), sizeof(AstStmtId), 0, &list->cap);
}

Status ast_stmt_list_push(AstStmtList* list, AstStmtId id) noexcept {
    if (list == nullptr || list->arena == nullptr) return Status::BadArg;
    if (list->count >= list->cap) {
        if (id_list_grow(list->arena, reinterpret_cast<Void**>(&list->ids), sizeof(AstStmtId), list->count, &list->cap) != Status::Ok) return Status::Full;
    }
    list->ids[list->count++] = id;
    return Status::Ok;
}

AstStmtId ast_stmt_list_pop(AstStmtList* list) noexcept {
    if (list == nullptr || list->count == 0) return AstStmtId{};
    return list->ids[--list->count];
}

AstStmtId ast_stmt_list_peek(const AstStmtList* list) noexcept {
    if (list == nullptr || list->count == 0) return AstStmtId{};
    return list->ids[list->count - 1u];
}

Bool ast_stmt_list_empty(const AstStmtList* list) noexcept { return list == nullptr || list->count == 0; }

Status ir_stmt_list_init(IrStmtList* list, const Program* program) noexcept {
    if (list == nullptr || program == nullptr || program_arena(program) == nullptr) return Status::BadArg;
    mem_set(list, 0, sizeof(IrStmtList));
    list->arena = program_arena(program);
    return id_list_grow(list->arena, reinterpret_cast<Void**>(&list->ids), sizeof(IrStmtId), 0, &list->cap);
}

Status ir_stmt_list_push(IrStmtList* list, IrStmtId id) noexcept {
    if (list == nullptr || list->arena == nullptr) return Status::BadArg;
    if (list->count >= list->cap) {
        if (id_list_grow(list->arena, reinterpret_cast<Void**>(&list->ids), sizeof(IrStmtId), list->count, &list->cap) != Status::Ok) return Status::Full;
    }
    list->ids[list->count++] = id;
    return Status::Ok;
}

IrStmtId ir_stmt_list_pop(IrStmtList* list) noexcept {
    if (list == nullptr || list->count == 0) return IrStmtId{};
    return list->ids[--list->count];
}

IrStmtId ir_stmt_list_peek(const IrStmtList* list) noexcept {
    if (list == nullptr || list->count == 0) return IrStmtId{};
    return list->ids[list->count - 1u];
}

Bool ir_stmt_list_empty(const IrStmtList* list) noexcept { return list == nullptr || list->count == 0; }

Void ir_stmt_list_clear(IrStmtList* list) noexcept {
    if (list == nullptr || list->arena == nullptr) return;
    list->count = 0;
}

IrStmtId ir_stmt_list_first(const IrStmtList* list) noexcept {
    if (ir_stmt_list_empty(list)) return IrStmtId{};
    return list->ids[0];
}

IrStmtId ir_stmt_list_next(const IrStmtList* list, IrStmtId id) noexcept {
    if (ir_stmt_list_empty(list) || ir_stmt_none(id)) return IrStmtId{};
    for (U32 i = 0; i + 1u < list->count; ++i) {
        if (list->ids[i] == id) return list->ids[i + 1u];
    }
    return IrStmtId{};
}

} // namespace pe
