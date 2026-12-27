#pragma once

#include "piecetable3/state.hpp"
#include "piecetable3/types.hpp"

namespace piecetable3 {

TextDocId text_doc_none();
bool text_doc_is_none(TextDocId id);
TextDocId text_doc_alloc(ArcState* state);
bool text_doc_free(ArcState* state, TextDocId id);
bool text_doc_live(ArcState* state, TextDocId id);
U32 text_doc_gen(ArcState* state, TextDocId id);
U32 text_doc_versions(ArcState* state, TextDocId id);
U32 text_doc_version(ArcState* state, TextDocId id);
bool text_doc_add_version(ArcState* state, TextDocId id);
U32 text_doc_table_cap(ArcState* state);
U32 text_doc_table_used(ArcState* state);
U32 text_doc_table_free(ArcState* state);
U32 text_doc_root_table_cap(ArcState* state);
U32 text_doc_root_table_used(ArcState* state);
U32 text_doc_root_table_free(ArcState* state);
bool text_doc_table_check_invariants(ArcState* state, char* err, U32 err_cap);
bool text_doc_root_table_check_invariants(ArcState* state, char* err, U32 err_cap);
bool text_doc_check_invariants(ArcState* state, char* err, U32 err_cap);

}
