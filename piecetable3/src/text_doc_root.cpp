#include "text_doc_store.hpp"
#include "text_rec_store.hpp"

namespace piecetable3 {

static_assert(sizeof(TextDocRoot) == 64);

static TextDocRoot* roots(TextDocRootTable* table) {
    return (TextDocRoot*)table->arena->ptr;
}

static const TextDocRoot* roots(const TextDocRootTable* table) {
    return (const TextDocRoot*)table->arena->ptr;
}

static bool root_table_grow(TextDocRootTable* table, U32 need) {
    if (need <= table->cap) return true;
    U64 need_bytes = (U64)need * sizeof(TextDocRoot);
    if (need_bytes <= table->arena->cap) {
        table->cap = (U32)(table->arena->cap / sizeof(TextDocRoot));
        table->arena->used = table->arena->cap;
        return true;
    }
    U64 extent = text_doc_root_default_extent();
    U64 target = 0;
    if (!text_store_grow_target(table->arena->cap, need_bytes, extent, &target)) return false;
    U64 old = table->arena->cap;
    if (!text_store_probe_alloc(target - old)) return false;
    if (pe::ecs_arena_resize(table->arena, target) != pe::Status::Ok) return false;
    if (!text_store_commit_pages(table->arena->ptr, old, table->arena->cap - old)) return false;
    table->arena->used = table->arena->cap;
    table->cap = (U32)(table->arena->cap / sizeof(TextDocRoot));
    return true;
}

static U32 root_slot_alloc(TextDocRootTable* table) {
    if (table->free_head != text_doc_none_index()) {
        U32 id = table->free_head;
        table->free_head = roots(table)[id].next_free;
        table->free -= 1u;
        roots(table)[id].next_free = text_doc_none_index();
        return id;
    }
    if (!root_table_grow(table, table->slots + 1u)) return text_doc_none_index();
    U32 id = table->slots;
    table->slots += 1u;
    roots(table)[id].gen = 1;
    return id;
}

static void root_slot_free(TextDocRootTable* table, U32 id) {
    TextDocRoot* root = &roots(table)[id];
    root->version = 0;
    root->prev = text_doc_none_index();
    root->next = text_doc_none_index();
    root->gen += 1u;
    root->next_free = text_doc_none_index();
    if (root->gen == 0) return;
    root->next_free = table->free_head;
    table->free_head = id;
    table->free += 1u;
}

bool text_doc_root_table_init(TextDocRootTable* table, pe::EcsArena* arena) {
#if defined(TEXTDOC_DEBUG_SLOW)
    extern U32 piecetable3_test_fail_root_init;
    if (piecetable3_test_fail_root_init != 0) return false;
#endif
    if (table == nullptr || arena == nullptr || arena->ptr == nullptr) return false;
    table->arena = arena;
    table->cap = 0;
    table->used = 0;
    table->free = 0;
    table->slots = 0;
    table->free_head = text_doc_none_index();
    if (!root_table_grow(table, 1)) return false;
    table->slots = 1;
    TextDocRoot* root = &roots(table)[text_doc_reserved_index()];
    root->version = 0;
    root->gen = 0;
    root->prev = text_doc_none_index();
    root->next = text_doc_none_index();
    root->next_free = text_doc_none_index();
    table->used = 0;
    return true;
}

U32 text_doc_root_alloc(TextDocRootTable* table, U32 version) {
    if (table == nullptr || table->arena == nullptr || version == 0) return text_doc_none_index();
    U32 id = root_slot_alloc(table);
    if (id == text_doc_none_index() || id == text_doc_reserved_index()) return text_doc_none_index();
    TextDocRoot* root = &roots(table)[id];
    root->version = version;
    root->prev = id;
    root->next = id;
    root->next_free = text_doc_none_index();
    table->used += 1u;
    return id;
}

bool text_doc_root_free(TextDocRootTable* table, U32 index) {
    if (table == nullptr || !text_doc_root_live(table, index)) return false;
    root_slot_free(table, index);
    table->used -= 1u;
    return true;
}

bool text_doc_root_live(const TextDocRootTable* table, U32 index) {
    if (table == nullptr || table->arena == nullptr) return false;
    if (index == text_doc_none_index() || index == text_doc_reserved_index() || index >= table->slots) return false;
    return roots(table)[index].version != 0;
}

U32 text_doc_root_version(const TextDocRootTable* table, U32 index) {
    if (!text_doc_root_live(table, index)) return 0;
    return roots(table)[index].version;
}

U32 text_doc_root_slot_version(const TextDocRootTable* table, U32 index) {
    if (table == nullptr || table->arena == nullptr || index >= table->slots) return 0;
    return roots(table)[index].version;
}

U32 text_doc_root_gen(const TextDocRootTable* table, U32 index) {
    if (table == nullptr || table->arena == nullptr || index >= table->slots) return 0;
    return roots(table)[index].gen;
}

U32 text_doc_root_prev(const TextDocRootTable* table, U32 index) {
    if (!text_doc_root_live(table, index)) return text_doc_none_index();
    return roots(table)[index].prev;
}

U32 text_doc_root_next(const TextDocRootTable* table, U32 index) {
    if (!text_doc_root_live(table, index)) return text_doc_none_index();
    return roots(table)[index].next;
}

bool text_doc_root_link(TextDocRootTable* table, U32 current, U32 added) {
    if (!text_doc_root_live(table, current) || !text_doc_root_live(table, added)) return false;
    if (current == added) return false;
    TextDocRoot* root = roots(table);
    U32 next = root[current].next;
    if (!text_doc_root_live(table, next)) return false;
    root[added].prev = current;
    root[added].next = next;
    root[next].prev = added;
    root[current].next = added;
    return true;
}

U32 text_doc_root_next_free(const TextDocRootTable* table, U32 index) {
    if (table == nullptr || table->arena == nullptr || index >= table->slots) return text_doc_none_index();
    return roots(table)[index].next_free;
}

bool text_doc_root_unlink_all(TextDocRootTable* table, U32 current, U32 versions) {
    if (!text_doc_root_live(table, current) || versions == 0) return false;
    U32 cur = current;
    for (U32 i = 0; i < versions; i++) {
        if (!text_doc_root_live(table, cur)) return false;
        U32 prev = roots(table)[cur].prev;
        text_doc_root_free(table, cur);
        cur = prev;
    }
    return true;
}

}
