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

constexpr U32 kLineVecLeafBody2 = 36u;
constexpr U32 kLineVecLeafBody4 = 68u;
constexpr U32 kLineVecLeafBody8 = 132u;
constexpr U32 kLineVecLeafBody16 = 260u;
constexpr U32 kLineVecInnerBody2 = 24u;
constexpr U32 kLineVecInnerBody4 = 32u;
constexpr U32 kLineVecInnerBody8 = 48u;
constexpr U32 kLineVecInnerBody16 = 80u;
constexpr U32 kLineRopeLeafBody1 = 20u;
constexpr U32 kLineRopeLeafBody2 = 36u;
constexpr U32 kLineRopeLeafBody3 = 52u;
constexpr U32 kLineRopeInnerBody2 = 20u;
constexpr U32 kLineRopeInnerBody3 = 24u;

}
