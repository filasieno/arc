#include "segment_pool.hpp"
#include "segment_pool_store.hpp"
#include "segment_record.hpp"
#include "segment_record_store.hpp"
#include "line_node.hpp"
#include "text_node_hdl_pool.hpp"
#include "piecetable3/text_document_system.hpp"
#include "text_document_system_store.hpp"

#include <gtest/gtest.h>

using namespace piecetable3;

static void check_sys(TextDocumentSystem* sys) {
    char err[80];
    err[0] = 0;
    EXPECT_TRUE(segment_check(sys, err, 80)) << err;
    err[0] = 0;
    EXPECT_TRUE(text_node_hdl_pool_check(sys, err, 80)) << err;
}

TEST(SegmentPool, CreateStartsWithOneUsedSegment) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    EXPECT_EQ(segment_count(&sys), 1u);
    EXPECT_EQ(segment_used_count(&sys), 1u);
    EXPECT_EQ(segment_free_count(&sys), 0u);
    EXPECT_EQ(segment_current(&sys).v, 1u);
    EXPECT_EQ(segment_first(&sys).v, 1u);
    char err[80];
    EXPECT_TRUE(segment_check(&sys, err, 80)) << err;
    text_document_system_shutdown(&sys);
}

TEST(SegmentPool, NodeAllocSplitsWildAndLeavesBodyOffset) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolLf)};
    LineVecId id = line_vec_leaf_create(&sys, 2, links, 2);
    ASSERT_NE(id.v, 0u);
    TextNodeHdl hdl = segment_record_hdl(&sys, id.v);
    EXPECT_EQ(text_node_hdl_segment(sys.hdls, hdl).v, 1u);
    EXPECT_EQ(text_node_hdl_offset(sys.hdls, hdl), 68u);
    check_sys(&sys);
    text_document_system_shutdown(&sys);
}

TEST(SegmentPool, FullTailOpensNextTwoMiBSegment) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[16];
    for (U32 i = 0; i < 16u; i++) links[i] = line_link_empty(LineEolLf);
    U32 guard = 0;
    while (segment_count(&sys) < 2u && guard < 20000u) {
        LineVecId id = line_vec_leaf_create(&sys, 16, links, 16);
        ASSERT_NE(id.v, 0u);
        guard += 1u;
    }
    EXPECT_EQ(segment_count(&sys), 2u);
    EXPECT_EQ(segment_current(&sys).v, 2u);
    check_sys(&sys);
    text_document_system_shutdown(&sys);
}

TEST(SegmentPool, ReleaseMovesSegmentToFreeList) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[16];
    for (U32 i = 0; i < 16u; i++) links[i] = line_link_empty(LineEolLf);
    U32 guard = 0;
    while (segment_count(&sys) < 2u && guard < 20000u) {
        LineVecId id = line_vec_leaf_create(&sys, 16, links, 16);
        ASSERT_NE(id.v, 0u);
        guard += 1u;
    }
    SegmentId first{};
    first.v = 1;
    ASSERT_TRUE(segment_free(&sys, first));
    EXPECT_EQ(segment_free_count(&sys), 1u);
    EXPECT_EQ(segment_used_count(&sys), 1u);
    char err[80];
    EXPECT_TRUE(segment_check(&sys, err, 80)) << err;
    EXPECT_DEATH(text_document_system_shutdown(&sys), "TEXTDOC_DEBUG_SLOW");
}

TEST(TextNodeHdlPool, CreateKeepsSlotZeroFree) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    EXPECT_EQ(text_node_hdl_pool_live_count(sys.hdls), 0u);
    EXPECT_TRUE(text_node_hdl_is_none(text_node_hdl_from_slot(sys.hdls, 0)));
    check_sys(&sys);
    text_document_system_shutdown(&sys);
}

TEST(TextNodeHdlPool, CreateNodeStoresBodyOffset) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    SliceLink slice{};
    slice.rec.v = 1;
    slice.rec.gen = 1;
    slice.off = 0;
    slice.size = 1;
    LineRopeId id = line_rope_leaf_create(&sys, 1, &slice, 1);
    ASSERT_NE(id.v, 0u);
    TextNodeHdl hdl = segment_record_hdl(&sys, id.v);
    EXPECT_EQ(text_node_hdl_segment(sys.hdls, hdl).v, 1u);
    EXPECT_EQ(text_node_hdl_offset(sys.hdls, hdl), 68u);
    EXPECT_EQ(text_node_hdl_bytes(&sys, hdl), kLineRopeLeafBody1 + 8u);
    EXPECT_EQ(text_node_hdl_kind(&sys, hdl), SegmentRecordLineRopeLeaf1);
    EXPECT_EQ(text_node_hdl_color(sys.hdls, hdl), TextNodeWhite);
    check_sys(&sys);
    text_document_system_shutdown(&sys);
}

TEST(TextNodeHdlPool, FreeSetsFreeBitAndRejectsStaleHandle) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId id = line_vec_leaf_create(&sys, 2, links, 2);
    TextNodeHdl hdl = segment_record_hdl(&sys, id.v);
    ASSERT_TRUE(line_vec_leaf_delete(&sys, id));
    EXPECT_FALSE(text_node_hdl_live(sys.hdls, hdl));
    char err[80];
    EXPECT_TRUE(segment_check(&sys, err, 80)) << err;
    text_document_system_shutdown(&sys);
}

TEST(TextNodeHdlPool, MoveUpdatesSegmentOffsetAndKeepsHandle) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId id = line_vec_leaf_create(&sys, 2, links, 2);
    TextNodeHdl hdl = segment_record_hdl(&sys, id.v);
    SegmentId seg{};
    seg.v = 1;
    U32 off = text_node_hdl_offset(sys.hdls, hdl);
    ASSERT_TRUE(text_node_hdl_move(sys.hdls, hdl, seg, 144));
    EXPECT_EQ(text_node_hdl_offset(sys.hdls, hdl), 144u);
    EXPECT_EQ(hdl.v, id.v);
    ASSERT_TRUE(text_node_hdl_move(sys.hdls, hdl, seg, off));
    text_document_system_shutdown(&sys);
}

TEST(TextNodeHdlPool, HandleArenaGrowsByFourK) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    for (U32 i = 0; i < 400u; i++) {
        LineVecId id = line_vec_leaf_create(&sys, 2, links, 2);
        ASSERT_NE(id.v, 0u);
    }
    EXPECT_EQ(text_node_hdl_pool_live_count(sys.hdls), 400u);
    check_sys(&sys);
    text_document_system_shutdown(&sys);
}
