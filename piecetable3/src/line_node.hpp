#pragma once

#include "piecetable3/state.hpp"
#include "piecetable3/types.hpp"
#include "segment_record.hpp"

namespace piecetable3 {

LineLink line_link_empty(U8 eol);
U32 line_eol_units(U8 eol);
U32 text_utf16_units(const U8* s, U32 n);
LineRopeId line_rope_from_slice(TextDocumentSystem* sys, TextRecId rec, U32 offset, U32 size);
LineVecId line_vec_leaf_from_links(TextDocumentSystem* sys, const LineLink* links, U32 count);
LineVecId line_vec_inner_from_kids(TextDocumentSystem* sys, const LineVecId* kids, U32 count);
U32 line_rope_units(TextDocumentSystem* sys, LineRopeId id);
U32 line_rope_size(TextDocumentSystem* sys, LineRopeId id);
U32 line_vec_size(TextDocumentSystem* sys, LineVecId id);
U32 line_vec_units(TextDocumentSystem* sys, LineVecId id);
U32 line_vec_lines(TextDocumentSystem* sys, LineVecId id);
U32 line_vec_count(TextDocumentSystem* sys, LineVecId id);
U8 line_vec_cap(TextDocumentSystem* sys, LineVecId id);
bool line_link_check(TextDocumentSystem* sys, LineLink link, char* err, U32 err_cap);
bool line_rope_check(TextDocumentSystem* sys, LineRopeId id, char* err, U32 err_cap);
bool line_vec_check(TextDocumentSystem* sys, LineVecId id, bool is_root, char* err, U32 err_cap);
bool line_tree_check(TextDocumentSystem* sys, TextNodeHdl root, char* err, U32 err_cap);
U32 line_rope_emit(TextDocumentSystem* sys, LineRopeId id, U8* out, U32 cap);

}
