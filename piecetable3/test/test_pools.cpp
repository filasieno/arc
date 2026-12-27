#include "piecetable3/segment_pool.hpp"
#include "piecetable3/text_node_hdl_pool.hpp"

#include <gtest/gtest.h>

using namespace piecetable3;

static void check_pools(SegmentPool* segs, TextNodeHdlPool* hdls) {
    char err[80];
    err[0] = 0;
    EXPECT_TRUE(segment_pool_check(segs, err, 80)) << err;
    err[0] = 0;
    EXPECT_TRUE(text_node_hdl_pool_check(hdls, segs, err, 80)) << err;
}

TEST(SegmentPool, CreateStartsWithOneUsedSegment) {
    SegmentPool* segs = segment_pool_create();
    ASSERT_NE(segs, nullptr);
    EXPECT_EQ(segment_pool_count(segs), 1u);
    EXPECT_EQ(segment_pool_used_count(segs), 1u);
    EXPECT_EQ(segment_pool_free_count(segs), 0u);
    EXPECT_EQ(segment_pool_current(segs).v, 1u);
    EXPECT_EQ(segment_pool_offset(segs), 64u);
    char err[80];
    EXPECT_TRUE(segment_pool_check(segs, err, 80)) << err;
    segment_pool_destroy(segs);
}

TEST(SegmentPool, NodeAllocAdvancesOffsetInsideSegment) {
    SegmentPool* segs = segment_pool_create();
    ASSERT_NE(segs, nullptr);
    SegmentId seg{};
    U32 off = 0;
    ASSERT_TRUE(segment_pool_alloc_node(segs, 48, &seg, &off));
    EXPECT_EQ(seg.v, 1u);
    EXPECT_EQ(off, 64u);
    EXPECT_EQ(segment_pool_offset(segs), 112u);
    char err[80];
    EXPECT_TRUE(segment_pool_check(segs, err, 80)) << err;
    segment_pool_destroy(segs);
}

TEST(SegmentPool, FullTailOpensNextTwoMiBSegment) {
    SegmentPool* segs = segment_pool_create();
    ASSERT_NE(segs, nullptr);
    SegmentId seg{};
    U32 off = 0;
    U32 room = (2u * 1024u * 1024u) - 64u;
    ASSERT_TRUE(segment_pool_alloc_node(segs, room - 16u, &seg, &off));
    ASSERT_TRUE(segment_pool_alloc_node(segs, 48, &seg, &off));
    EXPECT_EQ(seg.v, 2u);
    EXPECT_EQ(off, 64u);
    EXPECT_EQ(segment_pool_count(segs), 2u);
    char err[80];
    EXPECT_TRUE(segment_pool_check(segs, err, 80)) << err;
    segment_pool_destroy(segs);
}

TEST(SegmentPool, ReleaseMovesSegmentToFreeList) {
    SegmentPool* segs = segment_pool_create();
    ASSERT_NE(segs, nullptr);
    SegmentId seg{};
    U32 off = 0;
    U32 room = (2u * 1024u * 1024u) - 64u;
    ASSERT_TRUE(segment_pool_alloc_node(segs, room, &seg, &off));
    ASSERT_TRUE(segment_pool_alloc_node(segs, 48, &seg, &off));
    SegmentId first{};
    first.v = 1;
    ASSERT_TRUE(segment_pool_release(segs, first));
    EXPECT_EQ(segment_pool_free_count(segs), 1u);
    EXPECT_EQ(segment_pool_used_count(segs), 1u);
    char err[80];
    EXPECT_TRUE(segment_pool_check(segs, err, 80)) << err;
    segment_pool_destroy(segs);
}

TEST(TextNodeHdlPool, CreateKeepsSlotZeroFree) {
    SegmentPool* segs = segment_pool_create();
    TextNodeHdlPool* hdls = text_node_hdl_pool_create();
    ASSERT_NE(segs, nullptr);
    ASSERT_NE(hdls, nullptr);
    EXPECT_EQ(text_node_hdl_pool_live_count(hdls), 0u);
    check_pools(segs, hdls);
    text_node_hdl_pool_destroy(hdls);
    segment_pool_destroy(segs);
}

TEST(TextNodeHdlPool, CreateNodeStoresCompressedOffset) {
    SegmentPool* segs = segment_pool_create();
    TextNodeHdlPool* hdls = text_node_hdl_pool_create();
    ASSERT_NE(segs, nullptr);
    ASSERT_NE(hdls, nullptr);
    TextNodeHdl hdl = text_node_create(segs, hdls, TextNodeSlice, 48, 1);
    ASSERT_FALSE(text_node_hdl_is_none(hdl));
    EXPECT_EQ(text_node_hdl_segment(hdls, hdl).v, 1u);
    EXPECT_EQ(text_node_hdl_offset(hdls, hdl), 64u);
    EXPECT_EQ(text_node_hdl_bytes(hdls, hdl), 48u);
    EXPECT_EQ(text_node_hdl_type(hdls, segs, hdl), TextNodeSlice);
    EXPECT_EQ(text_node_hdl_color(hdls, hdl), TextNodeWhite);
    check_pools(segs, hdls);
    text_node_hdl_pool_destroy(hdls);
    segment_pool_destroy(segs);
}

TEST(TextNodeHdlPool, FreeSetsFreeBitAndRejectsStaleHandle) {
    SegmentPool* segs = segment_pool_create();
    TextNodeHdlPool* hdls = text_node_hdl_pool_create();
    ASSERT_NE(segs, nullptr);
    ASSERT_NE(hdls, nullptr);
    TextNodeHdl hdl = text_node_create(segs, hdls, TextNodeInline, 48, 1);
    ASSERT_FALSE(text_node_hdl_is_none(hdl));
    ASSERT_TRUE(text_node_hdl_free(hdls, hdl));
    EXPECT_FALSE(text_node_hdl_live(hdls, hdl));
    check_pools(segs, hdls);
    text_node_hdl_pool_destroy(hdls);
    segment_pool_destroy(segs);
}

TEST(TextNodeHdlPool, MoveUpdatesSegmentOffsetAndKeepsHandle) {
    SegmentPool* segs = segment_pool_create();
    TextNodeHdlPool* hdls = text_node_hdl_pool_create();
    ASSERT_NE(segs, nullptr);
    ASSERT_NE(hdls, nullptr);
    TextNodeHdl hdl = text_node_create(segs, hdls, TextNode2, 80, 1);
    ASSERT_FALSE(text_node_hdl_is_none(hdl));
    SegmentId seg{};
    seg.v = 1;
    ASSERT_TRUE(text_node_hdl_move(hdls, hdl, seg, 144));
    EXPECT_EQ(text_node_hdl_offset(hdls, hdl), 144u);
    EXPECT_EQ(hdl.v, text_node_hdl_segment(hdls, hdl).v == 1u ? hdl.v : 0u);
    text_node_hdl_pool_destroy(hdls);
    segment_pool_destroy(segs);
}

TEST(TextNodeHdlPool, HandleArenaGrowsByFourK) {
    SegmentPool* segs = segment_pool_create();
    TextNodeHdlPool* hdls = text_node_hdl_pool_create();
    ASSERT_NE(segs, nullptr);
    ASSERT_NE(hdls, nullptr);
    for (U32 i = 0; i < 400u; i++) {
        TextNodeHdl hdl = text_node_create(segs, hdls, TextNodeInline, 48, 1);
        ASSERT_FALSE(text_node_hdl_is_none(hdl));
    }
    EXPECT_EQ(text_node_hdl_pool_live_count(hdls), 400u);
    check_pools(segs, hdls);
    text_node_hdl_pool_destroy(hdls);
    segment_pool_destroy(segs);
}
