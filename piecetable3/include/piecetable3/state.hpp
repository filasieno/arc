#pragma once

#include "piecetable3/types.hpp"

namespace piecetable3 {

struct ArcState;

ArcState* arc_state_create();
ArcState* arc_state_create_cap(U64 cap);
void arc_state_destroy(ArcState* state);
U64 textdoc_doc_store_size(ArcState* state);
U32 textdoc_doc_store_read(ArcState* state, U64 off, void* out, U32 out_size);
U32 textdoc_doc_store_write(ArcState* state, U64 off, const void* in, U32 in_size);
bool textdoc_doc_store_truncate(ArcState* state, U64 size);

}
