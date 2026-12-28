#pragma once

#include "piecetable3/state.hpp"
#include "piecetable3/types.hpp"
#include "segment_record.hpp"

namespace piecetable3 {

struct LineVecBulk {
    LineVecId head;
    LineVecId tail;
    U32 count;
    U32 tail_used;
};

LineLink line_link_empty(U8 eol);
U32 line_eol_units(U8 eol);
U32 text_utf16_units(const U8* s, U32 n);
bool slice_measure(TextDocumentSystem* sys, TextRecId rec, U32 offset, U32 size, U32* code_point_size);
LineRopeId line_rope_from_slice(TextDocumentSystem* sys, TextRecId rec, U32 offset, U32 size);
LineVecId line_vec_leaf_from_links(TextDocumentSystem* sys, const LineLink* links, U32 count);
LineVecId line_vec_inner_from_kids(TextDocumentSystem* sys, const LineVecId* kids, U32 count);
LineVecId line_vec_build(TextDocumentSystem* sys, const LineLink* links, U32 count);
void line_vec_bulk_init(LineVecBulk* bulk);
bool line_vec_bulk_push(TextDocumentSystem* sys, LineVecBulk* bulk, LineVecId id);
LineVecId line_vec_bulk_root(TextDocumentSystem* sys, LineVecBulk* bulk);
void line_vec_bulk_drop(TextDocumentSystem* sys, LineVecBulk* bulk);
bool line_vec_line_at(TextDocumentSystem* sys, LineVecId id, U32 line, LineLink* out, U32* start_units);
U32 line_vec_line_of_units(TextDocumentSystem* sys, LineVecId id, U32 units, U32* line_start);
U32 line_vec_collect(TextDocumentSystem* sys, LineVecId id, LineLink* out, U32 cap);
bool line_vec_split(TextDocumentSystem* sys, LineVecId root, U32 line, LineVecId* left, LineVecId* right);
LineVecId line_vec_concat(TextDocumentSystem* sys, LineVecId left, LineVecId right);
LineVecId line_vec_replace_span(TextDocumentSystem* sys, LineVecId root, U32 start_line, U32 end_line, const LineLink* links, U32 count);
LineRopeId line_rope_build(TextDocumentSystem* sys, const SliceLink* slices, U32 count);
LineRopeId line_rope_insert(TextDocumentSystem* sys, LineRopeId rope, U32 off, SliceLink slice);
LineRopeId line_rope_delete(TextDocumentSystem* sys, LineRopeId rope, U32 off, U32 len);
U32 line_rope_collect(TextDocumentSystem* sys, LineRopeId id, SliceLink* out, U32 cap);
U32 line_rope_read(TextDocumentSystem* sys, LineRopeId id, U32 off, U8* out, U32 cap);
U32 line_rope_code_point_size(TextDocumentSystem* sys, LineRopeId id);
U32 line_rope_size(TextDocumentSystem* sys, LineRopeId id);
U32 line_vec_size(TextDocumentSystem* sys, LineVecId id);
U32 line_vec_code_point_size(TextDocumentSystem* sys, LineVecId id);
U32 line_vec_lines(TextDocumentSystem* sys, LineVecId id);
U32 line_vec_count(TextDocumentSystem* sys, LineVecId id);
U32 line_vec_height(TextDocumentSystem* sys, LineVecId id);
U32 line_rope_height(TextDocumentSystem* sys, LineRopeId id);
U8 line_vec_cap(TextDocumentSystem* sys, LineVecId id);
bool line_link_check(TextDocumentSystem* sys, LineLink link, char* err, U32 err_cap);
bool line_rope_check(TextDocumentSystem* sys, LineRopeId id, char* err, U32 err_cap);
bool line_vec_check(TextDocumentSystem* sys, LineVecId id, bool is_root, char* err, U32 err_cap);
bool line_tree_check(TextDocumentSystem* sys, TextNodeHdl root, char* err, U32 err_cap);
U32 line_rope_emit(TextDocumentSystem* sys, LineRopeId id, U8* out, U32 cap);

}
