#include "piecetable3/text_rope.hpp"
#include "text_rec_store.hpp"
#include "text_rope_store.hpp"

#include <gtest/gtest.h>
#include <string.h>

using namespace piecetable3;

static void check_rope(TextSystem* sys, TextRopeId id) {
    char err[80];
    err[0] = 'x';
    EXPECT_TRUE(text_system_rope_check(sys, id, err, 80)) << err;
    EXPECT_STREQ(err, "");
}

static TextRopeId rope_from_leaves(TextSystem* sys, const char* text) {
    TextRopeId id = text_system_rope_create(sys);
    U32 n = (U32)strlen(text);
    for (U32 i = 0; i < n; i++) {
        EXPECT_TRUE(text_system_rope_insert_leaf(sys, id, i, text + i, 1));
    }
    return id;
}

TEST(TextSystem, InitCreatesEmptyRopeTablesAndPools) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    EXPECT_NE(sys.segs, nullptr);
    EXPECT_NE(sys.hdls, nullptr);
    EXPECT_EQ(sys.rope_table.slots, 1u);
    EXPECT_EQ(sys.size, 4096u);
    text_system_fini(&sys);
}

TEST(TextRope, CreateStartsEmpty) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = text_system_rope_create(&sys);
    ASSERT_FALSE(text_system_rope_is_none(id));
    EXPECT_EQ(text_system_rope_units(&sys, id), 0u);
    EXPECT_EQ(text_system_rope_leaves(&sys, id), 0u);
    EXPECT_TRUE(text_node_hdl_is_none(text_system_rope_root(&sys, id)));
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeInsert, EmptyRootBecomesOneLeaf) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = text_system_rope_create(&sys);
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 0, "A", 1));
    EXPECT_EQ(text_system_rope_leaves(&sys, id), 1u);
    EXPECT_EQ(text_rope_kind(&sys, text_system_rope_root(&sys, id)), TextNodeInline);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeInsert, LeafRootGrowsToNode2) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "A");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 1, "B", 1));
    EXPECT_EQ(text_rope_kind(&sys, text_system_rope_root(&sys, id)), TextNode2);
    EXPECT_EQ(text_system_rope_leaves(&sys, id), 2u);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeInsert, Node2AbsorbsThirdChild) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "AB");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 2, "C", 1));
    EXPECT_EQ(text_rope_kind(&sys, text_system_rope_root(&sys, id)), TextNode3);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeInsert, Node3SplitsAndRootGrows) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABC");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 3, "D", 1));
    EXPECT_EQ(text_rope_kind(&sys, text_system_rope_root(&sys, id)), TextNode2);
    EXPECT_EQ(text_system_rope_height(&sys, id), 2u);
    EXPECT_EQ(text_system_rope_leaves(&sys, id), 4u);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeInsert, SplitInsertsAtLeftmostOfFour) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "BCD");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 3, "E", 1));
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 0, "A", 1));
    char buf[8];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 5), 5u);
    EXPECT_EQ(memcmp(buf, "ABCDE", 5), 0);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeInsert, SplitInsertsAtSecondOfFour) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ACD");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 3, "E", 1));
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 1, "B", 1));
    char buf[8];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 5), 5u);
    EXPECT_EQ(memcmp(buf, "ABCDE", 5), 0);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeInsert, SplitInsertsAtThirdOfFour) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABD");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 3, "E", 1));
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 2, "C", 1));
    char buf[8];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 5), 5u);
    EXPECT_EQ(memcmp(buf, "ABCDE", 5), 0);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeInsert, SplitInsertsAtRightmostOfFour) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABC");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 3, "D", 1));
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 4, "E", 1));
    char buf[8];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 5), 5u);
    EXPECT_EQ(memcmp(buf, "ABCDE", 5), 0);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeInsert, SplitAbsorbedByNode2ParentLeft) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEF");
    ASSERT_EQ(text_system_rope_leaves(&sys, id), 6u);
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 0, "Z", 1));
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeInsert, SplitAbsorbedByNode2ParentRight) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEF");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 6, "Z", 1));
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeInsert, SplitPropagatesThroughNode3Parent) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEFGHI");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 9, "J", 1));
    EXPECT_GE(text_system_rope_height(&sys, id), 2u);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeInsert, SequentialLeavesKeepInvariants) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = text_system_rope_create(&sys);
    for (U32 i = 0; i < 20u; i++) {
        char c = (char)('a' + (i % 26u));
        ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, i, &c, 1));
        check_rope(&sys, id);
    }
    EXPECT_EQ(text_system_rope_units(&sys, id), 20u);
    text_system_fini(&sys);
}

TEST(TextRopeDelete, Node3LosesLeftChild) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABC");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 0));
    EXPECT_EQ(text_rope_kind(&sys, text_system_rope_root(&sys, id)), TextNode2);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeDelete, Node3LosesMiddleChild) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABC");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 1));
    EXPECT_EQ(text_rope_kind(&sys, text_system_rope_root(&sys, id)), TextNode2);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeDelete, Node3LosesRightChild) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABC");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 2));
    EXPECT_EQ(text_rope_kind(&sys, text_system_rope_root(&sys, id)), TextNode2);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeDelete, BorrowFromLeftSiblingNode3) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDE");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 4));
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeDelete, BorrowFromRightSiblingNode3) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDE");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 0));
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeDelete, BorrowWhenParentIsNode2) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDE");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 3));
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeDelete, BorrowWhenParentIsNode3LeftChild) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEFG");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 0));
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeDelete, BorrowWhenParentIsNode3MiddleChild) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEFG");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 3));
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeDelete, BorrowWhenParentIsNode3RightChild) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEFG");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 6));
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeDelete, MergeWithLeftSiblingNode2) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCD");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 3));
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeDelete, MergeWithRightSiblingNode2) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCD");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 0));
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeDelete, MergeParentNode2Propagates) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCD");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 1));
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeDelete, MergeParentNode3BecomesNode2) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEF");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 5));
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeDelete, RootShrinksWhenOneChildRemains) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "AB");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 0));
    EXPECT_EQ(text_system_rope_leaves(&sys, id), 1u);
    EXPECT_EQ(text_rope_kind(&sys, text_system_rope_root(&sys, id)), TextNodeInline);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeDelete, LastLeafMakesEmptyRoot) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "A");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 0));
    EXPECT_EQ(text_system_rope_units(&sys, id), 0u);
    EXPECT_TRUE(text_node_hdl_is_none(text_system_rope_root(&sys, id)));
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeDelete, CascadeMergeShrinksHeight) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEFGHIJ");
    U32 height = text_system_rope_height(&sys, id);
    for (U32 i = 0; i < 8u; i++) {
        ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 0));
        check_rope(&sys, id);
    }
    EXPECT_LE(text_system_rope_height(&sys, id), height);
    text_system_fini(&sys);
}

TEST(TextRopeEdit, InsertBytesSplitsInlineLeaf) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = text_system_rope_from_bytes(&sys, "abcd", 4);
    ASSERT_TRUE(text_system_rope_insert(&sys, id, 2, "XY", 2));
    char buf[8];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 6), 6u);
    EXPECT_EQ(memcmp(buf, "abXYcd", 6), 0);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeEdit, DeleteSpanCrossesLeavesAndInternalNodes) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEFGHIJ");
    ASSERT_GE(text_system_rope_height(&sys, id), 2u);
    ASSERT_TRUE(text_system_rope_delete(&sys, id, 2, 6));
    char buf[8];
    ASSERT_EQ(text_system_rope_units(&sys, id), 4u);
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 4), 4u);
    EXPECT_EQ(memcmp(buf, "ABIJ", 4), 0);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeEdit, DeleteSpanDropsFullyCoveredInternalChild) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEFGHIJKL");
    ASSERT_TRUE(text_system_rope_delete(&sys, id, 1, 10));
    char buf[4];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 2), 2u);
    EXPECT_EQ(memcmp(buf, "AL", 2), 0);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeEdit, DeleteWholeRopeLeavesEmptyRoot) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEFGH");
    ASSERT_TRUE(text_system_rope_delete(&sys, id, 0, 8));
    EXPECT_EQ(text_system_rope_units(&sys, id), 0u);
    EXPECT_TRUE(text_node_hdl_is_none(text_system_rope_root(&sys, id)));
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeEdit, DeleteBytesJoinsRemainders) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = text_system_rope_from_bytes(&sys, "abcdef", 6);
    ASSERT_TRUE(text_system_rope_delete(&sys, id, 2, 2));
    char buf[8];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 4), 4u);
    EXPECT_EQ(memcmp(buf, "abef", 4), 0);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopeSlice, FromSliceReadsRecordBytes) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRecId rec = text_system_rec_alloc(&sys, 8);
    ASSERT_EQ(text_system_rec_write(&sys, rec, 0, "ABCDEFGH", 8), 8u);
    TextRopeId id = text_system_rope_from_slice(&sys, rec, 2, 3);
    char buf[4];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 3), 3u);
    EXPECT_EQ(memcmp(buf, "CDE", 3), 0);
    check_rope(&sys, id);
    text_system_fini(&sys);
}

TEST(TextRopePersist, PublishKeepsOldRootReadable) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABC");
    ASSERT_TRUE(text_system_rope_set_persist(&sys, id));
    ASSERT_TRUE(text_system_rope_publish(&sys, id));
    TextNodeHdl old_root = text_system_rope_version_root(&sys, id, 1);
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 3, "D", 1));
    char old_buf[4];
    char new_buf[4];
    ASSERT_EQ(text_system_rope_version_read(&sys, id, 1, 0, old_buf, 3), 3u);
    EXPECT_EQ(memcmp(old_buf, "ABC", 3), 0);
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, new_buf, 4), 4u);
    EXPECT_EQ(memcmp(new_buf, "ABCD", 4), 0);
    EXPECT_EQ(text_system_rope_version_units(&sys, id, 1), 3u);
    EXPECT_NE(old_root.v, text_system_rope_root(&sys, id).v);
    check_rope(&sys, id);
    EXPECT_TRUE(text_rope_check_root(&sys, old_root, 3, nullptr, 0));
    text_system_fini(&sys);
}

TEST(TextRopePersist, SecondPublishKeepsBothOldVersions) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "AB");
    ASSERT_TRUE(text_system_rope_publish(&sys, id));
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 2, "C", 1));
    ASSERT_TRUE(text_system_rope_publish(&sys, id));
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 0));
    char buf[4];
    ASSERT_EQ(text_system_rope_version_read(&sys, id, 1, 0, buf, 2), 2u);
    EXPECT_EQ(memcmp(buf, "AB", 2), 0);
    ASSERT_EQ(text_system_rope_version_read(&sys, id, 2, 0, buf, 3), 3u);
    EXPECT_EQ(memcmp(buf, "ABC", 3), 0);
    EXPECT_EQ(text_system_rope_versions(&sys, id), 2u);
    text_system_fini(&sys);
}

TEST(TextRopePersist, PathCopyDoesNotRewritePublishedNode) {
    TextSystem sys;
    ASSERT_TRUE(text_system_init(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCD");
    ASSERT_TRUE(text_system_rope_publish(&sys, id));
    TextNodeHdl published = text_system_rope_version_root(&sys, id, 1);
    U32 published_v = published.v;
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 1, "Z", 1));
    EXPECT_EQ(text_system_rope_version_root(&sys, id, 1).v, published_v);
    EXPECT_NE(text_system_rope_root(&sys, id).v, published_v);
    text_system_fini(&sys);
}
