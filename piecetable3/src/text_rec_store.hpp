#pragma once

#include "ecs/arena.hpp"
#include "piecetable3/types.hpp"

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

struct ArcState {
    pe::EcsArena bytes;
    pe::EcsArena recs;
    TextRecTable table;
    U64 size;
    U64 extent;
};

constexpr U64 text_store_default_extent() { return 64ull * 1024ull * 1024ull; }

constexpr U32 text_rec_none_index() { return 0xffffffffu; }

bool text_rec_table_init(TextRecTable* table, pe::EcsArena* arena, U64 cover);
bool text_rec_table_cover_grow(ArcState* state, U64 new_size);
bool text_rec_table_cover_shrink(ArcState* state, U64 new_size);
void text_rec_table_cover_shrink_commit(ArcState* state);
void text_rec_table_cover_shrink_abort(ArcState* state);
void text_rec_debug_check(ArcState* state, const char* when);

}
