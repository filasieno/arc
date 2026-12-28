#pragma once

#include "ecs/arena.hpp"
#include "text_node_hdl_pool.hpp"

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

constexpr U32 kNodeHeaderTypeMask = 0xfu;
constexpr U32 kNodeHeaderFlagsShift = 4u;
constexpr U32 kNodeHeaderFlagsMask = 0xfu;
constexpr U32 kNodeHeaderSizeShift = 8u;
constexpr U32 kNodeHeaderSizeMask = 0x7u;
constexpr U32 kNodeHeaderSelfShift = 11u;
constexpr U32 kNodeHeaderSelfMask = 0x1fffffu;
constexpr U32 kNodeHeaderGcMask = 0x1fffffu;
constexpr U32 kNodeHeaderSlotMax = 0x1fffffu;

struct TextNodeHeader {
    U32 pack;
    U32 version;
    U32 link;
};

inline U32 text_node_size_class(U32 bytes) {
    if (bytes == 48u) return 1u;
    if (bytes == 80u) return 2u;
    if (bytes == 128u) return 3u;
    if (bytes == 256u) return 4u;
    if (bytes == 512u) return 5u;
    return 0u;
}

inline U32 text_node_size_bytes(U32 size_class) {
    if (size_class == 1u) return 48u;
    if (size_class == 2u) return 80u;
    if (size_class == 3u) return 128u;
    if (size_class == 4u) return 256u;
    if (size_class == 5u) return 512u;
    return 0u;
}

inline TextNodeType text_node_header_type(const TextNodeHeader* header) { return (TextNodeType)(header->pack & kNodeHeaderTypeMask); }
inline U32 text_node_header_flags(const TextNodeHeader* header) { return (header->pack >> kNodeHeaderFlagsShift) & kNodeHeaderFlagsMask; }
inline U32 text_node_header_size_class(const TextNodeHeader* header) { return (header->pack >> kNodeHeaderSizeShift) & kNodeHeaderSizeMask; }
inline U32 text_node_header_bytes(const TextNodeHeader* header) { return text_node_size_bytes(text_node_header_size_class(header)); }
inline U32 text_node_header_self(const TextNodeHeader* header) { return (header->pack >> kNodeHeaderSelfShift) & kNodeHeaderSelfMask; }
inline U32 text_node_header_gc_next(const TextNodeHeader* header) { return header->link & kNodeHeaderGcMask; }

inline void text_node_header_set_type(TextNodeHeader* header, U32 type) { header->pack = (header->pack & ~kNodeHeaderTypeMask) | (type & kNodeHeaderTypeMask); }
inline void text_node_header_set_flags(TextNodeHeader* header, U32 flags) { header->pack = (header->pack & ~(kNodeHeaderFlagsMask << kNodeHeaderFlagsShift)) | ((flags & kNodeHeaderFlagsMask) << kNodeHeaderFlagsShift); }
inline void text_node_header_set_bytes(TextNodeHeader* header, U32 bytes) { header->pack = (header->pack & ~(kNodeHeaderSizeMask << kNodeHeaderSizeShift)) | ((text_node_size_class(bytes) & kNodeHeaderSizeMask) << kNodeHeaderSizeShift); }
inline void text_node_header_set_self(TextNodeHeader* header, U32 self) { header->pack = (header->pack & ~(kNodeHeaderSelfMask << kNodeHeaderSelfShift)) | ((self & kNodeHeaderSelfMask) << kNodeHeaderSelfShift); }
inline void text_node_header_set_gc_next(TextNodeHeader* header, U32 gc_next) { header->link = gc_next & kNodeHeaderGcMask; }

struct TextNodeHdlPool {
    pe::EcsArena arena;
    U32 slot_count;
    U32 live_count;
    U32 free_head;
};

}
