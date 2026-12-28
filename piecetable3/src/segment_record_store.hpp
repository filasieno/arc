#pragma once

#include "segment_record.hpp"
#include "segment_pool_store.hpp"

namespace piecetable3 {

constexpr U32 kRecordHeaderBytes = 4u;
constexpr U32 kRecordFooterBytes = 4u;
constexpr U32 kRecordOverhead = 8u;
constexpr U32 kMinRecordBytes = 8u;
constexpr U32 kMinWildBytes = 4u;
constexpr U32 kSelfIdMask = 0x00ffffffu;
constexpr U32 kMaxSelfId = 0x00ffffffu;
constexpr U32 kRecordWildBit = 0x80000000u;
constexpr U32 kFreeSizeMask = 0x007fffffu;

constexpr U32 kNodeVersionOff = 0u;
constexpr U32 kNodeCountOff = 4u;
constexpr U32 kLeafLinksOff = 8u;
constexpr U32 kVecInnerSizeOff = 8u;
constexpr U32 kVecInnerUnitsOff = 12u;
constexpr U32 kVecInnerLinesOff = 16u;
constexpr U32 kVecInnerKidsOff = 20u;
constexpr U32 kRopeInnerSizeOff = 8u;
constexpr U32 kRopeInnerUnitsOff = 12u;
constexpr U32 kRopeInnerKidsOff = 16u;

constexpr U32 kLineVecLeafBody2 = 40u;
constexpr U32 kLineVecLeafBody4 = 72u;
constexpr U32 kLineVecLeafBody8 = 136u;
constexpr U32 kLineVecLeafBody16 = 264u;
constexpr U32 kLineVecInnerBody2 = 28u;
constexpr U32 kLineVecInnerBody4 = 36u;
constexpr U32 kLineVecInnerBody8 = 52u;
constexpr U32 kLineVecInnerBody16 = 84u;
constexpr U32 kLineRopeLeafBody1 = 24u;
constexpr U32 kLineRopeLeafBody2 = 40u;
constexpr U32 kLineRopeLeafBody3 = 56u;
constexpr U32 kLineRopeInnerBody2 = 24u;
constexpr U32 kLineRopeInnerBody3 = 28u;

}
