#pragma once

#include "ecs/arena.hpp"
#include "piecetable3/types.hpp"
#include "piecetable3/text_document_system.hpp"
#include "text_doc_store.hpp"
#include "text_rope_store.hpp"

namespace piecetable3 {

struct TextRec {
    U32 parent;
    U32 left;
    U32 right;
    U32 height;
    U32 refcount;
    U32 next_free;
    U32 gen;
    U32 live;
    U64 off;
    U64 size;
    U32 code_point_size;
    U32 pad;
};

struct TextRecTable {
    pe::EcsArena* arena;
    U32 cap;
    U32 used;
    U32 free;
    U32 slots;
    U32 root;
    U32 left;
    U32 right;
    U32 free_head;
    U32 trim_id;
    U32 shrink_pending;
    U32 free_blocks;
    U32 live_blocks;
    U64 trim_size;
    U64 shrink_size;
    U64 used_bytes;
    U64 unused_bytes;
};

struct SegmentPool;
struct TextNodeHdlPool;

struct TextDocumentSystem {
    pe::EcsArena bytes;
    pe::EcsArena recs;
    pe::EcsArena docs;
    pe::EcsArena roots;
    pe::EcsArena ropes;
    pe::EcsArena rope_vers;
    TextRecTable table;
    TextDocTable doc_table;
    TextDocRootTable root_table;
    TextRopeTable rope_table;
    TextRopeVerTable rope_ver_table;
    SegmentPool* segs;
    TextNodeHdlPool* hdls;
    U64 size;
    U64 extent;
    U32 gc_phase;
    U32 grey_head;
    U32 paint_slot;
    U32 root_doc;
    U32 root_walk;
    U32 root_left;
    U32 sweep_seg;
    U32 sweep_off;
    U32 compact_seg;
    U32 compact_off;
    U32 write_version;
    U32 rec_visit;
    U32 ready;
};

struct ArcState {
    TextDocumentSystem text;
};

constexpr U64 text_store_default_extent() { return 64ull * 1024ull * 1024ull; }

constexpr U64 text_rec_default_extent() { return 4096; }

constexpr U32 text_rec_none_index() { return 0xffffffffu; }

bool text_rec_table_init(TextRecTable* table, pe::EcsArena* arena, U64 cover);
bool text_rec_table_can_cover_grow(ArcState* state, U64 new_size);
bool text_rec_table_cover_grow(ArcState* state, U64 new_size);
bool text_rec_table_cover_shrink(ArcState* state, U64 new_size);
void text_rec_table_cover_shrink_commit(ArcState* state);
void text_rec_table_cover_shrink_abort(ArcState* state);
void text_rec_debug_check(ArcState* state, const char* when);
bool text_store_round(U64 size, U64* out);
bool text_store_grow_target(U64 current, U64 need, U64 extent, U64* out);
bool text_store_can_alloc(U64 bytes);
bool text_store_commit_pages(void* ptr, U64 off, U64 bytes);
bool text_store_probe_alloc(U64 bytes);
bool text_store_ready_grow(ArcState* state, U64 need, U64* target);
bool text_document_system_init(TextDocumentSystem* sys);

}
