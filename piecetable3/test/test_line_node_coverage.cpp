#include "line_node.hpp"
#include "segment_pool.hpp"
#include "piecetable3/state.hpp"
#include "text_node_hdl_pool.hpp"
#include "text_rec.hpp"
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

static U8* node_ptr(Fixture* f, TextNodeHdl hdl) {
    return segment_pool_at(f->segs, text_node_hdl_segment(f->hdls, hdl), text_node_hdl_offset(f->hdls, hdl));
}

static TextRecId rec_with(ArcState* state, const char* text) {
    U32 n = (U32)strlen(text);
    TextRecId rec = text_rec_alloc(state, n);
    EXPECT_FALSE(text_rec_is_none(rec));
    EXPECT_EQ(text_rec_write(state, rec, 0, text, n), n);
    return rec;
}

static void expect_link_broken(Fixture* f, LineLink link, bool rope, const char* msg) {
    char err[80];
    err[0] = 0;
    EXPECT_FALSE(line_link_check(f->state, f->segs, f->hdls, link, rope, err, 80));
    EXPECT_STREQ(err, msg);
}

static void expect_tree_broken(Fixture* f, TextNodeHdl root, const char* msg) {
    char err[80];
    err[0] = 0;
    EXPECT_FALSE(line_tree_check(f->state, f->segs, f->hdls, root, err, 80));
    EXPECT_STREQ(err, msg);
}

static TextNodeHdl leaf4_empty(Fixture* f) {
    LineLink links[2] = {line_link_empty(LineEolLf), line_link_empty(LineEolNone)};
    return line_vec_leaf_create(f->state, f->segs, f->hdls, links, 2, 1);
}

TEST(LineNodeCoverage, NullCheckRejectsMissingState) {
    Fixture f = fresh();
    char err[80];
    EXPECT_FALSE(line_tree_check(nullptr, f.segs, f.hdls, text_node_hdl_none(), err, 80));
    EXPECT_FALSE(line_link_check(nullptr, f.segs, f.hdls, line_link_empty(LineEolNone), false, err, 80));
    EXPECT_FALSE(text_slice_check(nullptr, f.segs, f.hdls, text_node_hdl_none(), err, 80));
    EXPECT_FALSE(text_inline_check(nullptr, f.segs, f.hdls, text_node_hdl_none(), err, 80));
    EXPECT_FALSE(text_leaf_check(nullptr, f.segs, f.hdls, text_node_hdl_none(), err, 80));
    EXPECT_FALSE(text_internal_check(nullptr, f.segs, f.hdls, text_node_hdl_none(), err, 80));
    EXPECT_FALSE(line_vec_check(nullptr, f.segs, f.hdls, text_node_hdl_none(), true, err, 80));
    drop(&f);
}

TEST(LineNodeCoverage, InvalidEmptyEolIsRejected) {
    EXPECT_EQ(line_eol_units(9), 0xffffffffu);
    EXPECT_TRUE(line_link_is_none(line_link_empty(9)));
}

TEST(LineNodeCoverage, EmptyTargetMustBeZero) {
    Fixture f = fresh();
    LineLink link = line_link_empty(LineEolLf);
    link.target = 1;
    expect_link_broken(&f, link, false, "empty target");
    drop(&f);
}

TEST(LineNodeCoverage, EmptyUnitsMustMatchEnding) {
    Fixture f = fresh();
    LineLink link = line_link_empty(LineEolCrLf);
    link.units = 1;
    expect_link_broken(&f, link, false, "empty units");
    drop(&f);
}

TEST(LineNodeCoverage, EmptyLinesMustBeOne) {
    Fixture f = fresh();
    LineLink link = line_link_empty(LineEolNone);
    link.lines = 2;
    expect_link_broken(&f, link, false, "empty lines");
    drop(&f);
}

TEST(LineNodeCoverage, LinkKindAboveInner16IsRejected) {
    Fixture f = fresh();
    LineLink link = line_link_empty(LineEolNone);
    link.kind = 11;
    expect_link_broken(&f, link, false, "link kind");
    drop(&f);
}

TEST(LineNodeCoverage, LinkEolAboveCrLfIsRejected) {
    Fixture f = fresh();
    LineLink link = line_link_empty(LineEolNone);
    link.eol = 4;
    expect_link_broken(&f, link, false, "link eol");
    drop(&f);
}

TEST(LineNodeCoverage, SliceRejectsZeroSize) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abc");
    EXPECT_TRUE(text_node_hdl_is_none(text_slice_create(f.state, f.segs, f.hdls, rec, 0, 0, LineEolNone, 1)));
    drop(&f);
}

TEST(LineNodeCoverage, SliceRejectsSpanPastRecord) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abc");
    EXPECT_TRUE(text_node_hdl_is_none(text_slice_create(f.state, f.segs, f.hdls, rec, 2, 2, LineEolNone, 1)));
    drop(&f);
}

TEST(LineNodeCoverage, SliceRejectsNewlineBytes) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "a\nb");
    EXPECT_TRUE(text_node_hdl_is_none(text_slice_create(f.state, f.segs, f.hdls, rec, 0, 3, LineEolNone, 1)));
    drop(&f);
}

TEST(LineNodeCoverage, SliceRejectsCarriageReturnBytes) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "a\rb");
    EXPECT_TRUE(text_node_hdl_is_none(text_slice_create(f.state, f.segs, f.hdls, rec, 0, 3, LineEolNone, 1)));
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectSliceSizeZero) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abc");
    TextNodeHdl hdl = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 3, LineEolNone, 1);
    ((TextSlice*)node_ptr(&f, hdl))->size = 0;
    char err[80];
    EXPECT_FALSE(text_slice_check(f.state, f.segs, f.hdls, hdl, err, 80));
    EXPECT_STREQ(err, "slice size");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectSliceSpan) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abc");
    TextNodeHdl hdl = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 3, LineEolNone, 1);
    ((TextSlice*)node_ptr(&f, hdl))->offset = 2;
    char err[80];
    EXPECT_FALSE(text_slice_check(f.state, f.segs, f.hdls, hdl, err, 80));
    EXPECT_STREQ(err, "slice span");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectSliceNewline) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abc");
    TextNodeHdl hdl = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 3, LineEolNone, 1);
    ASSERT_EQ(text_rec_write(f.state, rec, 1, "\n", 1), 1u);
    char err[80];
    EXPECT_FALSE(text_slice_check(f.state, f.segs, f.hdls, hdl, err, 80));
    EXPECT_STREQ(err, "slice newline");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectSliceUnits) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abc");
    TextNodeHdl hdl = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 3, LineEolNone, 1);
    ((TextSlice*)node_ptr(&f, hdl))->units = 9;
    char err[80];
    EXPECT_FALSE(text_slice_check(f.state, f.segs, f.hdls, hdl, err, 80));
    EXPECT_STREQ(err, "slice units");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectDeadSliceRecord) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abc");
    TextNodeHdl hdl = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 3, LineEolNone, 1);
    ASSERT_TRUE(text_rec_free(f.state, rec));
    char err[80];
    EXPECT_FALSE(text_slice_check(f.state, f.segs, f.hdls, hdl, err, 80));
    EXPECT_STREQ(err, "slice record");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectSliceType) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abc");
    TextNodeHdl hdl = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 3, LineEolNone, 1);
    LineLink link = line_link_from_node(f.state, f.segs, f.hdls, hdl, LineEolNone);
    link.kind = LineLinkInline;
    expect_link_broken(&f, link, false, "inline type");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectSlicePad) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abc");
    TextNodeHdl hdl = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 3, LineEolNone, 1);
    ((TextSlice*)node_ptr(&f, hdl))->pad0 = 1;
    char err[80];
    EXPECT_FALSE(text_slice_check(f.state, f.segs, f.hdls, hdl, err, 80));
    EXPECT_STREQ(err, "slice pad");
    drop(&f);
}

TEST(LineNodeCoverage, InlineRejectsZeroLength) {
    Fixture f = fresh();
    const U8 text[] = {'a'};
    EXPECT_TRUE(text_node_hdl_is_none(text_inline_create(f.state, f.segs, f.hdls, text, 0, LineEolNone, 1)));
    drop(&f);
}

TEST(LineNodeCoverage, InlineRejectsLengthSeventeen) {
    Fixture f = fresh();
    U8 text[17];
    memset(text, 'a', 17);
    EXPECT_TRUE(text_node_hdl_is_none(text_inline_create(f.state, f.segs, f.hdls, text, 17, LineEolNone, 1)));
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectInlineLen) {
    Fixture f = fresh();
    const U8 text[] = {'a', 'b'};
    TextNodeHdl hdl = text_inline_create(f.state, f.segs, f.hdls, text, 2, LineEolNone, 1);
    ((TextInline*)node_ptr(&f, hdl))->len = 0;
    char err[80];
    EXPECT_FALSE(text_inline_check(f.state, f.segs, f.hdls, hdl, err, 80));
    EXPECT_STREQ(err, "inline len");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectInlineNewline) {
    Fixture f = fresh();
    const U8 text[] = {'a', 'b'};
    TextNodeHdl hdl = text_inline_create(f.state, f.segs, f.hdls, text, 2, LineEolNone, 1);
    ((TextInline*)node_ptr(&f, hdl))->bytes[1] = (U8)'\n';
    char err[80];
    EXPECT_FALSE(text_inline_check(f.state, f.segs, f.hdls, hdl, err, 80));
    EXPECT_STREQ(err, "inline newline");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectInlineUnits) {
    Fixture f = fresh();
    const U8 text[] = {'a', 'b'};
    TextNodeHdl hdl = text_inline_create(f.state, f.segs, f.hdls, text, 2, LineEolNone, 1);
    ((TextInline*)node_ptr(&f, hdl))->units = 7;
    char err[80];
    EXPECT_FALSE(text_inline_check(f.state, f.segs, f.hdls, hdl, err, 80));
    EXPECT_STREQ(err, "inline units");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectInlinePad) {
    Fixture f = fresh();
    const U8 text[] = {'a'};
    TextNodeHdl hdl = text_inline_create(f.state, f.segs, f.hdls, text, 1, LineEolNone, 1);
    ((TextInline*)node_ptr(&f, hdl))->bytes[3] = 'x';
    char err[80];
    EXPECT_FALSE(text_inline_check(f.state, f.segs, f.hdls, hdl, err, 80));
    EXPECT_STREQ(err, "inline pad");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectLeafOccupancy) {
    Fixture f = fresh();
    TextNodeHdl hdl = leaf4_empty(&f);
    ((LineVec4Node*)node_ptr(&f, hdl))->count = 0;
    expect_tree_broken(&f, hdl, "class fit");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectUnusedLeafLink) {
    Fixture f = fresh();
    TextNodeHdl hdl = leaf4_empty(&f);
    ((LineVec4Node*)node_ptr(&f, hdl))->links[3] = line_link_empty(LineEolLf);
    expect_tree_broken(&f, hdl, "unused link");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectLeafLinkNamingVec) {
    Fixture f = fresh();
    TextNodeHdl child = leaf4_empty(&f);
    TextNodeHdl root = leaf4_empty(&f);
    ((LineVec4Node*)node_ptr(&f, root))->links[0] = line_link_from_node(f.state, f.segs, f.hdls, child, LineEolNone);
    expect_tree_broken(&f, root, "leaf link");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectLeafUnitSum) {
    Fixture f = fresh();
    TextNodeHdl hdl = leaf4_empty(&f);
    ((LineVec4Node*)node_ptr(&f, hdl))->units = 99;
    expect_tree_broken(&f, hdl, "vec units");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectLeafLineSum) {
    Fixture f = fresh();
    TextNodeHdl hdl = leaf4_empty(&f);
    ((LineVec4Node*)node_ptr(&f, hdl))->lines = 9;
    expect_tree_broken(&f, hdl, "vec lines");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectClassField) {
    Fixture f = fresh();
    TextNodeHdl hdl = leaf4_empty(&f);
    ((LineVec4Node*)node_ptr(&f, hdl))->cls = 8;
    expect_tree_broken(&f, hdl, "class");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectVecPad) {
    Fixture f = fresh();
    TextNodeHdl hdl = leaf4_empty(&f);
    ((LineVec4Node*)node_ptr(&f, hdl))->pad0 = 1;
    expect_tree_broken(&f, hdl, "vec pad");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectGcNext) {
    Fixture f = fresh();
    TextNodeHdl hdl = leaf4_empty(&f);
    text_node_header_set_gc_next(&((LineVec4Node*)node_ptr(&f, hdl))->header, 1);
    expect_tree_broken(&f, hdl, "gc next");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectInnerPayloadLink) {
    Fixture f = fresh();
    TextNodeHdl left = leaf4_empty(&f);
    TextNodeHdl right = leaf4_empty(&f);
    LineLink kids[2] = {
        line_link_from_node(f.state, f.segs, f.hdls, left, LineEolNone),
        line_link_from_node(f.state, f.segs, f.hdls, right, LineEolNone),
    };
    TextNodeHdl root = line_vec_inner_create(f.state, f.segs, f.hdls, kids, 2, 1);
    ((LineVec4InnerNode*)node_ptr(&f, root))->links[0] = line_link_empty(LineEolLf);
    expect_tree_broken(&f, root, "inner link");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectInnerOccupancyMin) {
    Fixture f = fresh();
    LineLink five[5];
    for (U32 i = 0; i < 5u; i++) five[i] = line_link_empty(LineEolLf);
    TextNodeHdl leaves[2] = {
        line_vec_leaf_create(f.state, f.segs, f.hdls, five, 5, 1),
        line_vec_leaf_create(f.state, f.segs, f.hdls, five, 5, 1),
    };
    LineLink kids[2] = {
        line_link_from_node(f.state, f.segs, f.hdls, leaves[0], LineEolNone),
        line_link_from_node(f.state, f.segs, f.hdls, leaves[1], LineEolNone),
    };
    TextNodeHdl inner = line_vec_inner_create(f.state, f.segs, f.hdls, kids, 2, 1);
    LineLink root_kids[2] = {
        line_link_from_node(f.state, f.segs, f.hdls, inner, LineEolNone),
        line_link_from_node(f.state, f.segs, f.hdls, inner, LineEolNone),
    };
    TextNodeHdl root = line_vec_inner_create(f.state, f.segs, f.hdls, root_kids, 2, 1);
    ((LineVec4InnerNode*)node_ptr(&f, inner))->count = 1;
    ((LineVec4InnerNode*)node_ptr(&f, inner))->links[1] = line_link_none();
    ((LineVec4InnerNode*)node_ptr(&f, inner))->lines = line_node_lines(f.state, f.segs, f.hdls, leaves[0]);
    ((LineVec4InnerNode*)node_ptr(&f, inner))->units = line_node_units(f.state, f.segs, f.hdls, leaves[0]);
    ((LineVec4InnerNode*)node_ptr(&f, root))->links[0].lines = ((LineVec4InnerNode*)node_ptr(&f, inner))->lines;
    ((LineVec4InnerNode*)node_ptr(&f, root))->links[0].units = ((LineVec4InnerNode*)node_ptr(&f, inner))->units;
    ((LineVec4InnerNode*)node_ptr(&f, root))->lines = ((LineVec4InnerNode*)node_ptr(&f, root))->links[0].lines + ((LineVec4InnerNode*)node_ptr(&f, root))->links[1].lines;
    ((LineVec4InnerNode*)node_ptr(&f, root))->units = ((LineVec4InnerNode*)node_ptr(&f, root))->links[0].units + ((LineVec4InnerNode*)node_ptr(&f, root))->links[1].units;
    expect_tree_broken(&f, root, "occupancy min");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectRopeLeafHeight) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    TextNodeHdl a = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 2, LineEolNone, 1);
    TextNodeHdl b = text_slice_create(f.state, f.segs, f.hdls, rec, 2, 2, LineEolNone, 1);
    LineLink kids[2];
    kids[0] = line_link_from_node(f.state, f.segs, f.hdls, a, LineEolNone);
    kids[0].lines = 0;
    kids[0].units = 2;
    kids[1] = line_link_from_node(f.state, f.segs, f.hdls, b, LineEolNone);
    kids[1].lines = 0;
    kids[1].units = 2;
    TextNodeHdl leaf = text_leaf_create(f.state, f.segs, f.hdls, kids, 2, 1);
    TextLeafNode* leaf_node = (TextLeafNode*)node_ptr(&f, leaf);
    leaf_node->child[0].kind = LineLinkNode2;
    leaf_node->child[0].target = leaf.v;
    char err[80];
    EXPECT_FALSE(text_leaf_check(f.state, f.segs, f.hdls, leaf, err, 80));
    EXPECT_STREQ(err, "leaf child");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectRopeChildEol) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    TextNodeHdl a = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 2, LineEolNone, 1);
    TextNodeHdl b = text_slice_create(f.state, f.segs, f.hdls, rec, 2, 2, LineEolNone, 1);
    LineLink kids[2];
    kids[0] = line_link_from_node(f.state, f.segs, f.hdls, a, LineEolNone);
    kids[0].lines = 0;
    kids[0].units = 2;
    kids[1] = line_link_from_node(f.state, f.segs, f.hdls, b, LineEolNone);
    kids[1].lines = 0;
    kids[1].units = 2;
    TextNodeHdl leaf = text_leaf_create(f.state, f.segs, f.hdls, kids, 2, 1);
    ((TextLeafNode*)node_ptr(&f, leaf))->child[0].eol = LineEolLf;
    char err[80];
    EXPECT_FALSE(text_leaf_check(f.state, f.segs, f.hdls, leaf, err, 80));
    EXPECT_STREQ(err, "rope child");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectRopeChildLines) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    TextNodeHdl a = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 2, LineEolNone, 1);
    TextNodeHdl b = text_slice_create(f.state, f.segs, f.hdls, rec, 2, 2, LineEolNone, 1);
    LineLink kids[2];
    kids[0] = line_link_from_node(f.state, f.segs, f.hdls, a, LineEolNone);
    kids[0].lines = 0;
    kids[0].units = 2;
    kids[1] = line_link_from_node(f.state, f.segs, f.hdls, b, LineEolNone);
    kids[1].lines = 0;
    kids[1].units = 2;
    TextNodeHdl leaf = text_leaf_create(f.state, f.segs, f.hdls, kids, 2, 1);
    ((TextLeafNode*)node_ptr(&f, leaf))->child[1].lines = 1;
    char err[80];
    EXPECT_FALSE(text_leaf_check(f.state, f.segs, f.hdls, leaf, err, 80));
    EXPECT_STREQ(err, "rope child");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectLeafChildKind) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    TextNodeHdl a = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 2, LineEolNone, 1);
    TextNodeHdl b = text_slice_create(f.state, f.segs, f.hdls, rec, 2, 2, LineEolNone, 1);
    LineLink kids[2];
    kids[0] = line_link_from_node(f.state, f.segs, f.hdls, a, LineEolNone);
    kids[0].lines = 0;
    kids[0].units = 2;
    kids[1] = line_link_from_node(f.state, f.segs, f.hdls, b, LineEolNone);
    kids[1].lines = 0;
    kids[1].units = 2;
    TextNodeHdl leaf = text_leaf_create(f.state, f.segs, f.hdls, kids, 2, 1);
    ((TextLeafNode*)node_ptr(&f, leaf))->child[0].kind = LineLinkEmpty;
    char err[80];
    EXPECT_FALSE(text_leaf_check(f.state, f.segs, f.hdls, leaf, err, 80));
    EXPECT_STREQ(err, "leaf child");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectNode2Pad) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    TextNodeHdl a = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 2, LineEolNone, 1);
    TextNodeHdl b = text_slice_create(f.state, f.segs, f.hdls, rec, 2, 2, LineEolNone, 1);
    LineLink kids[2];
    kids[0] = line_link_from_node(f.state, f.segs, f.hdls, a, LineEolNone);
    kids[0].lines = 0;
    kids[0].units = 2;
    kids[1] = line_link_from_node(f.state, f.segs, f.hdls, b, LineEolNone);
    kids[1].lines = 0;
    kids[1].units = 2;
    TextNodeHdl leaf = text_leaf_create(f.state, f.segs, f.hdls, kids, 2, 1);
    ((TextLeafNode*)node_ptr(&f, leaf))->child[2] = kids[0];
    char err[80];
    EXPECT_FALSE(text_leaf_check(f.state, f.segs, f.hdls, leaf, err, 80));
    EXPECT_STREQ(err, "node2 pad");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectLeafUnits) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    TextNodeHdl a = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 2, LineEolNone, 1);
    TextNodeHdl b = text_slice_create(f.state, f.segs, f.hdls, rec, 2, 2, LineEolNone, 1);
    LineLink kids[2];
    kids[0] = line_link_from_node(f.state, f.segs, f.hdls, a, LineEolNone);
    kids[0].lines = 0;
    kids[0].units = 2;
    kids[1] = line_link_from_node(f.state, f.segs, f.hdls, b, LineEolNone);
    kids[1].lines = 0;
    kids[1].units = 2;
    TextNodeHdl leaf = text_leaf_create(f.state, f.segs, f.hdls, kids, 2, 1);
    ((TextLeafNode*)node_ptr(&f, leaf))->units = 1;
    char err[80];
    EXPECT_FALSE(text_leaf_check(f.state, f.segs, f.hdls, leaf, err, 80));
    EXPECT_STREQ(err, "leaf units");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectInternalChildKind) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    LineLink leaf_kids[2][2];
    TextNodeHdl leaves[2];
    for (U32 n = 0; n < 2u; n++) {
        TextNodeHdl a = text_slice_create(f.state, f.segs, f.hdls, rec, n * 4u, 2, LineEolNone, 1);
        TextNodeHdl b = text_slice_create(f.state, f.segs, f.hdls, rec, n * 4u + 2u, 2, LineEolNone, 1);
        leaf_kids[n][0] = line_link_from_node(f.state, f.segs, f.hdls, a, LineEolNone);
        leaf_kids[n][0].lines = 0;
        leaf_kids[n][0].units = 2;
        leaf_kids[n][1] = line_link_from_node(f.state, f.segs, f.hdls, b, LineEolNone);
        leaf_kids[n][1].lines = 0;
        leaf_kids[n][1].units = 2;
        leaves[n] = text_leaf_create(f.state, f.segs, f.hdls, leaf_kids[n], 2, 1);
    }
    LineLink kids[2];
    kids[0] = line_link_from_node(f.state, f.segs, f.hdls, leaves[0], LineEolNone);
    kids[0].lines = 0;
    kids[0].units = 4;
    kids[1] = line_link_from_node(f.state, f.segs, f.hdls, leaves[1], LineEolNone);
    kids[1].lines = 0;
    kids[1].units = 4;
    TextNodeHdl inner = text_internal_create(f.state, f.segs, f.hdls, kids, 2, 1);
    ((TextInternalNode*)node_ptr(&f, inner))->child[0].kind = LineLinkSlice;
    char err[80];
    EXPECT_FALSE(text_internal_check(f.state, f.segs, f.hdls, inner, err, 80));
    EXPECT_STREQ(err, "internal child");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectInternalBalance) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefghijkl");
    LineLink leaf_kids[2][2];
    TextNodeHdl leaves[2];
    for (U32 n = 0; n < 2u; n++) {
        TextNodeHdl a = text_slice_create(f.state, f.segs, f.hdls, rec, n * 4u, 2, LineEolNone, 1);
        TextNodeHdl b = text_slice_create(f.state, f.segs, f.hdls, rec, n * 4u + 2u, 2, LineEolNone, 1);
        leaf_kids[n][0] = line_link_from_node(f.state, f.segs, f.hdls, a, LineEolNone);
        leaf_kids[n][0].lines = 0;
        leaf_kids[n][0].units = 2;
        leaf_kids[n][1] = line_link_from_node(f.state, f.segs, f.hdls, b, LineEolNone);
        leaf_kids[n][1].lines = 0;
        leaf_kids[n][1].units = 2;
        leaves[n] = text_leaf_create(f.state, f.segs, f.hdls, leaf_kids[n], 2, 1);
    }
    LineLink kids[2];
    kids[0] = line_link_from_node(f.state, f.segs, f.hdls, leaves[0], LineEolNone);
    kids[0].lines = 0;
    kids[0].units = 4;
    kids[1] = line_link_from_node(f.state, f.segs, f.hdls, leaves[1], LineEolNone);
    kids[1].lines = 0;
    kids[1].units = 4;
    TextNodeHdl inner = text_internal_create(f.state, f.segs, f.hdls, kids, 2, 1);
    TextNodeHdl extra_a = text_slice_create(f.state, f.segs, f.hdls, rec, 8, 2, LineEolNone, 1);
    TextNodeHdl extra_b = text_slice_create(f.state, f.segs, f.hdls, rec, 10, 2, LineEolNone, 1);
    LineLink extra[2];
    extra[0] = line_link_from_node(f.state, f.segs, f.hdls, extra_a, LineEolNone);
    extra[0].lines = 0;
    extra[0].units = 2;
    extra[1] = line_link_from_node(f.state, f.segs, f.hdls, extra_b, LineEolNone);
    extra[1].lines = 0;
    extra[1].units = 2;
    TextNodeHdl leaf = text_leaf_create(f.state, f.segs, f.hdls, extra, 2, 1);
    LineLink pair[2];
    pair[0] = line_link_from_node(f.state, f.segs, f.hdls, leaves[0], LineEolNone);
    pair[0].lines = 0;
    pair[0].units = 4;
    pair[1] = line_link_from_node(f.state, f.segs, f.hdls, leaf, LineEolNone);
    pair[1].lines = 0;
    pair[1].units = 4;
    TextNodeHdl other = text_internal_create(f.state, f.segs, f.hdls, pair, 2, 1);
    ASSERT_FALSE(text_node_hdl_is_none(other));
    LineLink tall[2];
    tall[0] = line_link_from_node(f.state, f.segs, f.hdls, inner, LineEolNone);
    tall[0].lines = 0;
    tall[0].units = 8;
    tall[1] = line_link_from_node(f.state, f.segs, f.hdls, other, LineEolNone);
    tall[1].lines = 0;
    tall[1].units = 8;
    TextNodeHdl root = text_internal_create(f.state, f.segs, f.hdls, tall, 2, 1);
    ASSERT_FALSE(text_node_hdl_is_none(root));
    ((TextInternalNode*)node_ptr(&f, root))->child[1] = line_link_from_node(f.state, f.segs, f.hdls, leaf, LineEolNone);
    ((TextInternalNode*)node_ptr(&f, root))->child[1].lines = 0;
    ((TextInternalNode*)node_ptr(&f, root))->child[1].units = 4;
    ((TextInternalNode*)node_ptr(&f, root))->units = 12;
    char err[80];
    EXPECT_FALSE(text_internal_check(f.state, f.segs, f.hdls, root, err, 80));
    EXPECT_STREQ(err, "internal balance");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectInternalHeight) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    LineLink leaf_kids[2][2];
    TextNodeHdl leaves[2];
    for (U32 n = 0; n < 2u; n++) {
        TextNodeHdl a = text_slice_create(f.state, f.segs, f.hdls, rec, n * 4u, 2, LineEolNone, 1);
        TextNodeHdl b = text_slice_create(f.state, f.segs, f.hdls, rec, n * 4u + 2u, 2, LineEolNone, 1);
        leaf_kids[n][0] = line_link_from_node(f.state, f.segs, f.hdls, a, LineEolNone);
        leaf_kids[n][0].lines = 0;
        leaf_kids[n][0].units = 2;
        leaf_kids[n][1] = line_link_from_node(f.state, f.segs, f.hdls, b, LineEolNone);
        leaf_kids[n][1].lines = 0;
        leaf_kids[n][1].units = 2;
        leaves[n] = text_leaf_create(f.state, f.segs, f.hdls, leaf_kids[n], 2, 1);
    }
    LineLink kids[2];
    kids[0] = line_link_from_node(f.state, f.segs, f.hdls, leaves[0], LineEolNone);
    kids[0].lines = 0;
    kids[0].units = 4;
    kids[1] = line_link_from_node(f.state, f.segs, f.hdls, leaves[1], LineEolNone);
    kids[1].lines = 0;
    kids[1].units = 4;
    TextNodeHdl inner = text_internal_create(f.state, f.segs, f.hdls, kids, 2, 1);
    text_node_header_set_flags(&((TextLeafNode*)node_ptr(&f, leaves[1]))->header, 0);
    char err[80];
    EXPECT_FALSE(text_internal_check(f.state, f.segs, f.hdls, inner, err, 80));
    EXPECT_STREQ(err, "internal height");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectInternalUnits) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    LineLink leaf_kids[2][2];
    TextNodeHdl leaves[2];
    for (U32 n = 0; n < 2u; n++) {
        TextNodeHdl a = text_slice_create(f.state, f.segs, f.hdls, rec, n * 4u, 2, LineEolNone, 1);
        TextNodeHdl b = text_slice_create(f.state, f.segs, f.hdls, rec, n * 4u + 2u, 2, LineEolNone, 1);
        leaf_kids[n][0] = line_link_from_node(f.state, f.segs, f.hdls, a, LineEolNone);
        leaf_kids[n][0].lines = 0;
        leaf_kids[n][0].units = 2;
        leaf_kids[n][1] = line_link_from_node(f.state, f.segs, f.hdls, b, LineEolNone);
        leaf_kids[n][1].lines = 0;
        leaf_kids[n][1].units = 2;
        leaves[n] = text_leaf_create(f.state, f.segs, f.hdls, leaf_kids[n], 2, 1);
    }
    LineLink kids[2];
    kids[0] = line_link_from_node(f.state, f.segs, f.hdls, leaves[0], LineEolNone);
    kids[0].lines = 0;
    kids[0].units = 4;
    kids[1] = line_link_from_node(f.state, f.segs, f.hdls, leaves[1], LineEolNone);
    kids[1].lines = 0;
    kids[1].units = 4;
    TextNodeHdl inner = text_internal_create(f.state, f.segs, f.hdls, kids, 2, 1);
    ((TextInternalNode*)node_ptr(&f, inner))->units = 1;
    char err[80];
    EXPECT_FALSE(text_internal_check(f.state, f.segs, f.hdls, inner, err, 80));
    EXPECT_STREQ(err, "internal units");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectSliceRopeEol) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    TextNodeHdl a = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 2, LineEolLf, 1);
    TextNodeHdl b = text_slice_create(f.state, f.segs, f.hdls, rec, 2, 2, LineEolNone, 1);
    LineLink kids[2];
    kids[0] = line_link_from_node(f.state, f.segs, f.hdls, a, LineEolNone);
    kids[0].lines = 0;
    kids[0].units = 2;
    kids[1] = line_link_from_node(f.state, f.segs, f.hdls, b, LineEolNone);
    kids[1].lines = 0;
    kids[1].units = 2;
    EXPECT_TRUE(text_node_hdl_is_none(text_leaf_create(f.state, f.segs, f.hdls, kids, 2, 1)));
    TextNodeHdl leaf_ok_a = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 2, LineEolNone, 1);
    kids[0] = line_link_from_node(f.state, f.segs, f.hdls, leaf_ok_a, LineEolNone);
    kids[0].lines = 0;
    kids[0].units = 2;
    TextNodeHdl leaf = text_leaf_create(f.state, f.segs, f.hdls, kids, 2, 1);
    ((TextSlice*)node_ptr(&f, leaf_ok_a))->eol = LineEolLf;
    char err[80];
    EXPECT_FALSE(text_leaf_check(f.state, f.segs, f.hdls, leaf, err, 80));
    EXPECT_STREQ(err, "slice rope eol");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectLineUnitsIncludeEnding) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abc");
    TextNodeHdl hdl = text_slice_create(f.state, f.segs, f.hdls, rec, 0, 3, LineEolNone, 1);
    LineLink link = line_link_from_node(f.state, f.segs, f.hdls, hdl, LineEolCrLf);
    link.units = 3;
    expect_link_broken(&f, link, false, "slice units");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectSelfHandle) {
    Fixture f = fresh();
    TextNodeHdl hdl = leaf4_empty(&f);
    text_node_header_set_self(&((LineVec4Node*)node_ptr(&f, hdl))->header, 0);
    expect_tree_broken(&f, hdl, "self");
    drop(&f);
}

TEST(LineNodeCoverage, CreateRejectsSeventeenLinks) {
    Fixture f = fresh();
    LineLink links[17];
    for (U32 i = 0; i < 17u; i++) links[i] = line_link_empty(LineEolNone);
    EXPECT_TRUE(text_node_hdl_is_none(line_vec_leaf_create(f.state, f.segs, f.hdls, links, 17, 1)));
    drop(&f);
}

TEST(LineNodeCoverage, RopeChildRejectsLineCount) {
    Fixture f = fresh();
    LineLink link = line_link_empty(LineEolNone);
    expect_link_broken(&f, link, true, "rope child");
    drop(&f);
}
