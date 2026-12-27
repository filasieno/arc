#pragma once

#include "piecetable3/types.hpp"

namespace piecetable3 {

struct SegmentPool;

enum TextNodeType : U32 {
    TextNodeNone = 0,
    TextNodeRecord = 1,
    TextNodeSlice = 2,
    TextNodeInline = 3,
    TextNode2 = 4,
    TextNode3 = 5,
    TextNodeLeaf4 = 6,
    TextNodeLeaf8 = 7,
    TextNodeLeaf16 = 8,
    TextNodeInner4 = 9,
    TextNodeInner8 = 10,
    TextNodeInner16 = 11,
    TextNodeRoot = 12,
};

SegmentPool* segment_pool_create();
void segment_pool_destroy(SegmentPool* pool);
U32 segment_pool_count(SegmentPool* pool);
U32 segment_pool_free_count(SegmentPool* pool);
U32 segment_pool_used_count(SegmentPool* pool);
SegmentId segment_pool_current(SegmentPool* pool);
U32 segment_pool_offset(SegmentPool* pool);
bool segment_pool_alloc_node(SegmentPool* pool, U32 bytes, SegmentId* seg, U32* off);
U8* segment_pool_at(SegmentPool* pool, SegmentId seg, U32 off);
bool segment_pool_release(SegmentPool* pool, SegmentId seg);
bool segment_pool_check(SegmentPool* pool, char* err, U32 err_cap);

}
