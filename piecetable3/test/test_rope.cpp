#include "text_rope.hpp"
#include "text_rec_store.hpp"
#include "text_rope_store.hpp"
#include "segment_record.hpp"

#include <gtest/gtest.h>
#include <string.h>

using namespace piecetable3;

static void check_rope(TextDocumentSystem* sys, TextRopeId id) {
    char err[80];
    err[0] = 'x';
    EXPECT_TRUE(text_system_rope_check(sys, id, err, 80)) << err;
    EXPECT_STREQ(err, "");
}

static TextRecId rope_rec(TextDocumentSystem* sys, const char* text, U32 len) {
    return text_system_rope_build_rec(sys, text, len);
}

static TextRopeId rope_from_leaves(TextDocumentSystem* sys, const char* text) {
    TextRopeId id = text_system_rope_create(sys);
    U32 n = (U32)strlen(text);
    for (U32 i = 0; i < n; i++) {
        TextRecId rec = rope_rec(sys, text + i, 1);
        EXPECT_FALSE(text_rec_is_none(rec));
        EXPECT_TRUE(text_system_rope_insert_leaf(sys, id, i, rec, 0, 1));
    }
    return id;
}

TEST(TextDocumentSystem, InitCreatesEmptyRopeTablesAndPools) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    EXPECT_NE(sys.segs, nullptr);
    EXPECT_NE(sys.hdls, nullptr);
    EXPECT_EQ(sys.rope_table.slots, 1u);
    EXPECT_EQ(sys.size, 4096u);
    text_document_system_shutdown(&sys);
}

TEST(TextRope, CreateStartsEmpty) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = text_system_rope_create(&sys);
    ASSERT_FALSE(text_system_rope_is_none(id));
    EXPECT_EQ(text_system_rope_units(&sys, id), 0u);
    EXPECT_EQ(text_system_rope_leaves(&sys, id), 0u);
    EXPECT_TRUE(text_node_hdl_is_none(text_system_rope_root(&sys, id)));
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeInsert, EmptyRootBecomesOneLeaf) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = text_system_rope_create(&sys);
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 0, rope_rec(&sys, "A", 1), 0, 1));
    EXPECT_EQ(text_system_rope_leaves(&sys, id), 1u);
    EXPECT_EQ(text_rope_kind(&sys, text_system_rope_root(&sys, id)), SegmentRecordLineRopeLeaf1);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeInsert, LeafRootGrowsToNode2) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "A");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 1, rope_rec(&sys, "B", 1), 0, 1));
    EXPECT_EQ(text_rope_kind(&sys, text_system_rope_root(&sys, id)), SegmentRecordLineRopeInner2);
    EXPECT_EQ(text_system_rope_leaves(&sys, id), 2u);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeInsert, Node2AbsorbsThirdChild) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "AB");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 2, rope_rec(&sys, "C", 1), 0, 1));
    EXPECT_EQ(text_rope_kind(&sys, text_system_rope_root(&sys, id)), SegmentRecordLineRopeInner3);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeInsert, Node3SplitsAndRootGrows) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABC");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 3, rope_rec(&sys, "D", 1), 0, 1));
    EXPECT_EQ(text_rope_kind(&sys, text_system_rope_root(&sys, id)), SegmentRecordLineRopeInner2);
    EXPECT_EQ(text_system_rope_height(&sys, id), 2u);
    EXPECT_EQ(text_system_rope_leaves(&sys, id), 4u);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeInsert, SplitInsertsAtLeftmostOfFour) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "BCD");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 3, rope_rec(&sys, "E", 1), 0, 1));
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 0, rope_rec(&sys, "A", 1), 0, 1));
    char buf[8];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 5), 5u);
    EXPECT_EQ(memcmp(buf, "ABCDE", 5), 0);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeInsert, SplitInsertsAtSecondOfFour) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ACD");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 3, rope_rec(&sys, "E", 1), 0, 1));
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 1, rope_rec(&sys, "B", 1), 0, 1));
    char buf[8];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 5), 5u);
    EXPECT_EQ(memcmp(buf, "ABCDE", 5), 0);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeInsert, SplitInsertsAtThirdOfFour) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABD");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 3, rope_rec(&sys, "E", 1), 0, 1));
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 2, rope_rec(&sys, "C", 1), 0, 1));
    char buf[8];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 5), 5u);
    EXPECT_EQ(memcmp(buf, "ABCDE", 5), 0);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeInsert, SplitInsertsAtRightmostOfFour) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABC");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 3, rope_rec(&sys, "D", 1), 0, 1));
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 4, rope_rec(&sys, "E", 1), 0, 1));
    char buf[8];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 5), 5u);
    EXPECT_EQ(memcmp(buf, "ABCDE", 5), 0);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeInsert, SplitAbsorbedByNode2ParentLeft) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEF");
    ASSERT_EQ(text_system_rope_leaves(&sys, id), 6u);
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 0, rope_rec(&sys, "Z", 1), 0, 1));
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeInsert, SplitAbsorbedByNode2ParentRight) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEF");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 6, rope_rec(&sys, "Z", 1), 0, 1));
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeInsert, SplitPropagatesThroughNode3Parent) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEFGHI");
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 9, rope_rec(&sys, "J", 1), 0, 1));
    EXPECT_GE(text_system_rope_height(&sys, id), 2u);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeInsert, SequentialLeavesKeepInvariants) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = text_system_rope_create(&sys);
    for (U32 i = 0; i < 20u; i++) {
        char c = (char)('a' + (i % 26u));
        ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, i, rope_rec(&sys, &c, 1), 0, 1));
        check_rope(&sys, id);
    }
    EXPECT_EQ(text_system_rope_units(&sys, id), 20u);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeDelete, Node3LosesLeftChild) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABC");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 0));
    EXPECT_EQ(text_rope_kind(&sys, text_system_rope_root(&sys, id)), SegmentRecordLineRopeInner2);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeDelete, Node3LosesMiddleChild) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABC");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 1));
    EXPECT_EQ(text_rope_kind(&sys, text_system_rope_root(&sys, id)), SegmentRecordLineRopeInner2);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeDelete, Node3LosesRightChild) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABC");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 2));
    EXPECT_EQ(text_rope_kind(&sys, text_system_rope_root(&sys, id)), SegmentRecordLineRopeInner2);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeDelete, BorrowFromLeftSiblingNode3) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDE");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 4));
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeDelete, BorrowFromRightSiblingNode3) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDE");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 0));
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeDelete, BorrowWhenParentIsNode2) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDE");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 3));
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeDelete, BorrowWhenParentIsNode3LeftChild) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEFG");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 0));
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeDelete, BorrowWhenParentIsNode3MiddleChild) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEFG");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 3));
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeDelete, BorrowWhenParentIsNode3RightChild) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEFG");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 6));
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeDelete, MergeWithLeftSiblingNode2) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCD");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 3));
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeDelete, MergeWithRightSiblingNode2) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCD");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 0));
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeDelete, MergeParentNode2Propagates) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCD");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 1));
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeDelete, MergeParentNode3BecomesNode2) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEF");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 5));
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeDelete, RootShrinksWhenOneChildRemains) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "AB");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 0));
    EXPECT_EQ(text_system_rope_leaves(&sys, id), 1u);
    EXPECT_EQ(text_rope_kind(&sys, text_system_rope_root(&sys, id)), SegmentRecordLineRopeLeaf1);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeDelete, LastLeafMakesEmptyRoot) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "A");
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 0));
    EXPECT_EQ(text_system_rope_units(&sys, id), 0u);
    EXPECT_TRUE(text_node_hdl_is_none(text_system_rope_root(&sys, id)));
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeDelete, CascadeMergeShrinksHeight) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEFGHIJ");
    U32 height = text_system_rope_height(&sys, id);
    for (U32 i = 0; i < 8u; i++) {
        ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 0));
        check_rope(&sys, id);
    }
    EXPECT_LE(text_system_rope_height(&sys, id), height);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeEdit, InsertSplitsLeafIntoLeftInsertAndRightSlices) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = text_system_rope_from_rec(&sys, rope_rec(&sys, "abcd", 4));
    ASSERT_EQ(text_system_rope_leaves(&sys, id), 1u);
    ASSERT_TRUE(text_system_rope_insert(&sys, id, 2, rope_rec(&sys, "XY", 2)));
    char buf[8];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 6), 6u);
    EXPECT_EQ(memcmp(buf, "abXYcd", 6), 0);
    EXPECT_EQ(text_system_rope_leaves(&sys, id), 3u);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeEdit, UpdateReplacesRangeWithRecordSlice) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = text_system_rope_from_rec(&sys, rope_rec(&sys, "abcd", 4));
    ASSERT_TRUE(text_system_rope_update(&sys, id, 1, 2, rope_rec(&sys, "XY", 2)));
    char buf[8];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 4), 4u);
    EXPECT_EQ(memcmp(buf, "aXYd", 4), 0);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeEdit, InsertAtStartAndEnd) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = text_system_rope_create(&sys);
    ASSERT_TRUE(text_system_rope_insert(&sys, id, 0, rope_rec(&sys, "bc", 2)));
    ASSERT_TRUE(text_system_rope_insert(&sys, id, 0, rope_rec(&sys, "a", 1)));
    ASSERT_TRUE(text_system_rope_insert(&sys, id, 3, rope_rec(&sys, "d", 1)));
    char buf[8];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 4), 4u);
    EXPECT_EQ(memcmp(buf, "abcd", 4), 0);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeEdit, DeletePrefixAndSuffixOfOneSlice) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = text_system_rope_from_rec(&sys, rope_rec(&sys, "abcdef", 6));
    ASSERT_TRUE(text_system_rope_delete(&sys, id, 0, 2));
    ASSERT_TRUE(text_system_rope_delete(&sys, id, 2, 2));
    char buf[4];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 2), 2u);
    EXPECT_EQ(memcmp(buf, "cd", 2), 0);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeEdit, UpdateSpanCutsLimitsThenInsertsOnce) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEFGHIJ");
    ASSERT_TRUE(text_system_rope_update(&sys, id, 2, 6, rope_rec(&sys, "xy", 2)));
    char buf[8];
    ASSERT_EQ(text_system_rope_units(&sys, id), 6u);
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 6), 6u);
    EXPECT_EQ(memcmp(buf, "ABxyIJ", 6), 0);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeEdit, UpdateWithEmptyRecordDeletesRange) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = text_system_rope_from_rec(&sys, rope_rec(&sys, "abcdef", 6));
    TextRecId none = text_rec_none();
    ASSERT_TRUE(text_system_rope_update(&sys, id, 2, 2, none));
    char buf[8];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 4), 4u);
    EXPECT_EQ(memcmp(buf, "abef", 4), 0);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeEdit, DeleteSpanCrossesLeavesAndInternalNodes) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEFGHIJ");
    ASSERT_GE(text_system_rope_height(&sys, id), 2u);
    ASSERT_TRUE(text_system_rope_delete(&sys, id, 2, 6));
    char buf[8];
    ASSERT_EQ(text_system_rope_units(&sys, id), 4u);
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 4), 4u);
    EXPECT_EQ(memcmp(buf, "ABIJ", 4), 0);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeEdit, DeleteSpanDropsFullyCoveredInternalChild) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEFGHIJKL");
    ASSERT_TRUE(text_system_rope_delete(&sys, id, 1, 10));
    char buf[4];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 2), 2u);
    EXPECT_EQ(memcmp(buf, "AL", 2), 0);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeEdit, DeleteWholeRopeLeavesEmptyRoot) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCDEFGH");
    ASSERT_TRUE(text_system_rope_delete(&sys, id, 0, 8));
    EXPECT_EQ(text_system_rope_units(&sys, id), 0u);
    EXPECT_TRUE(text_node_hdl_is_none(text_system_rope_root(&sys, id)));
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeEdit, DeleteBytesJoinsRemainders) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = text_system_rope_from_rec(&sys, rope_rec(&sys, "abcdef", 6));
    ASSERT_TRUE(text_system_rope_delete(&sys, id, 2, 2));
    char buf[8];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 4), 4u);
    EXPECT_EQ(memcmp(buf, "abef", 4), 0);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopeSlice, FromSliceReadsRecordBytes) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRecId rec = text_system_rec_alloc(&sys, 8);
    ASSERT_EQ(text_system_rec_write(&sys, rec, 0, "ABCDEFGH", 8), 8u);
    TextRopeId id = text_system_rope_from_slice(&sys, rec, 2, 3);
    char buf[4];
    ASSERT_EQ(text_system_rope_read(&sys, id, 0, buf, 3), 3u);
    EXPECT_EQ(memcmp(buf, "CDE", 3), 0);
    check_rope(&sys, id);
    text_document_system_shutdown(&sys);
}

TEST(TextRopePersist, PublishKeepsOldRootReadable) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABC");
    ASSERT_TRUE(text_system_rope_set_persist(&sys, id));
    ASSERT_TRUE(text_system_rope_publish(&sys, id));
    TextNodeHdl old_root = text_system_rope_version_root(&sys, id, 1);
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 3, rope_rec(&sys, "D", 1), 0, 1));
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
    text_document_system_shutdown(&sys);
}

TEST(TextRopePersist, SecondPublishKeepsBothOldVersions) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "AB");
    ASSERT_TRUE(text_system_rope_publish(&sys, id));
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 2, rope_rec(&sys, "C", 1), 0, 1));
    ASSERT_TRUE(text_system_rope_publish(&sys, id));
    ASSERT_TRUE(text_system_rope_delete_leaf(&sys, id, 0));
    char buf[4];
    ASSERT_EQ(text_system_rope_version_read(&sys, id, 1, 0, buf, 2), 2u);
    EXPECT_EQ(memcmp(buf, "AB", 2), 0);
    ASSERT_EQ(text_system_rope_version_read(&sys, id, 2, 0, buf, 3), 3u);
    EXPECT_EQ(memcmp(buf, "ABC", 3), 0);
    EXPECT_EQ(text_system_rope_versions(&sys, id), 2u);
    text_document_system_shutdown(&sys);
}

TEST(TextRopePersist, PathCopyDoesNotRewritePublishedNode) {
    TextDocumentSystem sys;
    ASSERT_TRUE(text_document_system_boot(&sys));
    TextRopeId id = rope_from_leaves(&sys, "ABCD");
    ASSERT_TRUE(text_system_rope_publish(&sys, id));
    TextNodeHdl published = text_system_rope_version_root(&sys, id, 1);
    U32 published_v = published.v;
    ASSERT_TRUE(text_system_rope_insert_leaf(&sys, id, 1, rope_rec(&sys, "Z", 1), 0, 1));
    EXPECT_EQ(text_system_rope_version_root(&sys, id, 1).v, published_v);
    EXPECT_NE(text_system_rope_root(&sys, id).v, published_v);
    text_document_system_shutdown(&sys);
}
