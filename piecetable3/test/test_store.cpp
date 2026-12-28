#include "piecetable3/state.hpp"
#include "text_rec.hpp"
#include "text_rec_store.hpp"

#include <gtest/gtest.h>
#include <string.h>
#include <time.h>

using namespace piecetable3;

static ArcState* fresh() {
    ArcState* state = arc_state_create();
    EXPECT_NE(state, nullptr);
    return state;
}

static void check_table(ArcState* state) {
    char err[80];
    err[0] = 0;
    EXPECT_TRUE(text_rec_check_invariants(state, err, 80)) << err;
}

static void check_bytes(ArcState* state, U64 used, U64 unused, U32 free_blocks, U32 live_blocks) {
    TextRecStats stats{};
    ASSERT_TRUE(text_rec_stats(state, &stats));
    EXPECT_EQ(stats.used_bytes, used);
    EXPECT_EQ(stats.unused_bytes, unused);
    EXPECT_EQ(stats.free_blocks, free_blocks);
    EXPECT_EQ(stats.live_blocks, live_blocks);
    EXPECT_EQ(stats.used_bytes + stats.unused_bytes, textdoc_doc_store_size(state));
}

static U32 walk_count(ArcState* state) {
    U32 n = 0;
    TextRecId id = text_rec_iter_first(state);
    while (!text_rec_is_none(id)) {
        n += 1u;
        id = text_rec_iter_next(state, id);
    }
    return n;
}

static bool walk_covers(ArcState* state) {
    U64 off = 0;
    TextRecId id = text_rec_iter_first(state);
    while (!text_rec_is_none(id)) {
        if (text_rec_off(state, id) != off) return false;
        off += text_rec_size(state, id);
        id = text_rec_iter_next(state, id);
    }
    return off == textdoc_doc_store_size(state);
}

TEST(DocStore, ArenasUseMemfdMapping) {
    ArcState* state = fresh();
    EXPECT_GE(state->text.bytes.fd, 0);
    EXPECT_GE(state->text.recs.fd, 0);
    EXPECT_GE(state->text.docs.fd, 0);
    EXPECT_GE(state->text.roots.fd, 0);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, CreateStartsAvlTableAt4KExtent) {
    ArcState* state = fresh();
    EXPECT_EQ(state->text.recs.cap, 4096u);
    EXPECT_EQ(text_rec_table_cap(state), 4096u / sizeof(TextRec));
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, AvlTableGrowsBy4KExtent) {
    ArcState* state = fresh();
    U32 cap = text_rec_table_cap(state);
    while (state->text.table.slots < cap) {
        TextRecId id = text_rec_alloc(state, 8);
        ASSERT_FALSE(text_rec_is_none(id));
    }
    TextRecId extra = text_rec_alloc(state, 8);
    ASSERT_FALSE(text_rec_is_none(extra));
    EXPECT_EQ(state->text.recs.cap, 8192u);
    EXPECT_EQ(text_rec_table_cap(state), 8192u / sizeof(TextRec));
    EXPECT_GT(text_rec_table_cap(state), cap);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, CreateStartsWithWildBlock) {
    ArcState* state = fresh();
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u);
    EXPECT_EQ(text_rec_table_used(state), 1u);
    EXPECT_EQ(text_rec_table_free(state), 0u);
    TextRecId wild = text_rec_leftmost(state);
    EXPECT_FALSE(text_rec_is_none(wild));
    EXPECT_EQ(wild.v, text_rec_rightmost(state).v);
    EXPECT_EQ(text_rec_refcount(state, wild), 0u);
    EXPECT_EQ(text_rec_off(state, wild), 0u);
    EXPECT_EQ(text_rec_size(state, wild), 4096u);
    check_bytes(state, 0u, 4096u, 1u, 0u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, ReadSizeWiderThanU32ClampsToStore) {
    ArcState* state = fresh();
    char out[4096];
    memset(out, 0, sizeof(out));
    U64 huge = 1ull << 32;
    EXPECT_EQ(textdoc_doc_store_read(state, 0, out, huge), 4096u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, WriteSizeWiderThanU32ClampsToStore) {
    ArcState* state = fresh();
    char in[4096];
    memset(in, 'A', sizeof(in));
    U64 huge = 1ull << 32;
    EXPECT_EQ(textdoc_doc_store_write(state, 0, in, huge), 4096u);
    char out[4];
    memset(out, 0, sizeof(out));
    EXPECT_EQ(textdoc_doc_store_read(state, 0, out, 4), 4u);
    EXPECT_EQ(memcmp(out, "AAAA", 4), 0);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, CreateCapRejectsUnroundableHugeSize) {
    ArcState* state = arc_state_create_cap(~0ull);
    EXPECT_EQ(state, nullptr);
    if (state != nullptr) arc_state_destroy(state);
}

TEST(DocStore, CreateHugeCapFailsWhenMemoryIsUnavailable) {
    timespec start{};
    timespec end{};
    clock_gettime(CLOCK_MONOTONIC, &start);
    ArcState* state = arc_state_create_cap(1ull << 40);
    clock_gettime(CLOCK_MONOTONIC, &end);
    double ms = (end.tv_sec - start.tv_sec) * 1000.0 + (end.tv_nsec - start.tv_nsec) / 1000000.0;
    EXPECT_EQ(state, nullptr);
    EXPECT_LT(ms, 400.0);
    if (state != nullptr) arc_state_destroy(state);
}

TEST(DocStore, TruncateHugeGrowFailsAndKeepsStore) {
    ArcState* state = fresh();
    timespec start{};
    timespec end{};
    clock_gettime(CLOCK_MONOTONIC, &start);
    EXPECT_FALSE(textdoc_doc_store_truncate(state, 1ull << 40));
    clock_gettime(CLOCK_MONOTONIC, &end);
    double ms = (end.tv_sec - start.tv_sec) * 1000.0 + (end.tv_nsec - start.tv_nsec) / 1000000.0;
    EXPECT_LT(ms, 400.0);
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, DefaultCreateDeclares64MbExtent) {
    ArcState* state = arc_state_create();
    ASSERT_NE(state, nullptr);
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u);
    EXPECT_EQ(state->text.extent, 64ull * 1024ull * 1024ull);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, TruncateGrowAddsOneDefaultExtent) {
    ArcState* state = fresh();
    U64 extent = 64ull * 1024ull * 1024ull;
    EXPECT_TRUE(textdoc_doc_store_truncate(state, extent + 4096u));
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u + extent);
    EXPECT_EQ(text_rec_size(state, text_rec_rightmost(state)), 4096u + extent);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, CreateCapDeclaresExtentAndGrowsByThatModule) {
    ArcState* state = arc_state_create_cap(8192);
    ASSERT_NE(state, nullptr);
    EXPECT_EQ(textdoc_doc_store_size(state), 8192u);
    EXPECT_EQ(state->text.extent, 8192u);
    EXPECT_TRUE(textdoc_doc_store_truncate(state, 12288));
    EXPECT_EQ(textdoc_doc_store_size(state), 16384u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, TruncateGrowAddsDeclaredExtent) {
    ArcState* state = arc_state_create_cap(8192);
    ASSERT_NE(state, nullptr);
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 4096));
    EXPECT_TRUE(textdoc_doc_store_truncate(state, 8192));
    EXPECT_EQ(textdoc_doc_store_size(state), 12288u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, TruncateRejectsUnroundableHugeSize) {
    ArcState* state = fresh();
    EXPECT_FALSE(textdoc_doc_store_truncate(state, ~0ull));
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, WriteThenReadRoundTrip) {
    ArcState* state = fresh();
    const char text[] = "piece-table-3";
    EXPECT_EQ(textdoc_doc_store_write(state, 16, text, strlen(text)), strlen(text));
    char out[32];
    memset(out, 0, sizeof(out));
    EXPECT_EQ(textdoc_doc_store_read(state, 16, out, strlen(text)), strlen(text));
    EXPECT_STREQ(out, text);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, TruncateGrowAfterShrinkZerosNewTail) {
    ArcState* state = fresh();
    char fill[16];
    memset(fill, 'Z', sizeof(fill));
    ASSERT_EQ(textdoc_doc_store_write(state, 4080, fill, 16), 16u);
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 9000));
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 4096));
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 9000));
    char out[16];
    memset(out, 1, sizeof(out));
    EXPECT_EQ(textdoc_doc_store_read(state, 8192, out, 16), 16u);
    char zero[16];
    memset(zero, 0, sizeof(zero));
    EXPECT_EQ(memcmp(out, zero, 16), 0);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, TruncateGrowKeepsOldBytes) {
    ArcState* state = fresh();
    const char text[] = "keep-me";
    ASSERT_EQ(textdoc_doc_store_write(state, 0, text, strlen(text)), strlen(text));
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 9000));
    EXPECT_GE(textdoc_doc_store_size(state), 9000u);
    char out[16];
    memset(out, 0, sizeof(out));
    ASSERT_EQ(textdoc_doc_store_read(state, 0, out, strlen(text)), strlen(text));
    EXPECT_STREQ(out, text);
    EXPECT_EQ(text_rec_refcount(state, text_rec_rightmost(state)), 0u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, TruncateShrinkDropsZeroTail) {
    ArcState* state = fresh();
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 9000));
    ASSERT_GT(textdoc_doc_store_size(state), 4096u);
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 4096));
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, TruncateShrinkFailsWhenLiveTailRemains) {
    ArcState* state = fresh();
    U64 size = textdoc_doc_store_size(state);
    TextRecId a = text_rec_alloc(state, size);
    ASSERT_FALSE(text_rec_is_none(a));
    ASSERT_GT(textdoc_doc_store_size(state), size);
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 12288));
    TextRecId b = text_rec_alloc(state, 64);
    ASSERT_FALSE(text_rec_is_none(b));
    EXPECT_EQ(text_rec_off(state, b), size);
    EXPECT_FALSE(textdoc_doc_store_truncate(state, size));
    EXPECT_GT(textdoc_doc_store_size(state), size);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, AllocSplitsWildAndKeepsRemainderUsed) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 100);
    ASSERT_FALSE(text_rec_is_none(a));
    EXPECT_EQ(text_rec_off(state, a), 0u);
    EXPECT_EQ(text_rec_size(state, a), 100u);
    EXPECT_EQ(text_rec_refcount(state, a), 1u);
    EXPECT_EQ(text_rec_table_used(state), 2u);
    EXPECT_EQ(text_rec_table_free(state), 0u);
    TextRecId wild = text_rec_rightmost(state);
    EXPECT_EQ(text_rec_refcount(state, wild), 0u);
    EXPECT_EQ(text_rec_off(state, wild), 100u);
    check_bytes(state, 100u, 3996u, 1u, 1u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, SecondAllocKeepsEarlierRecordIdentity) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 64);
    TextRecId b = text_rec_alloc(state, 32);
    ASSERT_FALSE(text_rec_is_none(a));
    ASSERT_FALSE(text_rec_is_none(b));
    EXPECT_EQ(text_rec_off(state, a), 0u);
    EXPECT_EQ(text_rec_off(state, b), 64u);
    EXPECT_EQ(a.v, text_rec_leftmost(state).v);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, ReadSizeWiderThanU32ClampsToRecord) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 8);
    ASSERT_FALSE(text_rec_is_none(a));
    ASSERT_EQ(text_rec_write(state, a, 0, "abcdefgh", 8), 8u);
    char out[8];
    memset(out, 0, sizeof(out));
    U64 huge = 1ull << 32;
    EXPECT_EQ(text_rec_read(state, a, 0, out, huge), 8u);
    EXPECT_EQ(memcmp(out, "abcdefgh", 8), 0);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, WriteSizeWiderThanU32ClampsToRecord) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 8);
    ASSERT_FALSE(text_rec_is_none(a));
    char in[8];
    memset(in, 'Z', sizeof(in));
    U64 huge = 1ull << 32;
    EXPECT_EQ(text_rec_write(state, a, 0, in, huge), 8u);
    char out[8];
    memset(out, 0, sizeof(out));
    EXPECT_EQ(text_rec_read(state, a, 0, out, 8), 8u);
    EXPECT_EQ(memcmp(out, "ZZZZZZZZ", 8), 0);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, WriteStoresCodePointSize) {
    ArcState* state = fresh();
    const char text[] = "a\xF0\x90\x90\x80" "b";
    TextRecId a = text_rec_alloc(state, 6);
    ASSERT_FALSE(text_rec_is_none(a));
    EXPECT_EQ(text_rec_write(state, a, 0, text, 6), 6u);
    EXPECT_EQ(text_rec_size(state, a), 6u);
    EXPECT_EQ(text_rec_code_point_size(state, a), 4u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, WriteCountsCodePointsAcrossScanChunks) {
    ArcState* state = fresh();
    U8 text[300];
    for (U32 i = 0; i < 100u; i++) {
        text[i * 3u] = 0xE2u;
        text[i * 3u + 1u] = 0x82u;
        text[i * 3u + 2u] = 0xACu;
    }
    TextRecId a = text_rec_alloc(state, 300);
    ASSERT_FALSE(text_rec_is_none(a));
    EXPECT_EQ(text_rec_write(state, a, 0, text, 300), 300u);
    EXPECT_EQ(text_rec_size(state, a), 300u);
    EXPECT_EQ(text_rec_code_point_size(state, a), 100u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, WriteReadStayInsideRecord) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 8);
    const char text[] = "abcdefghXYZ";
    EXPECT_EQ(text_rec_write(state, a, 0, text, 11), 8u);
    char out[8];
    memset(out, 0, sizeof(out));
    EXPECT_EQ(text_rec_read(state, a, 0, out, 8), 8u);
    EXPECT_EQ(memcmp(out, "abcdefgh", 8), 0);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, FreeLeavesZeroRefcountRecordUsed) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 40);
    TextRecId b = text_rec_alloc(state, 40);
    ASSERT_TRUE(text_rec_free(state, a));
    EXPECT_EQ(text_rec_refcount(state, a), 0u);
    EXPECT_EQ(text_rec_size(state, a), 40u);
    EXPECT_EQ(text_rec_table_used(state), 3u);
    EXPECT_EQ(text_rec_table_free(state), 0u);
    EXPECT_EQ(text_rec_refcount(state, b), 1u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, FreeOnlyReducesRefcountAndLeavesAdjacentZeros) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 40);
    TextRecId b = text_rec_alloc(state, 40);
    ASSERT_TRUE(text_rec_free(state, a));
    ASSERT_TRUE(text_rec_free(state, b));
    EXPECT_EQ(text_rec_refcount(state, a), 0u);
    EXPECT_EQ(text_rec_refcount(state, b), 0u);
    EXPECT_EQ(text_rec_table_used(state), 3u);
    EXPECT_EQ(text_rec_table_free(state), 0u);
    check_bytes(state, 0u, 4096u, 3u, 0u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, FreeRejectsDoubleFree) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 40);
    ASSERT_TRUE(text_rec_free(state, a));
    EXPECT_FALSE(text_rec_free(state, a));
    EXPECT_EQ(text_rec_refcount(state, a), 0u);
    check_bytes(state, 0u, 4096u, 2u, 0u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, FreeDoesNotMergeAcrossLiveRecord) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 16);
    TextRecId b = text_rec_alloc(state, 16);
    TextRecId c = text_rec_alloc(state, 16);
    ASSERT_TRUE(text_rec_free(state, a));
    ASSERT_TRUE(text_rec_free(state, c));
    EXPECT_EQ(text_rec_refcount(state, a), 0u);
    EXPECT_EQ(text_rec_refcount(state, b), 1u);
    EXPECT_EQ(text_rec_off(state, a), 0u);
    EXPECT_EQ(text_rec_off(state, b), 16u);
    EXPECT_EQ(text_rec_table_used(state), 4u);
    EXPECT_EQ(text_rec_table_free(state), 0u);
    EXPECT_EQ(text_rec_refcount(state, text_rec_rightmost(state)), 0u);
    EXPECT_EQ(text_rec_off(state, text_rec_rightmost(state)), 48u);
    check_bytes(state, 16u, 4080u, 3u, 1u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, RetainKeepsRecordUntilLastFree) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 16);
    ASSERT_TRUE(text_rec_retain(state, a));
    EXPECT_EQ(text_rec_refcount(state, a), 2u);
    ASSERT_TRUE(text_rec_free(state, a));
    EXPECT_EQ(text_rec_refcount(state, a), 1u);
    ASSERT_TRUE(text_rec_free(state, a));
    EXPECT_EQ(text_rec_refcount(state, a), 0u);
    EXPECT_EQ(text_rec_table_used(state), 2u);
    check_bytes(state, 0u, 4096u, 2u, 0u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, IteratorWalksLeftToRightCover) {
    ArcState* state = fresh();
    ASSERT_FALSE(text_rec_is_none(text_rec_alloc(state, 10)));
    ASSERT_FALSE(text_rec_is_none(text_rec_alloc(state, 20)));
    ASSERT_FALSE(text_rec_is_none(text_rec_alloc(state, 30)));
    EXPECT_EQ(walk_count(state), text_rec_table_used(state));
    EXPECT_TRUE(walk_covers(state));
    EXPECT_EQ(text_rec_iter_first(state).v, text_rec_leftmost(state).v);
    TextRecId last = text_rec_iter_first(state);
    TextRecId next = text_rec_iter_next(state, last);
    while (!text_rec_is_none(next)) {
        last = next;
        next = text_rec_iter_next(state, last);
    }
    EXPECT_EQ(last.v, text_rec_rightmost(state).v);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, IncrementalCompactMovesOneLiveRecordLeft) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 8);
    TextRecId b = text_rec_alloc(state, 8);
    TextRecId c = text_rec_alloc(state, 8);
    ASSERT_EQ(text_rec_write(state, a, 0, "AAAAAAAA", 8), 8u);
    ASSERT_EQ(text_rec_write(state, b, 0, "BBBBBBBB", 8), 8u);
    ASSERT_EQ(text_rec_write(state, c, 0, "CCCCCCCC", 8), 8u);
    ASSERT_TRUE(text_rec_free(state, b));
    EXPECT_EQ(text_rec_off(state, c), 16u);
    ASSERT_TRUE(text_rec_compact_step(state));
    EXPECT_EQ(text_rec_off(state, a), 0u);
    EXPECT_EQ(text_rec_off(state, c), 8u);
    char out[8];
    ASSERT_EQ(text_rec_read(state, c, 0, out, 8), 8u);
    EXPECT_EQ(memcmp(out, "CCCCCCCC", 8), 0);
    EXPECT_EQ(text_rec_refcount(state, text_rec_rightmost(state)), 0u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, FullCompactPacksLiveRecordsAndWild) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 8);
    TextRecId b = text_rec_alloc(state, 8);
    TextRecId c = text_rec_alloc(state, 8);
    TextRecId d = text_rec_alloc(state, 8);
    ASSERT_EQ(text_rec_write(state, a, 0, "AAAAAAAA", 8), 8u);
    ASSERT_EQ(text_rec_write(state, b, 0, "BBBBBBBB", 8), 8u);
    ASSERT_EQ(text_rec_write(state, c, 0, "CCCCCCCC", 8), 8u);
    ASSERT_EQ(text_rec_write(state, d, 0, "DDDDDDDD", 8), 8u);
    ASSERT_TRUE(text_rec_free(state, b));
    ASSERT_TRUE(text_rec_free(state, d));
    ASSERT_TRUE(text_rec_compact(state));
    EXPECT_EQ(text_rec_off(state, a), 0u);
    EXPECT_EQ(text_rec_off(state, c), 8u);
    EXPECT_EQ(text_rec_refcount(state, a), 1u);
    EXPECT_EQ(text_rec_refcount(state, c), 1u);
    TextRecId wild = text_rec_rightmost(state);
    EXPECT_EQ(text_rec_refcount(state, wild), 0u);
    EXPECT_EQ(text_rec_off(state, wild), 16u);
    EXPECT_EQ(text_rec_table_used(state), 3u);
    check_bytes(state, 16u, textdoc_doc_store_size(state) - 16u, 1u, 2u);
    char out_a[8];
    char out_c[8];
    ASSERT_EQ(text_rec_read(state, a, 0, out_a, 8), 8u);
    ASSERT_EQ(text_rec_read(state, c, 0, out_c, 8), 8u);
    EXPECT_EQ(memcmp(out_a, "AAAAAAAA", 8), 0);
    EXPECT_EQ(memcmp(out_c, "CCCCCCCC", 8), 0);
    EXPECT_FALSE(text_rec_compact_step(state));
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, CompactPreservesLiveBytesAcrossHoles) {
    ArcState* state = fresh();
    TextRecId recs[6];
    const char* payload[6] = {"00000000", "11111111", "22222222", "33333333", "44444444", "55555555"};
    for (U32 i = 0; i < 6; i++) {
        recs[i] = text_rec_alloc(state, 8);
        ASSERT_EQ(text_rec_write(state, recs[i], 0, payload[i], 8), 8u);
    }
    ASSERT_TRUE(text_rec_free(state, recs[1]));
    ASSERT_TRUE(text_rec_free(state, recs[3]));
    ASSERT_TRUE(text_rec_free(state, recs[4]));
    ASSERT_TRUE(text_rec_compact(state));
    EXPECT_EQ(text_rec_off(state, recs[0]), 0u);
    EXPECT_EQ(text_rec_off(state, recs[2]), 8u);
    EXPECT_EQ(text_rec_off(state, recs[5]), 16u);
    char out[8];
    ASSERT_EQ(text_rec_read(state, recs[0], 0, out, 8), 8u);
    EXPECT_EQ(memcmp(out, payload[0], 8), 0);
    ASSERT_EQ(text_rec_read(state, recs[2], 0, out, 8), 8u);
    EXPECT_EQ(memcmp(out, payload[2], 8), 0);
    ASSERT_EQ(text_rec_read(state, recs[5], 0, out, 8), 8u);
    EXPECT_EQ(memcmp(out, payload[5], 8), 0);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, AllocAfterCompactUsesWildAtPackedEnd) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 16);
    TextRecId b = text_rec_alloc(state, 16);
    ASSERT_TRUE(text_rec_free(state, a));
    ASSERT_TRUE(text_rec_compact(state));
    EXPECT_EQ(text_rec_off(state, b), 0u);
    TextRecId c = text_rec_alloc(state, 16);
    ASSERT_FALSE(text_rec_is_none(c));
    EXPECT_EQ(text_rec_off(state, c), 16u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, SequentialInsertsKeepAvlBalanced) {
    ArcState* state = fresh();
    TextRecId ids[32];
    for (U32 i = 0; i < 32; i++) {
        ids[i] = text_rec_alloc(state, 8);
        ASSERT_FALSE(text_rec_is_none(ids[i]));
        check_table(state);
    }
    EXPECT_EQ(walk_count(state), 33u);
    EXPECT_TRUE(walk_covers(state));
    for (U32 i = 0; i < 32; i++) EXPECT_EQ(text_rec_off(state, ids[i]), (U64)i * 8u);
    arc_state_destroy(state);
}

TEST(TextRec, DeletesRebalanceAndKeepInvariants) {
    ArcState* state = fresh();
    TextRecId ids[24];
    for (U32 i = 0; i < 24; i++) ids[i] = text_rec_alloc(state, 8);
    for (U32 i = 0; i < 24; i += 2u) ASSERT_TRUE(text_rec_free(state, ids[i]));
    check_table(state);
    EXPECT_TRUE(walk_covers(state));
    ASSERT_TRUE(text_rec_compact(state));
    check_table(state);
    EXPECT_TRUE(walk_covers(state));
    for (U32 i = 1; i < 24; i += 2u) {
        EXPECT_EQ(text_rec_refcount(state, ids[i]), 1u);
        EXPECT_EQ(text_rec_off(state, ids[i]), (U64)(i / 2u) * 8u);
    }
    arc_state_destroy(state);
}

TEST(TextRec, MixedAllocFreeCompactKeepsAvlInvariants) {
    ArcState* state = fresh();
    TextRecId ids[16];
    for (U32 i = 0; i < 16; i++) ids[i] = text_rec_alloc(state, 12);
    for (U32 i = 0; i < 16; i += 3u) ASSERT_TRUE(text_rec_free(state, ids[i]));
    check_table(state);
    U32 steps = 0;
    while (text_rec_compact_step(state)) {
        steps += 1u;
        check_table(state);
        EXPECT_TRUE(walk_covers(state));
        ASSERT_LT(steps, 64u);
    }
    EXPECT_GT(steps, 0u);
    TextRecId extra = text_rec_alloc(state, 12);
    ASSERT_FALSE(text_rec_is_none(extra));
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, AllocGrowsStoreWhenWildIsTooSmall) {
    ArcState* state = fresh();
    U64 size = textdoc_doc_store_size(state);
    TextRecId wild = text_rec_rightmost(state);
    TextRecId a = text_rec_alloc(state, size);
    ASSERT_FALSE(text_rec_is_none(a));
    EXPECT_EQ(text_rec_table_used(state), 2u);
    EXPECT_GT(textdoc_doc_store_size(state), size);
    EXPECT_EQ(text_rec_rightmost(state).v, wild.v);
    EXPECT_EQ(text_rec_rightmost(state).gen, wild.gen);
    EXPECT_GT(text_rec_size(state, wild), 0u);
    TextRecId b = text_rec_alloc(state, 64);
    ASSERT_FALSE(text_rec_is_none(b));
    EXPECT_EQ(text_rec_off(state, b), size);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, CheckInvariantsAcceptsHealthyTree) {
    ArcState* state = fresh();
    ASSERT_FALSE(text_rec_is_none(text_rec_alloc(state, 32)));
    ASSERT_FALSE(text_rec_is_none(text_rec_alloc(state, 48)));
    char err[80];
    err[0] = 0;
    EXPECT_TRUE(text_rec_check_invariants(state, err, 80)) << err;
    EXPECT_STREQ(err, "");
    arc_state_destroy(state);
}

TEST(TextRec, AllocRejectsSizeThatOverflowsStore) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 4096);
    ASSERT_FALSE(text_rec_is_none(a));
    TextRecId b = text_rec_alloc(state, ~0ull - textdoc_doc_store_size(state) + 1u);
    EXPECT_TRUE(text_rec_is_none(b));
    EXPECT_EQ(text_rec_off(state, a), 0u);
    EXPECT_EQ(text_rec_size(state, a), 4096u);
    EXPECT_GT(text_rec_size(state, text_rec_rightmost(state)), 0u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, AllocRejectsWrappedNeedWhenWildRemains) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 100);
    ASSERT_FALSE(text_rec_is_none(a));
    TextRecId b = text_rec_alloc(state, ~0ull - 100u);
    EXPECT_TRUE(text_rec_is_none(b));
    EXPECT_EQ(text_rec_off(state, a), 0u);
    EXPECT_EQ(text_rec_size(state, a), 100u);
    EXPECT_EQ(text_rec_size(state, text_rec_rightmost(state)), 3996u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, AllocRejectsHugeSizeWithoutHanging) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 1ull << 63);
    EXPECT_TRUE(text_rec_is_none(a));
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, AllocGrowsByDeclaredExtent) {
    ArcState* state = arc_state_create_cap(4096);
    ASSERT_NE(state, nullptr);
    TextRecId live = text_rec_alloc(state, 4096);
    ASSERT_FALSE(text_rec_is_none(live));
    EXPECT_EQ(textdoc_doc_store_size(state), 8192u);
    EXPECT_EQ(text_rec_refcount(state, text_rec_rightmost(state)), 0u);
    EXPECT_EQ(text_rec_size(state, text_rec_rightmost(state)), 4096u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, AllocGrowAddsAnotherExtentPastTheFirst) {
    ArcState* state = arc_state_create();
    ASSERT_NE(state, nullptr);
    U64 extent = 64ull * 1024ull * 1024ull;
    ASSERT_TRUE(textdoc_doc_store_truncate(state, extent));
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u + extent);
    TextRecId fill = text_rec_alloc(state, textdoc_doc_store_size(state) - 8u);
    ASSERT_FALSE(text_rec_is_none(fill));
    TextRecId grown = text_rec_alloc(state, 16);
    ASSERT_FALSE(text_rec_is_none(grown));
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u + extent + extent);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, GrowExtendsWildBlockIdentity) {
    ArcState* state = fresh();
    TextRecId wild = text_rec_rightmost(state);
    U64 extent = state->text.extent;
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 8192));
    EXPECT_EQ(text_rec_rightmost(state).v, wild.v);
    EXPECT_EQ(text_rec_rightmost(state).gen, wild.gen);
    EXPECT_EQ(text_rec_size(state, wild), 4096u + extent);
    EXPECT_EQ(text_rec_refcount(state, wild), 0u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, AllocHugeSizeFailsAndKeepsStore) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 1ull << 40);
    EXPECT_TRUE(text_rec_is_none(a));
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u);
    EXPECT_EQ(text_rec_size(state, text_rec_rightmost(state)), 4096u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, AllocReusesExactFreeHole) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 50);
    TextRecId b = text_rec_alloc(state, 50);
    ASSERT_TRUE(text_rec_free(state, a));
    TextRecId c = text_rec_alloc(state, 50);
    ASSERT_FALSE(text_rec_is_none(c));
    EXPECT_EQ(text_rec_off(state, c), 0u);
    EXPECT_EQ(text_rec_refcount(state, c), 1u);
    EXPECT_EQ(text_rec_off(state, b), 50u);
    EXPECT_EQ(text_rec_off(state, text_rec_rightmost(state)), 100u);
    check_bytes(state, 100u, 3996u, 1u, 2u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, AllocSmallerSizeLandsInFreedMiddleHole) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 40);
    TextRecId b = text_rec_alloc(state, 40);
    TextRecId c = text_rec_alloc(state, 40);
    ASSERT_TRUE(text_rec_free(state, b));
    TextRecId d = text_rec_alloc(state, 16);
    ASSERT_FALSE(text_rec_is_none(d));
    EXPECT_EQ(text_rec_off(state, d), 40u);
    EXPECT_EQ(text_rec_size(state, d), 16u);
    EXPECT_EQ(text_rec_off(state, a), 0u);
    EXPECT_EQ(text_rec_off(state, c), 80u);
    EXPECT_EQ(text_rec_refcount(state, b), 0u);
    EXPECT_EQ(text_rec_off(state, b), 56u);
    EXPECT_EQ(text_rec_size(state, b), 24u);
    check_table(state);
    arc_state_destroy(state);
}
