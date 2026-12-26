#include "pe/id.hpp"
#include "pe/ir.hpp"

namespace pe {

Status id_bitset_init(IdBitSet* set, Arena* arena, U32 bits) noexcept {
    if (set == nullptr || arena == nullptr) return Status::BadArg;
    U32 nwords = bits == 0 ? 1u : (bits + 63u) / 64u;
    U64* words = static_cast<U64*>(arena_alloc(arena, sizeof(U64) * nwords, 8));
    if (words == nullptr) return Status::Full;
    set->arena = arena;
    set->words = words;
    set->nwords = nwords;
    return Status::Ok;
}

static Bool id_bitset_ready(const IdBitSet* set, U32 idx) noexcept {
    return set != nullptr && set->words != nullptr && idx != id_none() && (idx / 64u) < set->nwords;
}

Void id_bitset_mark_raw(IdBitSet* set, U32 idx) noexcept {
    if (!id_bitset_ready(set, idx)) return;
    set->words[idx / 64u] |= (1ull << (idx % 64u));
}

Bool id_bitset_marked_raw(const IdBitSet* set, U32 idx) noexcept {
    if (!id_bitset_ready(set, idx)) return false;
    return (set->words[idx / 64u] & (1ull << (idx % 64u))) != 0;
}

Status id_map_init(IdMap* map, Arena* arena, U32 elem_size, U32 cap) noexcept {
    if (map == nullptr || arena == nullptr || elem_size == 0) return Status::BadArg;
    U32 n = cap == 0 ? 1u : cap;
    Void* values = arena_alloc(arena, static_cast<Size>(elem_size) * n, 8);
    if (values == nullptr) return Status::Full;
    map->arena = arena;
    map->values = values;
    map->elem_size = elem_size;
    map->cap = n;
    return Status::Ok;
}

Void id_map_set_raw(IdMap* map, U32 idx, const Void* value) noexcept {
    if (map == nullptr || map->values == nullptr || value == nullptr || idx == id_none() || idx >= map->cap) return;
    mem_copy(static_cast<U8*>(map->values) + static_cast<Size>(idx) * map->elem_size, value, map->elem_size);
}

Void id_map_get_raw(const IdMap* map, U32 idx, Void* value) noexcept {
    if (map == nullptr || map->values == nullptr || value == nullptr || idx == id_none() || idx >= map->cap) return;
    mem_copy(value, static_cast<const U8*>(map->values) + static_cast<Size>(idx) * map->elem_size, map->elem_size);
}

Status ir_stmt_list_init(IrStmtList* list, Arena* arena, U32 cap) noexcept {
    if (list == nullptr || arena == nullptr) return Status::BadArg;
    U32 n = cap == 0 ? 1u : cap;
    IrStmtId* ids = static_cast<IrStmtId*>(arena_alloc(arena, sizeof(IrStmtId) * n, 4));
    if (ids == nullptr) return Status::Full;
    list->arena = arena;
    list->ids = ids;
    list->count = 0;
    list->cap = n;
    return Status::Ok;
}

Status ir_stmt_list_push(IrStmtList* list, IrStmtId id) noexcept {
    if (list == nullptr || list->ids == nullptr) return Status::BadArg;
    if (list->count >= list->cap) {
        U32 cap = list->cap == 0 ? 8u : list->cap * 2u;
        IrStmtId* next = static_cast<IrStmtId*>(arena_alloc(list->arena, sizeof(IrStmtId) * cap, 4));
        if (next == nullptr) return Status::Full;
        for (U32 i = 0; i < list->count; ++i) next[i] = list->ids[i];
        list->ids = next;
        list->cap = cap;
    }
    list->ids[list->count++] = id;
    return Status::Ok;
}

} // namespace pe
