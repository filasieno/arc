#include "text_doc.hpp"
#include "text_doc_store.hpp"
#include "text_rec_store.hpp"
#include "segment_record.hpp"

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
    table->arena->used = table->arena->cap;
    if (!text_store_commit_pages(table->arena->ptr, old, table->arena->cap - old)) return false;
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
        U32 root = text_doc_root_alloc(&state->text.root_table, 1);
        if (root != text_doc_none_index()) {
            U32 slot = doc_slot_alloc(&state->text.doc_table);
            if (slot == text_doc_none_index() || slot == text_doc_reserved_index()) {
                text_doc_root_free(&state->text.root_table, root);
            } else {
                TextDocRootRec* rec = &docs(&state->text.doc_table)[slot];
                rec->root = root;
                rec->versions = 1;
                rec->live = 1;
                rec->next_free = text_doc_none_index();
                state->text.doc_table.used += 1u;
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
        U32 slot = doc_index(&state->text.doc_table, id);
        if (slot != text_doc_none_index()) {
            TextDocRootRec* rec = &docs(&state->text.doc_table)[slot];
            if (text_doc_root_unlink_all(&state->text.root_table, rec->root, rec->versions)) {
                doc_slot_free(&state->text.doc_table, slot);
                state->text.doc_table.used -= 1u;
                ok = true;
            }
        }
    }
    text_doc_debug_check(state, "after");
    return ok;
}

bool text_doc_live(ArcState* state, TextDocId id) {
    text_doc_debug_check(state, "before");
    bool live = state != nullptr && doc_index(&state->text.doc_table, id) != text_doc_none_index();
    text_doc_debug_check(state, "after");
    return live;
}

U32 text_doc_gen(ArcState* state, TextDocId id) {
    text_doc_debug_check(state, "before");
    U32 gen = 0;
    if (state != nullptr && doc_index(&state->text.doc_table, id) != text_doc_none_index()) gen = id.gen;
    text_doc_debug_check(state, "after");
    return gen;
}

U32 text_doc_versions(ArcState* state, TextDocId id) {
    text_doc_debug_check(state, "before");
    U32 versions = 0;
    if (state != nullptr) {
        U32 slot = doc_index(&state->text.doc_table, id);
        if (slot != text_doc_none_index()) versions = docs(&state->text.doc_table)[slot].versions;
    }
    text_doc_debug_check(state, "after");
    return versions;
}

U32 text_doc_version(ArcState* state, TextDocId id) {
    text_doc_debug_check(state, "before");
    U32 version = 0;
    if (state != nullptr) {
        U32 slot = doc_index(&state->text.doc_table, id);
        if (slot != text_doc_none_index()) version = text_doc_root_version(&state->text.root_table, docs(&state->text.doc_table)[slot].root);
    }
    text_doc_debug_check(state, "after");
    return version;
}

bool text_doc_add_version(ArcState* state, TextDocId id) {
    text_doc_debug_check(state, "before");
    bool ok = false;
    if (state != nullptr) {
        U32 slot = doc_index(&state->text.doc_table, id);
        if (slot != text_doc_none_index()) {
            TextDocRootRec* rec = &docs(&state->text.doc_table)[slot];
            U32 current = rec->root;
            U32 version = text_doc_root_version(&state->text.root_table, current);
            if (version != 0 && version != 0xffffffffu) {
                U32 added = text_doc_root_alloc(&state->text.root_table, version + 1u);
                if (added != text_doc_none_index() && text_doc_root_link(&state->text.root_table, current, added)) {
                    TextDocRoot* src = text_doc_root_ptr(&state->text.root_table, current);
                    TextDocRoot* dst = text_doc_root_ptr(&state->text.root_table, added);
                    if (src != nullptr && dst != nullptr) {
                        dst->tree = src->tree;
                        dst->tree_gen = src->tree_gen;
                        text_gc_root_store(&state->text, dst->tree);
                        dst->code_point_size = src->code_point_size;
                        dst->lines = src->lines;
                        dst->size = src->size;
                        dst->rec = src->rec;
                        dst->rec_gen = src->rec_gen;
                        dst->reserved[0] = src->reserved[0];
                    }
                    rec->root = added;
                    rec->versions += 1u;
                    ok = true;
                } else if (added != text_doc_none_index()) {
                    text_doc_root_free(&state->text.root_table, added);
                }
            }
        }
    }
    text_doc_debug_check(state, "after");
    return ok;
}

U32 text_doc_table_cap(ArcState* state) {
    text_doc_debug_check(state, "before");
    U32 cap = state == nullptr ? 0 : state->text.doc_table.cap;
    text_doc_debug_check(state, "after");
    return cap;
}

U32 text_doc_table_used(ArcState* state) {
    text_doc_debug_check(state, "before");
    U32 used = state == nullptr ? 0 : state->text.doc_table.used;
    text_doc_debug_check(state, "after");
    return used;
}

U32 text_doc_table_free(ArcState* state) {
    text_doc_debug_check(state, "before");
    U32 free = state == nullptr ? 0 : state->text.doc_table.free;
    text_doc_debug_check(state, "after");
    return free;
}

U32 text_doc_root_table_cap(ArcState* state) {
    text_doc_debug_check(state, "before");
    U32 cap = state == nullptr ? 0 : state->text.root_table.cap;
    text_doc_debug_check(state, "after");
    return cap;
}

U32 text_doc_root_table_used(ArcState* state) {
    text_doc_debug_check(state, "before");
    U32 used = state == nullptr ? 0 : state->text.root_table.used;
    text_doc_debug_check(state, "after");
    return used;
}

U32 text_doc_root_table_free(ArcState* state) {
    text_doc_debug_check(state, "before");
    U32 free = state == nullptr ? 0 : state->text.root_table.free;
    text_doc_debug_check(state, "after");
    return free;
}

static bool doc_arena_ok(const TextDocTable* table, char* err, U32 err_cap) {
    if (table->arena == nullptr || table->arena->ptr == nullptr) {
        err_set(err, err_cap, "doc arena");
        return false;
    }
    if (table->arena->fd < 0 || table->arena->cap < 4096u || (table->arena->cap & 4095u) != 0 || table->arena->used != table->arena->cap) {
        err_set(err, err_cap, "doc arena");
        return false;
    }
    if (table->cap == 0 || table->cap > (U32)(table->arena->cap / sizeof(TextDocRootRec)) || table->slots == 0 || table->slots > table->cap) {
        err_set(err, err_cap, "doc cap");
        return false;
    }
    return true;
}

bool text_doc_table_check_invariants(ArcState* state, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (state == nullptr) {
        err_set(err, err_cap, "null");
        return false;
    }
    const TextDocTable* docs_table = &state->text.doc_table;
    if (!doc_arena_ok(docs_table, err, err_cap)) return false;
    const TextDocRootRec* rec = docs(docs_table);
    if (rec[0].gen != 0 || rec[0].live != 0 || rec[0].versions != 0 || rec[0].root != text_doc_none_index() || rec[0].next_free != text_doc_none_index()) {
        err_set(err, err_cap, "doc reserved");
        return false;
    }
    U32 live_docs = 0;
    U32 free_docs = 0;
    for (U32 i = 1; i < docs_table->slots; i++) {
        if (rec[i].live != 0) {
            live_docs += 1u;
            if (rec[i].gen == 0 || rec[i].versions == 0 || rec[i].root == text_doc_none_index() || rec[i].root == text_doc_reserved_index() || rec[i].next_free != text_doc_none_index()) {
                err_set(err, err_cap, "doc live");
                return false;
            }
        } else if (rec[i].gen != 0) {
            free_docs += 1u;
            if (rec[i].versions != 0 || rec[i].root != text_doc_none_index()) {
                err_set(err, err_cap, "doc free");
                return false;
            }
        } else if (rec[i].versions != 0 || rec[i].root != text_doc_none_index() || rec[i].next_free != text_doc_none_index()) {
            err_set(err, err_cap, "doc retired");
            return false;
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
    if (live_docs != docs_table->used || free_walk != docs_table->free || free_docs != docs_table->free) {
        err_set(err, err_cap, "doc stats");
        return false;
    }
    return true;
}

bool text_doc_root_table_check_invariants(ArcState* state, char* err, U32 err_cap) {
    if (state == nullptr) {
        if (err != nullptr && err_cap != 0) err[0] = 0;
        err_set(err, err_cap, "null");
        return false;
    }
    return text_doc_root_table_invariants(&state->text.root_table, err, err_cap);
}

bool text_doc_check_invariants(ArcState* state, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (state == nullptr || state->text.doc_table.arena == nullptr || state->text.root_table.arena == nullptr) {
        err_set(err, err_cap, "null");
        return false;
    }
    if (state->text.doc_table.slots == 0 || state->text.root_table.slots == 0) {
        err_set(err, err_cap, "reserved");
        return false;
    }
    if (!text_doc_table_check_invariants(state, err, err_cap)) return false;
    if (state->text.root_table.arena->ptr == nullptr || state->text.root_table.cap == 0 || state->text.root_table.slots > state->text.root_table.cap) {
        return text_doc_root_table_invariants(&state->text.root_table, err, err_cap);
    }
    const TextDocRootRec* rec = docs(&state->text.doc_table);
    U32 live_roots = 0;
    for (U32 i = 1; i < state->text.doc_table.slots; i++) {
        if (rec[i].live == 0) continue;
        if (!text_doc_root_live(&state->text.root_table, rec[i].root)) {
            err_set(err, err_cap, "doc live");
            return false;
        }
        if (text_doc_root_version(&state->text.root_table, rec[i].root) != rec[i].versions) {
            err_set(err, err_cap, "doc version");
            return false;
        }
        U32 current = rec[i].root;
        U32 cur = current;
        for (U32 seen = 0; seen < rec[i].versions; seen++) {
            if (!text_doc_root_live(&state->text.root_table, cur)) {
                err_set(err, err_cap, "doc live");
                return false;
            }
            for (U32 j = 1; j < i; j++) {
                if (rec[j].live == 0) continue;
                U32 other = rec[j].root;
                U32 walk = other;
                for (U32 steps = 0; steps < rec[j].versions; steps++) {
                    if (walk == cur) {
                        err_set(err, err_cap, "root owner");
                        return false;
                    }
                    walk = text_doc_root_prev(&state->text.root_table, walk);
                }
            }
            live_roots += 1u;
            cur = text_doc_root_prev(&state->text.root_table, cur);
            if (seen + 1u < rec[i].versions && cur == current) {
                err_set(err, err_cap, "root circle");
                return false;
            }
        }
        if (cur != current) {
            err_set(err, err_cap, "root circle");
            return false;
        }
    }
    if (live_roots != state->text.root_table.used) {
        err_set(err, err_cap, "root stats");
        return false;
    }
    return text_doc_root_table_invariants(&state->text.root_table, err, err_cap);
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

U32 text_doc_slot(ArcState* state, TextDocId id) {
    if (state == nullptr) return text_doc_none_index();
    return doc_index(&state->text.doc_table, id);
}

}
