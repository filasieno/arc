#pragma once

#include "piecetable3/types.hpp"

namespace piecetable3 {

enum SegmentRecord : U8 {
    SegmentRecordNone = 0,
    SegmentRecordFree = 1,
    SegmentRecordLineVecLeaf2 = 3,
    SegmentRecordLineVecLeaf4 = 4,
    SegmentRecordLineVecLeaf8 = 5,
    SegmentRecordLineVecLeaf16 = 6,
    SegmentRecordLineVecInner2 = 7,
    SegmentRecordLineVecInner4 = 8,
    SegmentRecordLineVecInner8 = 9,
    SegmentRecordLineVecInner16 = 10,
    SegmentRecordSealedLine = 11,
    SegmentRecordLineRopeLeaf2 = 12,
    SegmentRecordLineRopeLeaf3 = 13,
    SegmentRecordLineRopeInner2 = 14,
    SegmentRecordLineRopeInner3 = 15,
};

enum LineEol : U8 {
    LineEolNone = 0,
    LineEolLf = 1,
    LineEolCr = 2,
    LineEolCrLf = 3,
};

struct LineLink {
    U32 pack;
    U32 size;
    U32 code_point_size;
    U32 pad;
};

struct SliceLink {
    TextRecId rec;
    U32 off;
    U32 size;
    U32 code_point_size;
    U32 pad;
};

LineLink line_link_none();
LineLink line_link_make(U8 eol, LineRopeId rope, U32 size, U32 code_point_size);
U8 line_link_eol(LineLink link);
LineRopeId line_link_rope(LineLink link);
U32 line_link_size(LineLink link);
U32 line_link_code_point_size(LineLink link);
bool line_link_is_none(LineLink link);

SegmentRecord segment_record_kind(const U8* body);
SegmentRecord segment_header_kind(const U8* rec);
bool segment_header_is_wild(const U8* rec);
bool segment_record_is_wild(const U8* body);
U32 segment_header_bytes(const U8* rec);
U32 segment_record_self(const U8* body);
U32 segment_record_bytes(const U8* body);
U32 segment_record_body_bytes(SegmentRecord kind);
bool segment_record_is_live(SegmentRecord kind);
U32 segment_node_version(const U8* body);
void segment_node_set_version(U8* body, U32 version);
U32 segment_node_count(const U8* body);
void segment_node_set_count(U8* body, U32 count);
LineLink* segment_line_vec_leaf_links(U8* body);
const LineLink* segment_line_vec_leaf_links_c(const U8* body);
SliceLink* segment_line_rope_leaf_links(U8* body);
const SliceLink* segment_line_rope_leaf_links_c(const U8* body);
U32* segment_line_vec_inner_kids(U8* body);
const U32* segment_line_vec_inner_kids_c(const U8* body);
U32* segment_line_vec_inner_gens(U8* body);
const U32* segment_line_vec_inner_gens_c(const U8* body);
U32* segment_line_rope_inner_kids(U8* body);
const U32* segment_line_rope_inner_kids_c(const U8* body);
U32* segment_line_rope_inner_gens(U8* body);
const U32* segment_line_rope_inner_gens_c(const U8* body);
U32 segment_live_node_gen(TextDocumentSystem* sys, U32 self);
bool segment_link_gen_ok(TextDocumentSystem* sys, U32 self, U32 gen);
void text_gc_on_alloc(TextDocumentSystem* sys, U32 self);
void text_gc_on_free(TextDocumentSystem* sys, U32 self);
void text_gc_write_barrier(TextDocumentSystem* sys, U32 parent, U32 child);
void text_gc_root_store(TextDocumentSystem* sys, U32 child);
U32 segment_line_vec_inner_size(const U8* body);
U32 segment_line_vec_inner_code_point_size(const U8* body);
U32 segment_line_vec_inner_lines(const U8* body);
U32 segment_line_vec_inner_height(const U8* body);
U32 segment_line_rope_inner_size(const U8* body);
U32 segment_line_rope_inner_code_point_size(const U8* body);
U32 segment_line_rope_inner_height(const U8* body);
void segment_line_vec_inner_set_sums(U8* body, U32 size, U32 code_point_size, U32 lines);
void segment_line_vec_inner_set_height(U8* body, U32 height);
void segment_line_rope_inner_set_sums(U8* body, U32 size, U32 code_point_size);
void segment_line_rope_inner_set_height(U8* body, U32 height);

void free_seg_block_init(U8* body, U32 rec_bytes);
void free_seg_block_fini(U8* body);
U32 free_seg_block_bytes(const U8* body);
void wild_seg_block_init(U8* body, U32 rec_bytes);
void wild_seg_block_fini(U8* body);
U32 wild_seg_block_bytes(const U8* body);

LineVecId line_vec_leaf_create(TextDocumentSystem* sys, U8 cap, const LineLink* links, U32 count);
bool line_vec_leaf_rewrite(TextDocumentSystem* sys, LineVecId id, U8 cap, const LineLink* links, U32 count);
bool line_vec_leaf_read(TextDocumentSystem* sys, LineVecId id, LineLink* links, U32 cap, U32* count);
bool line_vec_leaf_delete(TextDocumentSystem* sys, LineVecId id);
void line_vec_leaf_init(U8* body, U32 self, U8 cap);
void line_vec_leaf_fini(U8* body);

LineVecId line_vec_inner_create(TextDocumentSystem* sys, U8 cap, const LineVecId* kids, U32 count, U32 size, U32 code_point_size, U32 lines);
bool line_vec_inner_rewrite(TextDocumentSystem* sys, LineVecId id, U8 cap, const LineVecId* kids, U32 count, U32 size, U32 code_point_size, U32 lines);
bool line_vec_inner_read(TextDocumentSystem* sys, LineVecId id, LineVecId* kids, U32 cap, U32* count, U32* size, U32* code_point_size, U32* lines);
bool line_vec_inner_delete(TextDocumentSystem* sys, LineVecId id);
void line_vec_inner_init(U8* body, U32 self, U8 cap);
void line_vec_inner_fini(U8* body);

LineRopeId line_rope_leaf_create(TextDocumentSystem* sys, U8 cap, const SliceLink* links, U32 count);
bool line_rope_leaf_rewrite(TextDocumentSystem* sys, LineRopeId id, U8 cap, const SliceLink* links, U32 count);
bool line_rope_leaf_read(TextDocumentSystem* sys, LineRopeId id, SliceLink* links, U32 cap, U32* count);
bool line_rope_leaf_delete(TextDocumentSystem* sys, LineRopeId id);
void line_rope_leaf_init(U8* body, U32 self, U8 cap);
void line_rope_leaf_fini(U8* body);

LineRopeId line_rope_inner_create(TextDocumentSystem* sys, U8 cap, const LineRopeId* kids, U32 count, U32 size, U32 code_point_size);
bool line_rope_inner_rewrite(TextDocumentSystem* sys, LineRopeId id, U8 cap, const LineRopeId* kids, U32 count, U32 size, U32 code_point_size);
bool line_rope_inner_read(TextDocumentSystem* sys, LineRopeId id, LineRopeId* kids, U32 cap, U32* count, U32* size, U32* code_point_size);
bool line_rope_inner_delete(TextDocumentSystem* sys, LineRopeId id);
void line_rope_inner_init(U8* body, U32 self, U8 cap);
void line_rope_inner_fini(U8* body);

U8* segment_record_body(TextDocumentSystem* sys, U32 self);
TextNodeHdl segment_record_hdl(TextDocumentSystem* sys, U32 self);
bool segment_live_delete(TextDocumentSystem* sys, U32 self);

}
