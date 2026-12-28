#pragma once

#include "piecetable3/types.hpp"
#include "segment_record.hpp"

namespace piecetable3 {

struct TextNodeHdlPool;

enum TextNodeColor : U32 {
    TextNodeWhite = 0,
    TextNodeGrey = 1,
    TextNodeBlack = 2,
};

TextNodeHdlPool* text_node_hdl_pool_create();
void text_node_hdl_pool_destroy(TextNodeHdlPool* pool);
TextNodeHdl text_node_hdl_none();
bool text_node_hdl_is_none(TextNodeHdl hdl);
TextNodeHdl text_node_hdl_alloc(TextDocumentSystem* sys, SegmentId seg, U32 off);
bool text_node_hdl_free(TextNodeHdlPool* pool, TextNodeHdl hdl);
bool text_node_hdl_live(TextNodeHdlPool* pool, TextNodeHdl hdl);
TextNodeHdl text_node_hdl_from_slot(TextNodeHdlPool* pool, U32 slot);
SegmentId text_node_hdl_segment(TextNodeHdlPool* pool, TextNodeHdl hdl);
U32 text_node_hdl_offset(TextNodeHdlPool* pool, TextNodeHdl hdl);
SegmentRecord text_node_hdl_kind(TextDocumentSystem* sys, TextNodeHdl hdl);
U32 text_node_hdl_bytes(TextDocumentSystem* sys, TextNodeHdl hdl);
TextNodeColor text_node_hdl_color(TextNodeHdlPool* pool, TextNodeHdl hdl);
bool text_node_hdl_set_color(TextNodeHdlPool* pool, TextNodeHdl hdl, TextNodeColor color);
bool text_node_hdl_move(TextNodeHdlPool* pool, TextNodeHdl hdl, SegmentId seg, U32 off);
U32 text_node_hdl_gc_next(TextNodeHdlPool* pool, TextNodeHdl hdl);
bool text_node_hdl_set_gc_next(TextNodeHdlPool* pool, TextNodeHdl hdl, U32 next);
U32 text_node_hdl_stamp(TextNodeHdlPool* pool, TextNodeHdl hdl);
bool text_node_hdl_set_stamp(TextNodeHdlPool* pool, TextNodeHdl hdl, U32 stamp);
U32 text_node_hdl_pool_live_count(TextNodeHdlPool* pool);
U32 text_node_hdl_pool_slots(TextNodeHdlPool* pool);
bool text_node_hdl_pool_check(TextDocumentSystem* sys, char* err, U32 err_cap);

}
