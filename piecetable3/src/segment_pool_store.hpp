#pragma once

#include "ecs/arena.hpp"
#include "segment_pool.hpp"

namespace piecetable3 {

constexpr U32 kSegmentBytes = 2u * 1024u * 1024u;
constexpr U32 kSegmentHeaderBytes = 64u;
constexpr U32 kSegmentExtent = kSegmentBytes;
constexpr U32 kSegmentPayloadBytes = kSegmentBytes - kSegmentHeaderBytes;

struct SegmentHeader {
    U32 segment;
    U8 state;
    U8 flags;
    U16 pad0;
    U32 used;
    U32 live_bytes;
    U32 node_count;
    U32 live_nodes;
    U32 next;
    U32 prev;
    U32 sweep_off;
    U32 wild_body;
    U32 pad1[7];
};

struct SegmentPool {
    pe::EcsArena arena;
    U32 seg_count;
    U32 free_count;
    U32 used_count;
    U32 free_head;
    U32 used_head;
    U32 current;
};

}
