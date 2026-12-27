#pragma once

#include "textdoc/types.hpp"

namespace textdoc {

U64 sumtree_sum_u64(const U64* values, U32 count);
U32 sumtree_sum_u32(const U32* values, U32 count);
U32 sumtree_find_u64(const U64* values, U32 count, U64 offset, U64* prefix);

}
