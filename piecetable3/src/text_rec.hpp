#pragma once

#include "piecetable3/state.hpp"
#include "piecetable3/types.hpp"

namespace piecetable3 {

struct TextRecStats {
    U32 free_blocks;
    U32 live_blocks;
    U64 used_bytes;
    U64 unused_bytes;
};

TextRecId text_rec_none();
bool text_rec_is_none(TextRecId id);
TextRecId text_rec_alloc(ArcState* state, U64 size);
bool text_rec_free(ArcState* state, TextRecId id);
bool text_rec_retain(ArcState* state, TextRecId id);
bool text_rec_compact_step(ArcState* state);
bool text_rec_compact(ArcState* state);
TextRecId text_rec_iter_first(ArcState* state);
TextRecId text_rec_iter_next(ArcState* state, TextRecId id);
TextRecId text_rec_leftmost(ArcState* state);
TextRecId text_rec_rightmost(ArcState* state);
U64 text_rec_off(ArcState* state, TextRecId id);
U64 text_rec_size(ArcState* state, TextRecId id);
U32 text_rec_code_point_size(ArcState* state, TextRecId id);
U32 text_rec_refcount(ArcState* state, TextRecId id);
void text_rec_visit_begin(ArcState* state);
bool text_rec_visit_first(ArcState* state, TextRecId id);
U64 text_rec_read(ArcState* state, TextRecId id, U64 off, void* out, U64 out_size);
U64 text_rec_write(ArcState* state, TextRecId id, U64 off, const void* in, U64 in_size);
U32 text_rec_table_cap(ArcState* state);
U32 text_rec_table_used(ArcState* state);
U32 text_rec_table_free(ArcState* state);
bool text_rec_stats(ArcState* state, TextRecStats* out);
bool text_rec_check_invariants(ArcState* state, char* err, U32 err_cap);

}
