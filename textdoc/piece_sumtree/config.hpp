#pragma once

#include "textdoc/types.hpp"

namespace textdoc {

#ifndef TEXTDOC_NODE_BYTES
constexpr U32 kSumNodeBytes = 512;
#else
constexpr U32 kSumNodeBytes = TEXTDOC_NODE_BYTES;
#endif

constexpr U32 kSumHeaderBytes = 64;
constexpr U32 kSumEmbedMax = 9;
constexpr U32 kSumPathMax = 32;
constexpr U32 kSumLeafValueMax = 17;
constexpr U32 kSumLeafIndexStride = 11;
constexpr U32 kSumFanIndexStride = 17;

U32 sum_leaf_cap();
U32 sum_leaf_min();
U32 sum_fan_cap();
U32 sum_fan_min();

}
