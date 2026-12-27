#pragma once

#include "piecetable3/segment_pool.hpp"
#include "piecetable3/state.hpp"
#include "piecetable3/text_node_hdl_pool.hpp"
#include "piecetable3/types.hpp"

namespace piecetable3 {

enum LineLinkKind : U8 {
    LineLinkEmpty = 0,
    LineLinkInline = 1,
    LineLinkSlice = 2,
    LineLinkNode2 = 3,
    LineLinkNode3 = 4,
    LineLinkLeaf4 = 5,
    LineLinkLeaf8 = 6,
    LineLinkLeaf16 = 7,
    LineLinkInner4 = 8,
    LineLinkInner8 = 9,
    LineLinkInner16 = 10,
};

enum LineEol : U8 {
    LineEolNone = 0,
    LineEolLf = 1,
    LineEolCr = 2,
    LineEolCrLf = 3,
};

struct LineLink {
    U8 kind;
    U8 eol;
    U16 aux;
    U32 units;
    U32 lines;
    U32 target;
};

LineLink line_link_none();
LineLink line_link_empty(U8 eol);
U32 line_eol_units(U8 eol);
U32 text_utf16_units(const U8* s, U32 n);
bool line_link_is_none(LineLink link);
TextNodeHdl text_slice_create(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextRecId rec, U32 offset, U32 size, U8 eol, U32 version);
TextNodeHdl text_inline_create(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, const U8* bytes, U8 len, U8 eol, U32 version);
TextNodeHdl text_leaf_create(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, const LineLink* children, U32 count, U32 version);
TextNodeHdl text_internal_create(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, const LineLink* children, U32 count, U32 version);
TextNodeHdl line_vec_leaf_create(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, const LineLink* links, U32 count, U32 version);
TextNodeHdl line_vec_inner_create(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, const LineLink* links, U32 count, U32 version);
LineLink line_link_from_node(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl, U8 eol);
U32 line_node_units(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl);
U32 line_node_lines(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl);
U32 line_node_count(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl);
U8 line_node_class(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl);
bool line_link_check(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, LineLink link, bool rope_child, char* err, U32 err_cap);
bool text_slice_check(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl, char* err, U32 err_cap);
bool text_inline_check(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl, char* err, U32 err_cap);
bool text_leaf_check(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl, char* err, U32 err_cap);
bool text_internal_check(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl, char* err, U32 err_cap);
bool line_vec_check(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl, bool is_root, char* err, U32 err_cap);
bool line_tree_check(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl root, char* err, U32 err_cap);

}
