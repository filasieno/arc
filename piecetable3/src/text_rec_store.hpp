#pragma once

#include "ecs/arena.hpp"
#include "piecetable3/types.hpp"

namespace piecetable3 {

struct TextRec {
    U32 left;
    U32 right;
    U32 height;
    U32 refcount;
    U32 next_free;
    U32 slot_next;
    U64 off;
    U64 size;
    U64 left_sum_size;
};

struct TextRecTable {
    pe::EcsArena* arena;
    U32 cap;
    U32 used;
    U32 unused;
    U32 slots;
    U32 root;
    U32 free_head;
    U32 slot_free;
};

struct ArcState {
    pe::EcsArena bytes;
    pe::EcsArena recs;
    TextRecTable table;
    U64 size;
};

constexpr U32 text_rec_none_index() { return 0xffffffffu; }

bool text_rec_table_init(TextRecTable* table, pe::EcsArena* arena, U64 cover);
bool text_rec_table_cover_grow(ArcState* state, U64 new_size);
bool text_rec_table_cover_shrink(ArcState* state, U64 new_size);

}
