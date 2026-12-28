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
    table->arena->used = table->arena->cap;
    if (!text_store_commit_pages(table->arena->ptr, old, table->arena->cap - old)) return false;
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
    root->tree = 0;
    root->tree_gen = 0;
    root->code_point_size = 0;
    root->lines = 0;
    root->size = 0;
    root->rec = 0;
    root->rec_gen = 0;
    root->committed = 0;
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
    root->tree = 0;
    root->tree_gen = 0;
    root->code_point_size = 0;
    root->lines = 1;
    root->size = 0;
    root->rec = 0;
    root->rec_gen = 0;
    root->committed = 0;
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

static void err_set(char* err, U32 err_cap, const char* msg) {
    if (err == nullptr || err_cap == 0) return;
    U32 i = 0;
    while (msg[i] != 0 && i + 1u < err_cap) {
        err[i] = msg[i];
        i += 1u;
    }
    err[i] = 0;
}

static bool root_arena_ok(const TextDocRootTable* table, char* err, U32 err_cap) {
    if (table->arena == nullptr || table->arena->ptr == nullptr) {
        err_set(err, err_cap, "root arena");
        return false;
    }
    if (table->arena->fd < 0 || table->arena->cap < 4096u || (table->arena->cap & 4095u) != 0 || table->arena->used != table->arena->cap) {
        err_set(err, err_cap, "root arena");
        return false;
    }
    if (table->cap == 0 || table->cap > (U32)(table->arena->cap / sizeof(TextDocRoot)) || table->slots == 0 || table->slots > table->cap) {
        err_set(err, err_cap, "root cap");
        return false;
    }
    return true;
}

bool text_doc_root_table_invariants(const TextDocRootTable* table, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (!root_arena_ok(table, err, err_cap)) return false;
    const TextDocRoot* root = roots(table);
    if (root[0].gen != 0 || root[0].version != 0 || root[0].next_free != text_doc_none_index()) {
        err_set(err, err_cap, "root reserved");
        return false;
    }
    U32 live_roots = 0;
    U32 free_roots = 0;
    for (U32 i = 1; i < table->slots; i++) {
        if (root[i].version != 0) {
            live_roots += 1u;
            if (root[i].gen == 0 || root[i].next_free != text_doc_none_index()) {
                err_set(err, err_cap, "root live");
                return false;
            }
            if (root[i].prev >= table->slots || root[i].next >= table->slots || root[root[i].prev].version == 0 || root[root[i].next].version == 0) {
                err_set(err, err_cap, "root links");
                return false;
            }
        } else if (root[i].gen != 0) {
            free_roots += 1u;
            if (root[i].prev != text_doc_none_index() || root[i].next != text_doc_none_index()) {
                err_set(err, err_cap, "root free");
                return false;
            }
        } else if (root[i].prev != text_doc_none_index() || root[i].next != text_doc_none_index() || root[i].next_free != text_doc_none_index()) {
            err_set(err, err_cap, "root retired");
            return false;
        }
    }
    for (U32 i = 1; i < table->slots; i++) {
        if (root[i].version == 0) continue;
        U32 newest = i;
        U32 cur = root[i].next;
        U32 seen = 1;
        while (cur != i && seen <= table->slots) {
            if (root[cur].version > root[newest].version) newest = cur;
            cur = root[cur].next;
            seen += 1u;
        }
        if (cur != i) {
            err_set(err, err_cap, "root circle");
            return false;
        }
        if (root[root[i].next].prev != i) {
            err_set(err, err_cap, "root links");
            return false;
        }
        if (i != newest) continue;
        U32 expect = root[newest].version;
        cur = newest;
        for (U32 step = 0; step < root[newest].version; step++) {
            if (root[cur].version != expect) {
                err_set(err, err_cap, "root version");
                return false;
            }
            expect -= 1u;
            cur = root[cur].prev;
            if (step + 1u < root[newest].version && cur == newest) {
                err_set(err, err_cap, "root version");
                return false;
            }
        }
        if (cur != newest) {
            err_set(err, err_cap, "root version");
            return false;
        }
    }
    U32 free_walk = 0;
    U32 head = table->free_head;
    while (head != text_doc_none_index()) {
        if (head == 0 || head >= table->slots || root[head].version != 0 || root[head].gen == 0) {
            err_set(err, err_cap, "root free list");
            return false;
        }
        free_walk += 1u;
        if (free_walk > table->slots) {
            err_set(err, err_cap, "root free cycle");
            return false;
        }
        head = root[head].next_free;
    }
    if (live_roots != table->used || free_walk != table->free || free_roots != table->free) {
        err_set(err, err_cap, "root stats");
        return false;
    }
    return true;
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

TextDocRoot* text_doc_root_ptr(TextDocRootTable* table, U32 index) {
    if (table == nullptr || table->arena == nullptr || index >= table->slots) return nullptr;
    return &roots(table)[index];
}

}
