#pragma once

#include "ecs/arena.hpp"
#include "piecetable3/types.hpp"

namespace piecetable3 {

struct ArcState;

struct TextDocRootRec {
    U32 root;
    U32 gen;
    U32 versions;
    U32 next_free;
    U32 live;
};

struct TextDocRoot {
    U32 version;
    U32 gen;
    U32 prev;
    U32 next;
    U32 next_free;
    U32 tree;
    U32 tree_gen;
    U32 code_point_size;
    U32 lines;
    U32 size;
    U32 rec;
    U32 rec_gen;
    U32 committed;
    U32 reserved[3];
};

struct TextDocTable {
    pe::EcsArena* arena;
    U32 cap;
    U32 used;
    U32 free;
    U32 slots;
    U32 free_head;
};

struct TextDocRootTable {
    pe::EcsArena* arena;
    U32 cap;
    U32 used;
    U32 free;
    U32 slots;
    U32 free_head;
};

constexpr U64 text_doc_default_extent() { return 4096; }

constexpr U64 text_doc_root_default_extent() { return 4096; }

constexpr U32 text_doc_none_index() { return 0xffffffffu; }

constexpr U32 text_doc_reserved_index() { return 0; }

bool text_doc_table_init(TextDocTable* table, pe::EcsArena* arena);
bool text_doc_root_table_init(TextDocRootTable* table, pe::EcsArena* arena);
U32 text_doc_root_alloc(TextDocRootTable* table, U32 version);
bool text_doc_root_free(TextDocRootTable* table, U32 index);
bool text_doc_root_live(const TextDocRootTable* table, U32 index);
U32 text_doc_root_version(const TextDocRootTable* table, U32 index);
U32 text_doc_root_slot_version(const TextDocRootTable* table, U32 index);
U32 text_doc_root_gen(const TextDocRootTable* table, U32 index);
U32 text_doc_root_prev(const TextDocRootTable* table, U32 index);
U32 text_doc_root_next(const TextDocRootTable* table, U32 index);
bool text_doc_root_link(TextDocRootTable* table, U32 current, U32 added);
bool text_doc_root_unlink_all(TextDocRootTable* table, U32 current, U32 versions);
U32 text_doc_root_next_free(const TextDocRootTable* table, U32 index);
bool text_doc_root_table_invariants(const TextDocRootTable* table, char* err, U32 err_cap);
void text_doc_debug_check(ArcState* state, const char* when);
TextDocRoot* text_doc_root_ptr(TextDocRootTable* table, U32 index);
U32 text_doc_slot(ArcState* state, TextDocId id);

}
