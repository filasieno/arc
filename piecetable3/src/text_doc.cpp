#include "piecetable3/text_doc.hpp"
#include "text_doc_store.hpp"
#include "text_rec_store.hpp"

#include <stdio.h>

#ifdef PIECETABLE3_COVERAGE
extern "C" int __llvm_profile_write_file(void);
#endif

namespace piecetable3 {

static TextDocRootRec* docs(TextDocTable* table) {
    return (TextDocRootRec*)table->arena->ptr;
}

static const TextDocRootRec* docs(const TextDocTable* table) {
    return (const TextDocRootRec*)table->arena->ptr;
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

static bool doc_table_grow(TextDocTable* table, U32 need) {
    if (need <= table->cap) return true;
    U64 need_bytes = (U64)need * sizeof(TextDocRootRec);
    if (need_bytes <= table->arena->cap) {
        table->cap = (U32)(table->arena->cap / sizeof(TextDocRootRec));
        table->arena->used = table->arena->cap;
        return true;
    }
    U64 extent = text_doc_default_extent();
    U64 target = 0;
    if (!text_store_grow_target(table->arena->cap, need_bytes, extent, &target)) return false;
    U64 old = table->arena->cap;
    if (!text_store_probe_alloc(target - old)) return false;
    if (pe::ecs_arena_resize(table->arena, target) != pe::Status::Ok) return false;
    if (!text_store_commit_pages(table->arena->ptr, old, table->arena->cap - old)) return false;
    table->arena->used = table->arena->cap;
    table->cap = (U32)(table->arena->cap / sizeof(TextDocRootRec));
    return true;
}

static U32 doc_slot_alloc(TextDocTable* table) {
    if (table->free_head != text_doc_none_index()) {
        U32 id = table->free_head;
        table->free_head = docs(table)[id].next_free;
        table->free -= 1u;
        docs(table)[id].next_free = text_doc_none_index();
        return id;
    }
    if (!doc_table_grow(table, table->slots + 1u)) return text_doc_none_index();
    U32 id = table->slots;
    table->slots += 1u;
    docs(table)[id].gen = 1;
    return id;
}

static void doc_slot_free(TextDocTable* table, U32 id) {
    TextDocRootRec* rec = &docs(table)[id];
    rec->root = text_doc_none_index();
    rec->versions = 0;
    rec->live = 0;
    rec->gen += 1u;
    rec->next_free = text_doc_none_index();
    if (rec->gen == 0) return;
    rec->next_free = table->free_head;
    table->free_head = id;
    table->free += 1u;
}

static U32 doc_index(const TextDocTable* table, TextDocId id) {
    if (id.gen == 0 || id.v == text_doc_none_index() || id.v == text_doc_reserved_index() || id.v >= table->slots) return text_doc_none_index();
    const TextDocRootRec* rec = docs(table);
    if (rec[id.v].live == 0 || rec[id.v].gen != id.gen) return text_doc_none_index();
    return id.v;
}

bool text_doc_table_init(TextDocTable* table, pe::EcsArena* arena) {
#if defined(TEXTDOC_DEBUG_SLOW)
    extern U32 piecetable3_test_fail_doc_init;
    if (piecetable3_test_fail_doc_init != 0) return false;
#endif
    if (table == nullptr || arena == nullptr || arena->ptr == nullptr) return false;
    table->arena = arena;
    table->cap = 0;
    table->used = 0;
    table->free = 0;
    table->slots = 0;
    table->free_head = text_doc_none_index();
    if (!doc_table_grow(table, 1)) return false;
    table->slots = 1;
    TextDocRootRec* rec = &docs(table)[text_doc_reserved_index()];
    rec->root = text_doc_none_index();
    rec->gen = 0;
    rec->versions = 0;
    rec->next_free = text_doc_none_index();
    rec->live = 0;
    table->used = 0;
    return true;
}

TextDocId text_doc_none() {
    TextDocId id{};
    id.v = text_doc_none_index();
    id.gen = 0;
    return id;
}

bool text_doc_is_none(TextDocId id) {
    return id.gen == 0 || id.v == text_doc_none_index() || id.v == text_doc_reserved_index();
}

TextDocId text_doc_alloc(ArcState* state) {
    text_doc_debug_check(state, "before");
    TextDocId id = text_doc_none();
    if (state != nullptr) {
        U32 root = text_doc_root_alloc(&state->root_table, 1);
        if (root != text_doc_none_index()) {
            U32 slot = doc_slot_alloc(&state->doc_table);
            if (slot == text_doc_none_index() || slot == text_doc_reserved_index()) {
                text_doc_root_free(&state->root_table, root);
            } else {
                TextDocRootRec* rec = &docs(&state->doc_table)[slot];
                rec->root = root;
                rec->versions = 1;
                rec->live = 1;
                rec->next_free = text_doc_none_index();
                state->doc_table.used += 1u;
                id.v = slot;
                id.gen = rec->gen;
            }
        }
    }
    text_doc_debug_check(state, "after");
    return id;
}

bool text_doc_free(ArcState* state, TextDocId id) {
    text_doc_debug_check(state, "before");
    bool ok = false;
    if (state != nullptr) {
        U32 slot = doc_index(&state->doc_table, id);
        if (slot != text_doc_none_index()) {
            TextDocRootRec* rec = &docs(&state->doc_table)[slot];
            if (text_doc_root_unlink_all(&state->root_table, rec->root, rec->versions)) {
                doc_slot_free(&state->doc_table, slot);
                state->doc_table.used -= 1u;
                ok = true;
            }
        }
    }
    text_doc_debug_check(state, "after");
    return ok;
}

bool text_doc_live(ArcState* state, TextDocId id) {
    text_doc_debug_check(state, "before");
    bool live = state != nullptr && doc_index(&state->doc_table, id) != text_doc_none_index();
    text_doc_debug_check(state, "after");
    return live;
}

U32 text_doc_gen(ArcState* state, TextDocId id) {
    text_doc_debug_check(state, "before");
    U32 gen = 0;
    if (state != nullptr && doc_index(&state->doc_table, id) != text_doc_none_index()) gen = id.gen;
    text_doc_debug_check(state, "after");
    return gen;
}

U32 text_doc_versions(ArcState* state, TextDocId id) {
    text_doc_debug_check(state, "before");
    U32 versions = 0;
    if (state != nullptr) {
        U32 slot = doc_index(&state->doc_table, id);
        if (slot != text_doc_none_index()) versions = docs(&state->doc_table)[slot].versions;
    }
    text_doc_debug_check(state, "after");
    return versions;
}

U32 text_doc_version(ArcState* state, TextDocId id) {
    text_doc_debug_check(state, "before");
    U32 version = 0;
    if (state != nullptr) {
        U32 slot = doc_index(&state->doc_table, id);
        if (slot != text_doc_none_index()) version = text_doc_root_version(&state->root_table, docs(&state->doc_table)[slot].root);
    }
    text_doc_debug_check(state, "after");
    return version;
}

bool text_doc_add_version(ArcState* state, TextDocId id) {
    text_doc_debug_check(state, "before");
    bool ok = false;
    if (state != nullptr) {
        U32 slot = doc_index(&state->doc_table, id);
        if (slot != text_doc_none_index()) {
            TextDocRootRec* rec = &docs(&state->doc_table)[slot];
            U32 current = rec->root;
            U32 version = text_doc_root_version(&state->root_table, current);
            if (version != 0 && version != 0xffffffffu) {
                U32 added = text_doc_root_alloc(&state->root_table, version + 1u);
                if (added != text_doc_none_index() && text_doc_root_link(&state->root_table, current, added)) {
                    rec->root = added;
                    rec->versions += 1u;
                    ok = true;
                } else if (added != text_doc_none_index()) {
                    text_doc_root_free(&state->root_table, added);
                }
            }
        }
    }
    text_doc_debug_check(state, "after");
    return ok;
}

U32 text_doc_table_cap(ArcState* state) {
    text_doc_debug_check(state, "before");
    U32 cap = state == nullptr ? 0 : state->doc_table.cap;
    text_doc_debug_check(state, "after");
    return cap;
}

U32 text_doc_table_used(ArcState* state) {
    text_doc_debug_check(state, "before");
    U32 used = state == nullptr ? 0 : state->doc_table.used;
    text_doc_debug_check(state, "after");
    return used;
}

U32 text_doc_table_free(ArcState* state) {
    text_doc_debug_check(state, "before");
    U32 free = state == nullptr ? 0 : state->doc_table.free;
    text_doc_debug_check(state, "after");
    return free;
}

U32 text_doc_root_table_cap(ArcState* state) {
    text_doc_debug_check(state, "before");
    U32 cap = state == nullptr ? 0 : state->root_table.cap;
    text_doc_debug_check(state, "after");
    return cap;
}

U32 text_doc_root_table_used(ArcState* state) {
    text_doc_debug_check(state, "before");
    U32 used = state == nullptr ? 0 : state->root_table.used;
    text_doc_debug_check(state, "after");
    return used;
}

U32 text_doc_root_table_free(ArcState* state) {
    text_doc_debug_check(state, "before");
    U32 free = state == nullptr ? 0 : state->root_table.free;
    text_doc_debug_check(state, "after");
    return free;
}

bool text_doc_check_invariants(ArcState* state, char* err, U32 err_cap) {
    if (state == nullptr || state->doc_table.arena == nullptr || state->root_table.arena == nullptr) {
        err_set(err, err_cap, "null");
        return false;
    }
    const TextDocTable* docs_table = &state->doc_table;
    const TextDocRootTable* roots_table = &state->root_table;
    if (docs_table->slots == 0 || roots_table->slots == 0) {
        err_set(err, err_cap, "reserved");
        return false;
    }
    const TextDocRootRec* rec = docs(docs_table);
    if (rec[0].gen != 0 || rec[0].live != 0) {
        err_set(err, err_cap, "doc reserved");
        return false;
    }
    if (text_doc_root_gen(roots_table, 0) != 0 || text_doc_root_slot_version(roots_table, 0) != 0) {
        err_set(err, err_cap, "root reserved");
        return false;
    }
    U32 live_docs = 0;
    U32 free_docs = 0;
    U32 live_roots = 0;
    for (U32 i = 1; i < docs_table->slots; i++) {
        if (rec[i].live != 0) {
            live_docs += 1u;
            if (rec[i].gen == 0 || rec[i].versions == 0 || !text_doc_root_live(roots_table, rec[i].root)) {
                err_set(err, err_cap, "doc live");
                return false;
            }
            U32 cur = rec[i].root;
            U32 seen = 0;
            U32 newest = text_doc_root_version(roots_table, cur);
            do {
                if (text_doc_root_gen(roots_table, cur) == 0) {
                    err_set(err, err_cap, "root live");
                    return false;
                }
                U32 next = text_doc_root_next(roots_table, cur);
                U32 prev = text_doc_root_prev(roots_table, cur);
                if (text_doc_root_prev(roots_table, next) != cur || text_doc_root_next(roots_table, prev) != cur) {
                    err_set(err, err_cap, "root links");
                    return false;
                }
                if (text_doc_root_version(roots_table, cur) > newest) {
                    err_set(err, err_cap, "root version");
                    return false;
                }
                live_roots += 1u;
                seen += 1u;
                cur = prev;
            } while (cur != rec[i].root && seen <= rec[i].versions);
            if (seen != rec[i].versions) {
                err_set(err, err_cap, "root circle");
                return false;
            }
        } else {
            if (rec[i].gen != 0) free_docs += 1u;
        }
    }
    U32 free_walk = 0;
    U32 head = docs_table->free_head;
    while (head != text_doc_none_index()) {
        if (head == 0 || head >= docs_table->slots || rec[head].live != 0 || rec[head].gen == 0) {
            err_set(err, err_cap, "doc free list");
            return false;
        }
        free_walk += 1u;
        if (free_walk > docs_table->slots) {
            err_set(err, err_cap, "doc free cycle");
            return false;
        }
        head = rec[head].next_free;
    }
    U32 root_free_walk = 0;
    head = roots_table->free_head;
    while (head != text_doc_none_index()) {
        if (head == 0 || head >= roots_table->slots || text_doc_root_live(roots_table, head) || text_doc_root_gen(roots_table, head) == 0) {
            err_set(err, err_cap, "root free list");
            return false;
        }
        root_free_walk += 1u;
        if (root_free_walk > roots_table->slots) {
            err_set(err, err_cap, "root free cycle");
            return false;
        }
        head = text_doc_root_next_free(roots_table, head);
    }
    if (live_docs != docs_table->used || free_walk != docs_table->free || free_docs != docs_table->free) {
        err_set(err, err_cap, "doc stats");
        return false;
    }
    if (live_roots != roots_table->used || root_free_walk != roots_table->free) {
        err_set(err, err_cap, "root stats");
        return false;
    }
    return true;
}

void text_doc_debug_check(ArcState* state, const char* when) {
#ifdef TEXTDOC_DEBUG_SLOW
    extern U32 piecetable3_test_skip_doc_check;
    if (state == nullptr || piecetable3_test_skip_doc_check != 0) return;
    char err[80];
    err[0] = 0;
    if (!text_doc_check_invariants(state, err, 80)) {
        fprintf(stderr, "TEXTDOC_DEBUG_SLOW %s: %s\n", when, err);
#ifdef PIECETABLE3_COVERAGE
        __llvm_profile_write_file();
#endif
        __builtin_trap();
    }
#else
    (void)state;
    (void)when;
#endif
}

}
