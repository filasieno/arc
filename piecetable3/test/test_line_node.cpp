#include "piecetable3/line_node.hpp"
#include "piecetable3/segment_pool.hpp"
#include "piecetable3/state.hpp"
#include "piecetable3/text_node_hdl_pool.hpp"
#include "piecetable3/text_rec.hpp"
#include "line_node_store.hpp"

#include <gtest/gtest.h>
#include <string.h>

using namespace piecetable3;

struct Fixture {
    ArcState* state;
    SegmentPool* segs;
    TextNodeHdlPool* hdls;
};

static Fixture fresh() {
    Fixture f{};
    f.state = arc_state_create();
    f.segs = segment_pool_create();
    f.hdls = text_node_hdl_pool_create();
    EXPECT_NE(f.state, nullptr);
    EXPECT_NE(f.segs, nullptr);
    EXPECT_NE(f.hdls, nullptr);
    return f;
}

static void drop(Fixture* f) {
    text_node_hdl_pool_destroy(f->hdls);
    segment_pool_destroy(f->segs);
    arc_state_destroy(f->state);
}

static void check_ok(Fixture* f, TextNodeHdl root) {
    char err[80];
    err[0] = 'x';
    EXPECT_TRUE(line_tree_check(f->state, f->segs, f->hdls, root, err, 80)) << err;
    EXPECT_STREQ(err, "");
}

static TextRecId rec_with(ArcState* state, const char* text) {
    U32 n = (U32)strlen(text);
    TextRecId rec = text_rec_alloc(state, n);
    EXPECT_FALSE(text_rec_is_none(rec));
    EXPECT_EQ(text_rec_write(state, rec, 0, text, n), n);
    return rec;
}

TEST(LineLink, EmptyNoneHasZeroUnits) {
    LineLink link = line_link_empty(LineEolNone);
    EXPECT_EQ(link.kind, LineLinkEmpty);
    EXPECT_EQ(link.eol, LineEolNone);
    EXPECT_EQ(link.units, 0u);
    EXPECT_EQ(link.lines, 1u);
    EXPECT_EQ(link.target, 0u);
    EXPECT_EQ(line_eol_units(LineEolNone), 0u);
}

TEST(LineLink, EmptyLfHasOneUnit) {
    LineLink link = line_link_empty(LineEolLf);
    EXPECT_EQ(link.eol, LineEolLf);
    EXPECT_EQ(link.units, 1u);
    EXPECT_EQ(link.lines, 1u);
    EXPECT_EQ(link.target, 0u);
}

TEST(LineLink, EmptyCrHasOneUnit) {
    LineLink link = line_link_empty(LineEolCr);
    EXPECT_EQ(link.eol, LineEolCr);
    EXPECT_EQ(link.units, 1u);
    EXPECT_EQ(link.lines, 1u);
}

TEST(LineLink, EmptyCrLfHasTwoUnits) {
    LineLink link = line_link_empty(LineEolCrLf);
    EXPECT_EQ(link.eol, LineEolCrLf);
    EXPECT_EQ(link.units, 2u);
    EXPECT_EQ(link.lines, 1u);
}

TEST(LineLink, EmptyLinksPassCheck) {
    Fixture f = fresh();
    char err[80];
    EXPECT_TRUE(line_link_check(f.state, f.segs, f.hdls, line_link_empty(LineEolNone), false, err, 80)) << err;
    EXPECT_TRUE(line_link_check(f.state, f.segs, f.hdls, line_link_empty(LineEolLf), false, err, 80)) << err;
    EXPECT_TRUE(line_link_check(f.state, f.segs, f.hdls, line_link_empty(LineEolCr), false, err, 80)) << err;
    EXPECT_TRUE(line_link_check(f.state, f.segs, f.hdls, line_link_empty(LineEolCrLf), false, err, 80)) << err;
    drop(&f);
}

TEST(TextSlice, CreateStoresRecordOffsetAndSize) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdef");
    TextNodeHdl hdl = text_slice_create(f.state, f.segs, f.hdls, rec, 1, 3, LineEolNone, 1);
    ASSERT_FALSE(text_node_hdl_is_none(hdl));
    EXPECT_EQ(sizeof(TextSlice), 48u);
    EXPECT_EQ(text_node_hdl_bytes(f.hdls, hdl), 48u);
    EXPECT_EQ(text_node_hdl_type(f.hdls, f.segs, hdl), TextNodeSlice);
    char err[80];
    EXPECT_TRUE(text_slice_check(f.state, f.segs, f.hdls, hdl, err, 80)) << err;
    LineLink link = line_link_from_node(f.state, f.segs, f.hdls, hdl, LineEolLf);
    EXPECT_EQ(link.kind, LineLinkSlice);
    EXPECT_EQ(link.units, 4u);
    EXPECT_EQ(link.lines, 1u);
    EXPECT_TRUE(line_link_check(f.state, f.segs, f.hdls, link, false, err, 80)) << err;
    drop(&f);
}

TEST(TextInline, CreateStoresOneToSixteenBytes) {
    Fixture f = fresh();
    const U8 text[] = {'h', 'i'};
    TextNodeHdl hdl = text_inline_create(f.state, f.segs, f.hdls, text, 2, LineEolCr, 1);
    ASSERT_FALSE(text_node_hdl_is_none(hdl));
    EXPECT_EQ(sizeof(TextInline), 48u);
    char err[80];
    EXPECT_TRUE(text_inline_check(f.state, f.segs, f.hdls, hdl, err, 80)) << err;
    LineLink link = line_link_from_node(f.state, f.segs, f.hdls, hdl, LineEolCr);
    EXPECT_EQ(link.kind, LineLinkInline);
    EXPECT_EQ(link.units, 3u);
    EXPECT_TRUE(line_link_check(f.state, f.segs, f.hdls, link, false, err, 80)) << err;
    drop(&f);
}

TEST(TextLeafNode, TwoSliceChildrenMakeNode2) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    TextNodeHdl a = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 2, LineEolNone, 1);
    TextNodeHdl b = text_slice_create(f.state, f.segs, f.hdls, rec, 2, 2, LineEolNone, 1);
    LineLink kids[2];
    kids[0] = line_link_from_node(f.state, f.segs, f.hdls, a, LineEolNone);
    kids[0].eol = 0;
    kids[0].lines = 0;
    kids[0].units = line_node_units(f.state, f.segs, f.hdls, a);
    kids[1] = line_link_from_node(f.state, f.segs, f.hdls, b, LineEolNone);
    kids[1].eol = 0;
    kids[1].lines = 0;
    kids[1].units = line_node_units(f.state, f.segs, f.hdls, b);
    TextNodeHdl leaf = text_leaf_create(f.state, f.segs, f.hdls, kids, 2, 1);
    ASSERT_FALSE(text_node_hdl_is_none(leaf));
    EXPECT_EQ(sizeof(TextLeafNode), 80u);
    EXPECT_EQ(line_node_count(f.state, f.segs, f.hdls, leaf), 2u);
    EXPECT_EQ(line_node_units(f.state, f.segs, f.hdls, leaf), 4u);
    char err[80];
    EXPECT_TRUE(text_leaf_check(f.state, f.segs, f.hdls, leaf, err, 80)) << err;
    drop(&f);
}

TEST(TextInternalNode, TwoLeavesMakeBalancedRope) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    LineLink leaf_kids[2][2];
    TextNodeHdl leaves[2];
    for (U32 n = 0; n < 2u; n++) {
        TextNodeHdl a = text_slice_create(f.state, f.segs, f.hdls, rec, n * 4u, 2, LineEolNone, 1);
        TextNodeHdl b = text_slice_create(f.state, f.segs, f.hdls, rec, n * 4u + 2u, 2, LineEolNone, 1);
        leaf_kids[n][0] = line_link_from_node(f.state, f.segs, f.hdls, a, LineEolNone);
        leaf_kids[n][0].lines = 0;
        leaf_kids[n][0].units = line_node_units(f.state, f.segs, f.hdls, a);
        leaf_kids[n][1] = line_link_from_node(f.state, f.segs, f.hdls, b, LineEolNone);
        leaf_kids[n][1].lines = 0;
        leaf_kids[n][1].units = line_node_units(f.state, f.segs, f.hdls, b);
        leaves[n] = text_leaf_create(f.state, f.segs, f.hdls, leaf_kids[n], 2, 1);
        ASSERT_FALSE(text_node_hdl_is_none(leaves[n]));
    }
    LineLink kids[2];
    kids[0] = line_link_from_node(f.state, f.segs, f.hdls, leaves[0], LineEolNone);
    kids[0].lines = 0;
    kids[0].units = line_node_units(f.state, f.segs, f.hdls, leaves[0]);
    kids[1] = line_link_from_node(f.state, f.segs, f.hdls, leaves[1], LineEolNone);
    kids[1].lines = 0;
    kids[1].units = line_node_units(f.state, f.segs, f.hdls, leaves[1]);
    TextNodeHdl inner = text_internal_create(f.state, f.segs, f.hdls, kids, 2, 1);
    ASSERT_FALSE(text_node_hdl_is_none(inner));
    EXPECT_EQ(sizeof(TextInternalNode), 80u);
    EXPECT_EQ(line_node_units(f.state, f.segs, f.hdls, inner), 8u);
    char err[80];
    EXPECT_TRUE(text_internal_check(f.state, f.segs, f.hdls, inner, err, 80)) << err;
    drop(&f);
}

TEST(LineVec4Node, HoldsFourLineLinks) {
    Fixture f = fresh();
    LineLink links[4] = {
        line_link_empty(LineEolNone),
        line_link_empty(LineEolLf),
        line_link_empty(LineEolCr),
        line_link_empty(LineEolCrLf),
    };
    TextNodeHdl hdl = line_vec_leaf_create(f.state, f.segs, f.hdls, links, 4, 1);
    ASSERT_FALSE(text_node_hdl_is_none(hdl));
    EXPECT_EQ(sizeof(LineVec4Node), 128u);
    EXPECT_EQ(line_node_class(f.state, f.segs, f.hdls, hdl), 4);
    EXPECT_EQ(line_node_count(f.state, f.segs, f.hdls, hdl), 4u);
    EXPECT_EQ(line_node_lines(f.state, f.segs, f.hdls, hdl), 4u);
    EXPECT_EQ(line_node_units(f.state, f.segs, f.hdls, hdl), 4u);
    check_ok(&f, hdl);
    drop(&f);
}

TEST(LineVec8Node, CountFiveSelectsClassEight) {
    Fixture f = fresh();
    LineLink links[5];
    for (U32 i = 0; i < 5u; i++) links[i] = line_link_empty(LineEolLf);
    TextNodeHdl hdl = line_vec_leaf_create(f.state, f.segs, f.hdls, links, 5, 1);
    ASSERT_FALSE(text_node_hdl_is_none(hdl));
    EXPECT_EQ(sizeof(LineVec8Node), 256u);
    EXPECT_EQ(text_node_hdl_bytes(f.hdls, hdl), 256u);
    EXPECT_EQ(line_node_class(f.state, f.segs, f.hdls, hdl), 8);
    check_ok(&f, hdl);
    drop(&f);
}

TEST(LineVec16Node, CountNineSelectsClassSixteen) {
    Fixture f = fresh();
    LineLink links[9];
    for (U32 i = 0; i < 9u; i++) links[i] = line_link_empty(LineEolCr);
    TextNodeHdl hdl = line_vec_leaf_create(f.state, f.segs, f.hdls, links, 9, 1);
    ASSERT_FALSE(text_node_hdl_is_none(hdl));
    EXPECT_EQ(sizeof(LineVec16Node), 512u);
    EXPECT_EQ(text_node_hdl_bytes(f.hdls, hdl), 512u);
    EXPECT_EQ(line_node_class(f.state, f.segs, f.hdls, hdl), 16);
    check_ok(&f, hdl);
    drop(&f);
}

TEST(LineVecInner, ParentSumsChildLeaves) {
    Fixture f = fresh();
    LineLink a[2] = {line_link_empty(LineEolLf), line_link_empty(LineEolNone)};
    LineLink b[2] = {line_link_empty(LineEolCr), line_link_empty(LineEolCrLf)};
    TextNodeHdl left = line_vec_leaf_create(f.state, f.segs, f.hdls, a, 2, 1);
    TextNodeHdl right = line_vec_leaf_create(f.state, f.segs, f.hdls, b, 2, 1);
    LineLink kids[2] = {
        line_link_from_node(f.state, f.segs, f.hdls, left, LineEolNone),
        line_link_from_node(f.state, f.segs, f.hdls, right, LineEolNone),
    };
    TextNodeHdl root = line_vec_inner_create(f.state, f.segs, f.hdls, kids, 2, 1);
    ASSERT_FALSE(text_node_hdl_is_none(root));
    EXPECT_EQ(line_node_lines(f.state, f.segs, f.hdls, root), 4u);
    EXPECT_EQ(line_node_units(f.state, f.segs, f.hdls, root), 4u);
    check_ok(&f, root);
    drop(&f);
}

TEST(LineVec4Node, MixedEmptySliceInlineAndRope) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "slice-bytes");
    TextNodeHdl slice = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 5, LineEolNone, 1);
    const U8 hi[] = {'h', 'i'};
    TextNodeHdl inl = text_inline_create(f.state, f.segs, f.hdls, hi, 2, LineEolNone, 1);
    TextNodeHdl s0 = text_slice_create(f.state, f.segs, f.hdls, rec, 5, 1, LineEolNone, 1);
    TextNodeHdl s1 = text_slice_create(f.state, f.segs, f.hdls, rec, 6, 5, LineEolNone, 1);
    LineLink rope_kids[2];
    rope_kids[0] = line_link_from_node(f.state, f.segs, f.hdls, s0, LineEolNone);
    rope_kids[0].lines = 0;
    rope_kids[0].units = line_node_units(f.state, f.segs, f.hdls, s0);
    rope_kids[1] = line_link_from_node(f.state, f.segs, f.hdls, s1, LineEolNone);
    rope_kids[1].lines = 0;
    rope_kids[1].units = line_node_units(f.state, f.segs, f.hdls, s1);
    TextNodeHdl rope = text_leaf_create(f.state, f.segs, f.hdls, rope_kids, 2, 1);
    LineLink links[4] = {
        line_link_empty(LineEolLf),
        line_link_from_node(f.state, f.segs, f.hdls, slice, LineEolLf),
        line_link_from_node(f.state, f.segs, f.hdls, inl, LineEolCr),
        line_link_from_node(f.state, f.segs, f.hdls, rope, LineEolCrLf),
    };
    TextNodeHdl root = line_vec_leaf_create(f.state, f.segs, f.hdls, links, 4, 1);
    ASSERT_FALSE(text_node_hdl_is_none(root));
    check_ok(&f, root);
    drop(&f);
}

TEST(TextNodeHdlPool, FromSlotReturnsLiveHandle) {
    Fixture f = fresh();
    TextNodeHdl hdl = text_node_create(f.segs, f.hdls, TextNodeSlice, 48, 1);
    TextNodeHdl got = text_node_hdl_from_slot(f.hdls, hdl.v);
    EXPECT_EQ(got.v, hdl.v);
    EXPECT_EQ(got.gen, hdl.gen);
    EXPECT_TRUE(text_node_hdl_is_none(text_node_hdl_from_slot(f.hdls, 0)));
    drop(&f);
}
