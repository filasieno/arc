#include "line_node.hpp"
#include "line_node_store.hpp"
#include "segment_record.hpp"
#include "segment_record_store.hpp"
#include "text_node_hdl_pool.hpp"
#include "piecetable3/state.hpp"
#include "text_rec.hpp"
#include "text_rec_store.hpp"

#include <gtest/gtest.h>
#include <string.h>

using namespace piecetable3;

struct Fixture {
    ArcState* state;
};

static Fixture fresh() {
    Fixture f{};
    f.state = arc_state_create();
    EXPECT_NE(f.state, nullptr);
    return f;
}

static void drop(Fixture* f) {
    arc_state_destroy(f->state);
}

static TextDocumentSystem* sys_of(Fixture* f) {
    return &f->state->text;
}

static U8* body_of(Fixture* f, U32 self) {
    return segment_record_body(sys_of(f), self);
}

static TextRecId rec_with(ArcState* state, const char* text) {
    U32 n = (U32)strlen(text);
    TextRecId rec = text_rec_alloc(state, n);
    EXPECT_FALSE(text_rec_is_none(rec));
    EXPECT_EQ(text_rec_write(state, rec, 0, text, n), n);
    return rec;
}

static void expect_link_broken(Fixture* f, LineLink link, const char* msg) {
    char err[80];
    err[0] = 0;
    EXPECT_FALSE(line_link_check(sys_of(f), link, err, 80));
    EXPECT_STREQ(err, msg);
}

static void expect_tree_broken(Fixture* f, LineVecId root, const char* msg) {
    char err[80];
    err[0] = 0;
    TextNodeHdl hdl = segment_record_hdl(sys_of(f), root.v);
    EXPECT_FALSE(line_tree_check(sys_of(f), hdl, err, 80));
    EXPECT_STREQ(err, msg);
}

static LineVecId leaf2_empty(Fixture* f) {
    LineLink links[2] = {line_link_empty(LineEolLf), line_link_empty(LineEolNone)};
    return line_vec_leaf_from_links(sys_of(f), links, 2);
}

TEST(LineNodeCoverage, NullCheckRejectsMissingState) {
    Fixture f = fresh();
    char err[80];
    EXPECT_FALSE(line_tree_check(nullptr, text_node_hdl_none(), err, 80));
    EXPECT_FALSE(line_link_check(nullptr, line_link_empty(LineEolNone), err, 80));
    EXPECT_FALSE(line_rope_check(nullptr, LineRopeId{}, err, 80));
    EXPECT_FALSE(line_vec_check(nullptr, LineVecId{}, true, err, 80));
    drop(&f);
}

TEST(LineNodeCoverage, InvalidEmptyEolIsRejected) {
    EXPECT_EQ(line_eol_units(9), 0xffffffffu);
    EXPECT_TRUE(line_link_is_none(line_link_empty(9)));
}

TEST(LineNodeCoverage, EmptySizeMustBeZero) {
    Fixture f = fresh();
    LineLink link = line_link_empty(LineEolLf);
    link.size = 1;
    expect_link_broken(&f, link, "empty size");
    drop(&f);
}

TEST(LineNodeCoverage, EmptyUnitsMustMatchEnding) {
    Fixture f = fresh();
    LineLink link = line_link_empty(LineEolCrLf);
    link.code_point_size = 1;
    expect_link_broken(&f, link, "empty units");
    drop(&f);
}

TEST(LineNodeCoverage, LinkEolBitsStayInsideTwoBits) {
    LineLink link = line_link_make(7, LineRopeId{}, 0, 0);
    EXPECT_EQ(line_link_eol(link), LineEolCrLf);
}

TEST(LineNodeCoverage, SliceRejectsZeroSize) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abc");
    EXPECT_EQ(line_rope_from_slice(sys_of(&f), rec, 0, 0).v, 0u);
    drop(&f);
}

TEST(LineNodeCoverage, SliceRejectsSpanPastRecord) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abc");
    EXPECT_EQ(line_rope_from_slice(sys_of(&f), rec, 2, 3).v, 0u);
    drop(&f);
}

TEST(LineNodeCoverage, SliceRejectsNewlineBytes) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "a\nb");
    EXPECT_EQ(line_rope_from_slice(sys_of(&f), rec, 0, 3).v, 0u);
    drop(&f);
}

TEST(LineNodeCoverage, SliceRejectsCarriageReturnBytes) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "a\rb");
    EXPECT_EQ(line_rope_from_slice(sys_of(&f), rec, 0, 3).v, 0u);
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectSliceSizeZero) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abc");
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 3);
    SliceLink* links = segment_line_rope_leaf_links(body_of(&f, rope.v));
    links[0].size = 0;
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), rope, err, 80));
    EXPECT_STREQ(err, "slice size");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectSliceSpan) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abc");
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 3);
    SliceLink* links = segment_line_rope_leaf_links(body_of(&f, rope.v));
    links[0].off = 2;
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), rope, err, 80));
    EXPECT_STREQ(err, "slice span");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectSliceNewline) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "a\nb");
    SliceLink slice{};
    slice.rec = rec;
    slice.off = 0;
    slice.size = 3;
    LineRopeId rope = line_rope_leaf_create(sys_of(&f), 1, &slice, 1);
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), rope, err, 80));
    EXPECT_STREQ(err, "slice newline");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectLeafOccupancy) {
    Fixture f = fresh();
    LineVecId id = leaf2_empty(&f);
    segment_node_set_count(body_of(&f, id.v), 3);
    expect_tree_broken(&f, id, "occupancy");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectLeafUnitMismatch) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "ab");
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    LineLink links[2] = {line_link_make(LineEolNone, rope, 2, 2), line_link_empty(LineEolNone)};
    LineVecId id = line_vec_leaf_from_links(sys_of(&f), links, 2);
    LineLink* slot = segment_line_vec_leaf_links(body_of(&f, id.v));
    slot[0].code_point_size = 9;
    expect_tree_broken(&f, id, "link units");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectInnerOccupancyMin) {
    Fixture f = fresh();
    LineVecId kids[4] = {leaf2_empty(&f), leaf2_empty(&f), leaf2_empty(&f), leaf2_empty(&f)};
    LineVecId inner = line_vec_inner_create(sys_of(&f), 4, kids, 4, 0, 4, 8);
    LineVecId sibling_kids[4] = {leaf2_empty(&f), leaf2_empty(&f), leaf2_empty(&f), leaf2_empty(&f)};
    LineVecId sibling = line_vec_inner_create(sys_of(&f), 4, sibling_kids, 4, 0, 4, 8);
    LineVecId parent_kids[2] = {inner, sibling};
    LineVecId top = line_vec_inner_from_kids(sys_of(&f), parent_kids, 2);
    segment_node_set_count(body_of(&f, inner.v), 1);
    expect_tree_broken(&f, top, "occupancy min");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectInnerHeight) {
    Fixture f = fresh();
    LineVecId kids[2] = {leaf2_empty(&f), leaf2_empty(&f)};
    LineVecId root = line_vec_inner_from_kids(sys_of(&f), kids, 2);
    segment_line_vec_inner_set_height(body_of(&f, root.v), 9);
    expect_tree_broken(&f, root, "height");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectInnerUnits) {
    Fixture f = fresh();
    LineVecId kids[2] = {leaf2_empty(&f), leaf2_empty(&f)};
    LineVecId root = line_vec_inner_from_kids(sys_of(&f), kids, 2);
    segment_line_vec_inner_set_sums(body_of(&f, root.v), 0, 99, 4);
    expect_tree_broken(&f, root, "vec units");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectInnerLines) {
    Fixture f = fresh();
    LineVecId kids[2] = {leaf2_empty(&f), leaf2_empty(&f)};
    LineVecId root = line_vec_inner_from_kids(sys_of(&f), kids, 2);
    segment_line_vec_inner_set_sums(body_of(&f, root.v), 0, 2, 99);
    expect_tree_broken(&f, root, "vec lines");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectRopeInnerCount) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    LineRopeId a = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    LineRopeId b = line_rope_from_slice(sys_of(&f), rec, 2, 2);
    LineRopeId kids[2] = {a, b};
    LineRopeId inner = line_rope_inner_create(sys_of(&f), 2, kids, 2, 4, 4);
    segment_node_set_count(body_of(&f, inner.v), 1);
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), inner, err, 80));
    EXPECT_STREQ(err, "inner count");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectRopeUnbalanced) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    LineRopeId a = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    LineRopeId b = line_rope_from_slice(sys_of(&f), rec, 2, 2);
    LineRopeId c = line_rope_from_slice(sys_of(&f), rec, 4, 2);
    LineRopeId pair[2] = {a, b};
    LineRopeId inner = line_rope_inner_create(sys_of(&f), 2, pair, 2, 4, 4);
    LineRopeId kids[2] = {c, inner};
    LineRopeId root = line_rope_inner_create(sys_of(&f), 2, kids, 2, 6, 6);
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), root, err, 80));
    EXPECT_STREQ(err, "height");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectRopeInnerHeight) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    LineRopeId a = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    LineRopeId b = line_rope_from_slice(sys_of(&f), rec, 2, 2);
    LineRopeId kids[2] = {a, b};
    LineRopeId inner = line_rope_inner_create(sys_of(&f), 2, kids, 2, 4, 4);
    segment_line_rope_inner_set_height(body_of(&f, inner.v), 9);
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), inner, err, 80));
    EXPECT_STREQ(err, "height");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectRopeInnerSums) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    LineRopeId a = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    LineRopeId b = line_rope_from_slice(sys_of(&f), rec, 2, 2);
    LineRopeId kids[2] = {a, b};
    LineRopeId inner = line_rope_inner_create(sys_of(&f), 2, kids, 2, 4, 4);
    segment_line_rope_inner_set_sums(body_of(&f, inner.v), 1, 4);
    char err[80];
    EXPECT_FALSE(line_rope_check(sys_of(&f), inner, err, 80));
    EXPECT_STREQ(err, "inner sums");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectSelfHandle) {
    Fixture f = fresh();
    LineVecId id = leaf2_empty(&f);
    U8* body = body_of(&f, id.v);
    U8 self0 = body[-3];
    U8 self1 = body[-2];
    U8 self2 = body[-1];
    body[-3] = 0;
    body[-2] = 0;
    body[-1] = 0;
    expect_tree_broken(&f, id, "self");
    body[-3] = self0;
    body[-2] = self1;
    body[-1] = self2;
    drop(&f);
}

TEST(LineNodeCoverage, CreateRejectsSeventeenLinks) {
    Fixture f = fresh();
    LineLink links[17];
    for (U32 i = 0; i < 17u; i++) links[i] = line_link_empty(LineEolNone);
    EXPECT_EQ(line_vec_leaf_from_links(sys_of(&f), links, 17).v, 0u);
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectStampMismatch) {
    Fixture f = fresh();
    LineVecId id = leaf2_empty(&f);
    segment_node_set_version(body_of(&f, id.v), 9);
    expect_tree_broken(&f, id, "stamp");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectUnusedLeafLink) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId id = line_vec_leaf_create(sys_of(&f), 2, links, 1);
    LineLink* slot = segment_line_vec_leaf_links(body_of(&f, id.v));
    slot[1] = line_link_empty(LineEolLf);
    expect_tree_broken(&f, id, "unused link");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectInnerSize) {
    Fixture f = fresh();
    LineVecId kids[2] = {leaf2_empty(&f), leaf2_empty(&f)};
    LineVecId root = line_vec_inner_from_kids(sys_of(&f), kids, 2);
    segment_line_vec_inner_set_sums(body_of(&f, root.v), 99, 2, 4);
    expect_tree_broken(&f, root, "vec size");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectEmptyInnerSums) {
    Fixture f = fresh();
    LineVecId id = line_vec_inner_create(sys_of(&f), 2, nullptr, 0, 1, 0, 0);
    char err[80];
    EXPECT_FALSE(line_vec_check(sys_of(&f), id, true, err, 80));
    EXPECT_STREQ(err, "empty sums");
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectZeroVersion) {
    Fixture f = fresh();
    LineVecId id = leaf2_empty(&f);
    U32 version = segment_node_version(body_of(&f, id.v));
    segment_node_set_version(body_of(&f, id.v), 0);
    expect_tree_broken(&f, id, "version");
    segment_node_set_version(body_of(&f, id.v), version);
    drop(&f);
}

TEST(LineNodeCoverage, InvariantsDetectLineUnitsIncludeEnding) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "ab");
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 2);
    LineLink link = line_link_make(LineEolLf, rope, 2, 2);
    expect_link_broken(&f, link, "link units");
    drop(&f);
}
