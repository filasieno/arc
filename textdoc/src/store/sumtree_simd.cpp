#include "store/sumtree_simd.hpp"

#ifdef TEXTDOC_SIMD
#include <immintrin.h>
#endif

namespace textdoc {

U64 sumtree_sum_u64(const U64* values, U32 count) {
    U64 sum = 0;
    U32 i = 0;
#ifdef TEXTDOC_SIMD
    __m256i acc = _mm256_setzero_si256();
    for (; i + 4 <= count; i += 4) {
        acc = _mm256_add_epi64(acc, _mm256_loadu_si256((const __m256i*)(values + i)));
    }
    alignas(32) U64 lanes[4];
    _mm256_store_si256((__m256i*)lanes, acc);
    sum = lanes[0] + lanes[1] + lanes[2] + lanes[3];
#endif
    for (; i < count; i++) sum += values[i];
    return sum;
}

U32 sumtree_sum_u32(const U32* values, U32 count) {
    U32 sum = 0;
    U32 i = 0;
#ifdef TEXTDOC_SIMD
    __m256i acc = _mm256_setzero_si256();
    for (; i + 8 <= count; i += 8) {
        acc = _mm256_add_epi32(acc, _mm256_loadu_si256((const __m256i*)(values + i)));
    }
    alignas(32) U32 lanes[8];
    _mm256_store_si256((__m256i*)lanes, acc);
    sum = lanes[0] + lanes[1] + lanes[2] + lanes[3] + lanes[4] + lanes[5] + lanes[6] + lanes[7];
#endif
    for (; i < count; i++) sum += values[i];
    return sum;
}

U32 sumtree_find_u64(const U64* values, U32 count, U64 offset, U64* prefix) {
    U64 seen = 0;
    U32 i = 0;
    if (!count) {
        *prefix = 0;
        return 0;
    }
#ifdef TEXTDOC_SIMD
    for (; i + 4 <= count; i += 4) {
        __m256i v = _mm256_loadu_si256((const __m256i*)(values + i));
        __m256i shifted = _mm256_slli_si256(v, 8);
        __m256i paired = _mm256_add_epi64(v, shifted);
        __m256i low = _mm256_permute4x64_epi64(paired, _MM_SHUFFLE(1, 1, 1, 1));
        __m256i high = _mm256_add_epi64(paired, low);
        __m256i ends = _mm256_blend_epi32(paired, high, 0xF0);
        __m256i base = _mm256_set1_epi64x((long long)seen);
        ends = _mm256_add_epi64(ends, base);
        __m256i target = _mm256_set1_epi64x((long long)offset);
        int mask = _mm256_movemask_pd(_mm256_castsi256_pd(_mm256_cmpgt_epi64(ends, target)));
        if (mask) {
            U32 bit = (U32)__builtin_ctz((unsigned)mask);
            U64 before = seen;
            if (bit) {
                alignas(32) U64 lane_ends[4];
                _mm256_store_si256((__m256i*)lane_ends, ends);
                before = lane_ends[bit - 1];
            }
            *prefix = before;
            return i + bit;
        }
        alignas(32) U64 lane_ends[4];
        _mm256_store_si256((__m256i*)lane_ends, ends);
        seen = lane_ends[3];
    }
#endif
    for (; i < count; i++) {
        if (i + 1 == count || offset < seen + values[i]) {
            *prefix = seen;
            return i;
        }
        seen += values[i];
    }
    *prefix = seen - values[count - 1];
    return count - 1;
}

}
