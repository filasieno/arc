#pragma once

#include "piecetable3/segment_pool.hpp"
#include "piecetable3/types.hpp"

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
TextNodeHdl text_node_hdl_alloc(TextNodeHdlPool* pool, SegmentId seg, U32 off, TextNodeType type, U32 bytes);
bool text_node_hdl_free(TextNodeHdlPool* pool, TextNodeHdl hdl);
bool text_node_hdl_live(TextNodeHdlPool* pool, TextNodeHdl hdl);
TextNodeHdl text_node_hdl_from_slot(TextNodeHdlPool* pool, U32 slot);
SegmentId text_node_hdl_segment(TextNodeHdlPool* pool, TextNodeHdl hdl);
U32 text_node_hdl_offset(TextNodeHdlPool* pool, TextNodeHdl hdl);
TextNodeType text_node_hdl_type(TextNodeHdlPool* pool, SegmentPool* segs, TextNodeHdl hdl);
U32 text_node_hdl_bytes(TextNodeHdlPool* pool, TextNodeHdl hdl);
TextNodeColor text_node_hdl_color(TextNodeHdlPool* pool, TextNodeHdl hdl);
bool text_node_hdl_set_color(TextNodeHdlPool* pool, TextNodeHdl hdl, TextNodeColor color);
bool text_node_hdl_move(TextNodeHdlPool* pool, TextNodeHdl hdl, SegmentId seg, U32 off);
U32 text_node_hdl_pool_live_count(TextNodeHdlPool* pool);
U32 text_node_hdl_pool_slots(TextNodeHdlPool* pool);
bool text_node_hdl_pool_check(TextNodeHdlPool* pool, SegmentPool* segs, char* err, U32 err_cap);
TextNodeHdl text_node_create(SegmentPool* segs, TextNodeHdlPool* pool, TextNodeType type, U32 bytes, U32 version);

}
