#pragma once

#include "ecs/arena.hpp"
#include "text_node_hdl_pool.hpp"

namespace piecetable3 {

constexpr U32 kHdlExtent = 4096u;
constexpr U32 kHdlSlotBytes = 20u;
constexpr U32 kHdlOffBits = 22u;
constexpr U32 kHdlOffMask = (1u << kHdlOffBits) - 1u;
constexpr U32 kHdlColorShift = 22u;
constexpr U32 kHdlColorMask = 0x3u;
constexpr U32 kHdlFreeBit = 1u << 24;
constexpr U32 kHdlSelfCap = 0x00ffffffu;

struct TextNodeHdlSlot {
    U32 segment;
    U32 pack;
    U32 gen;
    U32 gc_next;
    U32 stamp;
};

struct TextNodeHdlPool {
    pe::EcsArena arena;
    U32 slot_count;
    U32 live_count;
    U32 free_head;
};

}
