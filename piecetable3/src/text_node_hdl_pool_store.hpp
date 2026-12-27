#pragma once

#include "ecs/arena.hpp"
#include "piecetable3/text_node_hdl_pool.hpp"

namespace piecetable3 {

constexpr U32 kHdlExtent = 4096u;
constexpr U32 kHdlSlotBytes = 12u;
constexpr U32 kHdlOffBits = 22u;
constexpr U32 kHdlOffMask = (1u << kHdlOffBits) - 1u;
constexpr U32 kHdlColorShift = 22u;
constexpr U32 kHdlColorMask = 0x3u;
constexpr U32 kHdlFreeBit = 1u << 24;
constexpr U32 kHdlSizeShift = 25u;
constexpr U32 kHdlSizeMask = 0x7u;

struct TextNodeHdlSlot {
    U32 segment;
    U32 pack;
    U32 gen;
};

struct TextNodeHeader {
    U8 type;
    U8 flags;
    U16 bytes;
    U32 version;
    U32 gc_next;
    U32 self;
};

struct TextNodeHdlPool {
    pe::EcsArena arena;
    U32 slot_count;
    U32 live_count;
    U32 free_head;
};

}
