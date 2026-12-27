#include "piecetable3/state.hpp"
#include "piecetable3/text_rec.hpp"

#include <gtest/gtest.h>
#include <string.h>

using namespace piecetable3;

static ArcState* fresh() {
    ArcState* state = arc_state_create_cap(4096);
    EXPECT_NE(state, nullptr);
    return state;
}

static void check_table(ArcState* state) {
    char err[80];
    err[0] = 0;
    EXPECT_TRUE(text_rec_table_check(state, err, 80)) << err;
}

TEST(DocStore, CreateStartsWithOneUnusedCover) {
    ArcState* state = fresh();
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u);
    EXPECT_EQ(text_rec_table_used(state), 0u);
    EXPECT_EQ(text_rec_table_unused(state), 1u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, WriteThenReadRoundTrip) {
    ArcState* state = fresh();
    const char text[] = "piece-table-3";
    EXPECT_EQ(textdoc_doc_store_write(state, 16, text, (U32)strlen(text)), (U32)strlen(text));
    char out[32];
    memset(out, 0, sizeof(out));
    EXPECT_EQ(textdoc_doc_store_read(state, 16, out, (U32)strlen(text)), (U32)strlen(text));
    EXPECT_STREQ(out, text);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, TruncateGrowKeepsOldBytes) {
    ArcState* state = fresh();
    const char text[] = "keep-me";
    ASSERT_EQ(textdoc_doc_store_write(state, 0, text, (U32)strlen(text)), (U32)strlen(text));
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 9000));
    EXPECT_GE(textdoc_doc_store_size(state), 9000u);
    char out[16];
    memset(out, 0, sizeof(out));
    ASSERT_EQ(textdoc_doc_store_read(state, 0, out, (U32)strlen(text)), (U32)strlen(text));
    EXPECT_STREQ(out, text);
    EXPECT_EQ(text_rec_table_unused(state), 1u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, TruncateShrinkDropsUnusedTail) {
    ArcState* state = fresh();
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 9000));
    U64 grown = textdoc_doc_store_size(state);
    ASSERT_GT(grown, 4096u);
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 4096));
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, AllocSplitsUnusedCover) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 100);
    ASSERT_FALSE(text_rec_is_none(a));
    EXPECT_EQ(text_rec_off(a), 0u);
    EXPECT_EQ(text_rec_size(state, a), 100u);
    EXPECT_EQ(text_rec_refcount(state, a), 1u);
    EXPECT_EQ(text_rec_table_used(state), 1u);
    EXPECT_EQ(text_rec_table_unused(state), 1u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, SecondAllocKeepsFixedOffsets) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 64);
    TextRecId b = text_rec_alloc(state, 32);
    ASSERT_FALSE(text_rec_is_none(a));
    ASSERT_FALSE(text_rec_is_none(b));
    EXPECT_EQ(text_rec_off(a), 0u);
    EXPECT_EQ(text_rec_off(b), 64u);
    EXPECT_EQ(text_rec_off(a), 0u);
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

TEST(TextRec, ReleaseMergesAdjacentUnused) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 40);
    TextRecId b = text_rec_alloc(state, 40);
    ASSERT_FALSE(text_rec_is_none(a));
    ASSERT_FALSE(text_rec_is_none(b));
    ASSERT_TRUE(text_rec_release(state, a));
    EXPECT_EQ(text_rec_table_used(state), 1u);
    EXPECT_EQ(text_rec_table_unused(state), 2u);
    ASSERT_TRUE(text_rec_release(state, b));
    EXPECT_EQ(text_rec_table_used(state), 0u);
    EXPECT_EQ(text_rec_table_unused(state), 1u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, RetainKeepsRecordUntilLastRelease) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 16);
    ASSERT_TRUE(text_rec_retain(state, a));
    EXPECT_EQ(text_rec_refcount(state, a), 2u);
    ASSERT_TRUE(text_rec_release(state, a));
    EXPECT_EQ(text_rec_refcount(state, a), 1u);
    EXPECT_EQ(text_rec_table_used(state), 1u);
    ASSERT_TRUE(text_rec_release(state, a));
    EXPECT_EQ(text_rec_table_used(state), 0u);
    EXPECT_EQ(text_rec_table_unused(state), 1u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, AllocGrowsStoreWhenCoverIsFull) {
    ArcState* state = fresh();
    U64 size = textdoc_doc_store_size(state);
    TextRecId a = text_rec_alloc(state, size);
    ASSERT_FALSE(text_rec_is_none(a));
    EXPECT_EQ(text_rec_table_unused(state), 0u);
    TextRecId b = text_rec_alloc(state, 64);
    ASSERT_FALSE(text_rec_is_none(b));
    EXPECT_GT(textdoc_doc_store_size(state), size);
    EXPECT_EQ(text_rec_off(b), size);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, TruncateShrinkFailsWhenUsedTailRemains) {
    ArcState* state = fresh();
    U64 size = textdoc_doc_store_size(state);
    TextRecId a = text_rec_alloc(state, size);
    ASSERT_FALSE(text_rec_is_none(a));
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 9000));
    TextRecId b = text_rec_alloc(state, 64);
    ASSERT_FALSE(text_rec_is_none(b));
    EXPECT_EQ(text_rec_off(b), size);
    EXPECT_FALSE(textdoc_doc_store_truncate(state, size));
    EXPECT_GT(textdoc_doc_store_size(state), size);
    check_table(state);
    arc_state_destroy(state);
}

TEST(DocStore, TruncateGrowAddsUnusedTailAfterFullAlloc) {
    ArcState* state = fresh();
    U64 size = textdoc_doc_store_size(state);
    TextRecId a = text_rec_alloc(state, size);
    ASSERT_FALSE(text_rec_is_none(a));
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 9000));
    EXPECT_GT(textdoc_doc_store_size(state), size);
    EXPECT_EQ(text_rec_table_used(state), 1u);
    EXPECT_EQ(text_rec_table_unused(state), 1u);
    ASSERT_TRUE(textdoc_doc_store_truncate(state, size));
    EXPECT_EQ(textdoc_doc_store_size(state), size);
    EXPECT_EQ(text_rec_table_unused(state), 0u);
    check_table(state);
    arc_state_destroy(state);
}

TEST(TextRec, CoalescedSpanCanBeAllocatedAgain) {
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 50);
    TextRecId b = text_rec_alloc(state, 50);
    ASSERT_TRUE(text_rec_release(state, a));
    ASSERT_TRUE(text_rec_release(state, b));
    TextRecId c = text_rec_alloc(state, 100);
    ASSERT_FALSE(text_rec_is_none(c));
    EXPECT_EQ(text_rec_off(c), 0u);
    EXPECT_EQ(text_rec_size(state, c), 100u);
    check_table(state);
    arc_state_destroy(state);
}
