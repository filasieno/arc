#include "piece_sumtree/config.hpp"

namespace textdoc {

U32 sum_leaf_cap() {
    U32 room = kSumNodeBytes > kSumHeaderBytes ? kSumNodeBytes - kSumHeaderBytes : 0;
    U32 cap = room / (kSumLeafIndexStride + kSumLeafValueMax);
    return cap < 4 ? 4 : cap;
}

U32 sum_leaf_min() {
    U32 cap = sum_leaf_cap();
    U32 min = cap / 2;
    return min < 2 ? 2 : min;
}

U32 sum_fan_cap() {
    U32 room = kSumNodeBytes > kSumHeaderBytes ? kSumNodeBytes - kSumHeaderBytes : 0;
    U32 cap = room / kSumFanIndexStride;
    return cap < 4 ? 4 : cap;
}

U32 sum_fan_min() {
    U32 cap = sum_fan_cap();
    U32 min = cap / 2;
    return min < 2 ? 2 : min;
}

}
