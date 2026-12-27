#pragma once

#include "piecetable3/state.hpp"
#include "piecetable3/types.hpp"

namespace piecetable3 {

TextRecId text_rec_none();
bool text_rec_is_none(TextRecId id);
TextRecId text_rec_alloc(ArcState* state, U64 size);
bool text_rec_retain(ArcState* state, TextRecId id);
bool text_rec_release(ArcState* state, TextRecId id);
U64 text_rec_off(TextRecId id);
U64 text_rec_size(ArcState* state, TextRecId id);
U32 text_rec_refcount(ArcState* state, TextRecId id);
U32 text_rec_read(ArcState* state, TextRecId id, U64 off, void* out, U32 out_size);
U32 text_rec_write(ArcState* state, TextRecId id, U64 off, const void* in, U32 in_size);
U32 text_rec_table_cap(ArcState* state);
U32 text_rec_table_used(ArcState* state);
U32 text_rec_table_unused(ArcState* state);
bool text_rec_table_check(ArcState* state, char* err, U32 err_cap);

}
