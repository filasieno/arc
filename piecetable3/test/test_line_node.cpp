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

static void check_ok(Fixture* f, LineVecId root) {
    char err[80];
    err[0] = 'x';
    TextNodeHdl hdl = segment_record_hdl(sys_of(f), root.v);
    EXPECT_TRUE(line_tree_check(sys_of(f), hdl, err, 80)) << err;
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
    EXPECT_EQ(line_link_eol(link), LineEolNone);
    EXPECT_EQ(line_link_code_point_size(link), 0u);
    EXPECT_EQ(line_link_rope(link).v, 0u);
    EXPECT_EQ(line_eol_units(LineEolNone), 0u);
}

TEST(LineLink, EmptyLfHasOneUnit) {
    LineLink link = line_link_empty(LineEolLf);
    EXPECT_EQ(line_link_eol(link), LineEolLf);
    EXPECT_EQ(line_link_code_point_size(link), 1u);
    EXPECT_EQ(line_link_rope(link).v, 0u);
}

TEST(LineLink, EmptyCrHasOneUnit) {
    LineLink link = line_link_empty(LineEolCr);
    EXPECT_EQ(line_link_eol(link), LineEolCr);
    EXPECT_EQ(line_link_code_point_size(link), 1u);
}

TEST(LineLink, EmptyCrLfHasTwoUnits) {
    LineLink link = line_link_empty(LineEolCrLf);
    EXPECT_EQ(line_link_eol(link), LineEolCrLf);
    EXPECT_EQ(line_link_code_point_size(link), 2u);
}

TEST(LineLink, EmptyLinksPassCheck) {
    Fixture f = fresh();
    char err[80];
    EXPECT_TRUE(line_link_check(sys_of(&f), line_link_empty(LineEolNone), err, 80)) << err;
    EXPECT_TRUE(line_link_check(sys_of(&f), line_link_empty(LineEolLf), err, 80)) << err;
    EXPECT_TRUE(line_link_check(sys_of(&f), line_link_empty(LineEolCr), err, 80)) << err;
    EXPECT_TRUE(line_link_check(sys_of(&f), line_link_empty(LineEolCrLf), err, 80)) << err;
    drop(&f);
}

TEST(LineRopeLeaf, CreateStoresRecordOffsetAndSize) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdef");
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 1, 3);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(text_node_hdl_kind(sys_of(&f), segment_record_hdl(sys_of(&f), rope.v)), SegmentRecordSealedLine);
    EXPECT_EQ(line_rope_size(sys_of(&f), rope), 3u);
    EXPECT_EQ(line_rope_code_point_size(sys_of(&f), rope), 3u);
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), rope, err, 80)) << err;
    LineLink link = line_link_make(LineEolLf, rope, 3, 4);
    EXPECT_TRUE(line_link_check(sys_of(&f), link, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, TrimSliceOnCodePointBoundaryKeepsMeasures) {
    Fixture f = fresh();
    const char text[] = "a\xF0\x90\x90\x80" "b";
    TextRecId rec = rec_with(f.state, text);
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 6);
    ASSERT_NE(rope.v, 0u);
    LineRopeId next = line_rope_delete(sys_of(&f), rope, 1, 4);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_rope_size(sys_of(&f), next), 2u);
    EXPECT_EQ(line_rope_code_point_size(sys_of(&f), next), 2u);
    SliceLink got[4];
    U32 n = line_rope_collect(sys_of(&f), next, got, 4);
    ASSERT_GE(n, 1u);
    U32 size = 0;
    U32 units = 0;
    for (U32 i = 0; i < n; i++) {
        size += got[i].size;
        units += got[i].code_point_size;
    }
    EXPECT_EQ(size, 2u);
    EXPECT_EQ(units, 2u);
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), next, err, 80)) << err;
    drop(&f);
}

TEST(LineRopeLeaf, SliceStoresCodePointSize) {
    Fixture f = fresh();
    const char text[] = "a\xF0\x90\x90\x80" "b";
    TextRecId rec = rec_with(f.state, text);
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 6);
    ASSERT_NE(rope.v, 0u);
    SliceLink got{};
    U32 count = 0;
    ASSERT_TRUE(line_rope_leaf_read(sys_of(&f), rope, &got, 1, &count));
    EXPECT_EQ(count, 1u);
    EXPECT_EQ(got.size, 6u);
    EXPECT_EQ(got.code_point_size, 4u);
    EXPECT_EQ(line_rope_size(sys_of(&f), rope), 6u);
    EXPECT_EQ(line_rope_code_point_size(sys_of(&f), rope), 4u);
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), rope, err, 80)) << err;
    drop(&f);
}

TEST(LineRopeLeaf, TwoSlicesMakeLeafTwo) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    SliceLink links[2];
    links[0].rec = rec;
    links[0].off = 0;
    links[0].size = 2;
    links[1].rec = rec;
    links[1].off = 2;
    links[1].size = 2;
    LineRopeId rope = line_rope_leaf_create(sys_of(&f), 2, links, 2);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(text_node_hdl_kind(sys_of(&f), segment_record_hdl(sys_of(&f), rope.v)), SegmentRecordLineRopeLeaf2);
    EXPECT_EQ(line_rope_size(sys_of(&f), rope), 4u);
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), rope, err, 80)) << err;
    drop(&f);
}

TEST(LineRopeInner, TwoLeavesMakeInnerTwo) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    LineRopeId leaves[2];
    leaves[0] = line_rope_from_slice(sys_of(&f), rec, 0, 4);
    leaves[1] = line_rope_from_slice(sys_of(&f), rec, 4, 4);
    LineRopeId inner = line_rope_inner_create(sys_of(&f), 2, leaves, 2, 8, 8);
    ASSERT_NE(inner.v, 0u);
    EXPECT_EQ(text_node_hdl_kind(sys_of(&f), segment_record_hdl(sys_of(&f), inner.v)), SegmentRecordLineRopeInner2);
    EXPECT_EQ(line_rope_code_point_size(sys_of(&f), inner), 8u);
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), inner, err, 80)) << err;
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
    LineVecId id = line_vec_leaf_from_links(sys_of(&f), links, 4);
    ASSERT_NE(id.v, 0u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), id), 4);
    EXPECT_EQ(line_vec_count(sys_of(&f), id), 4u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), id), 4u);
    EXPECT_EQ(line_vec_code_point_size(sys_of(&f), id), 4u);
    check_ok(&f, id);
    drop(&f);
}

TEST(LineVec8Node, CountFiveSelectsClassEight) {
    Fixture f = fresh();
    LineLink links[5];
    for (U32 i = 0; i < 5u; i++) links[i] = line_link_empty(LineEolLf);
    LineVecId id = line_vec_leaf_from_links(sys_of(&f), links, 5);
    ASSERT_NE(id.v, 0u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), id), 8);
    EXPECT_EQ(text_node_hdl_bytes(sys_of(&f), segment_record_hdl(sys_of(&f), id.v)), kLineVecLeafBody8 + 8u);
    check_ok(&f, id);
    drop(&f);
}

TEST(LineVec16Node, CountNineSelectsClassSixteen) {
    Fixture f = fresh();
    LineLink links[9];
    for (U32 i = 0; i < 9u; i++) links[i] = line_link_empty(LineEolCr);
    LineVecId id = line_vec_leaf_from_links(sys_of(&f), links, 9);
    ASSERT_NE(id.v, 0u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), id), 16);
    EXPECT_EQ(text_node_hdl_bytes(sys_of(&f), segment_record_hdl(sys_of(&f), id.v)), kLineVecLeafBody16 + 8u);
    check_ok(&f, id);
    drop(&f);
}

TEST(LineVecLeaf, LeafHeightIsZero) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolLf), line_link_empty(LineEolNone)};
    LineVecId id = line_vec_leaf_from_links(sys_of(&f), links, 2);
    ASSERT_NE(id.v, 0u);
    EXPECT_EQ(line_vec_height(sys_of(&f), id), 0u);
    drop(&f);
}

TEST(LineVecInner, ParentStoresHeightOverLeaves) {
    Fixture f = fresh();
    LineLink a[2] = {line_link_empty(LineEolLf), line_link_empty(LineEolNone)};
    LineLink b[2] = {line_link_empty(LineEolCr), line_link_empty(LineEolCrLf)};
    LineVecId kids[2] = {line_vec_leaf_from_links(sys_of(&f), a, 2), line_vec_leaf_from_links(sys_of(&f), b, 2)};
    LineVecId root = line_vec_inner_from_kids(sys_of(&f), kids, 2);
    ASSERT_NE(root.v, 0u);
    EXPECT_EQ(line_vec_height(sys_of(&f), root), 1u);
    check_ok(&f, root);
    drop(&f);
}

TEST(LineVecInner, ParentStoresHeightOverInnerChildren) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolLf), line_link_empty(LineEolNone)};
    LineVecId left_kids[2] = {line_vec_leaf_from_links(sys_of(&f), links, 2), line_vec_leaf_from_links(sys_of(&f), links, 2)};
    LineVecId right_kids[2] = {line_vec_leaf_from_links(sys_of(&f), links, 2), line_vec_leaf_from_links(sys_of(&f), links, 2)};
    LineVecId kids[2] = {line_vec_inner_from_kids(sys_of(&f), left_kids, 2), line_vec_inner_from_kids(sys_of(&f), right_kids, 2)};
    LineVecId root = line_vec_inner_from_kids(sys_of(&f), kids, 2);
    ASSERT_NE(root.v, 0u);
    EXPECT_EQ(line_vec_height(sys_of(&f), root), 2u);
    check_ok(&f, root);
    drop(&f);
}

TEST(LineRopeLeaf, LeafHeightIsZero) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 4);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(line_rope_height(sys_of(&f), rope), 0u);
    drop(&f);
}

TEST(LineRopeInner, ParentStoresHeightOverLeaves) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    LineRopeId kids[2] = {line_rope_from_slice(sys_of(&f), rec, 0, 2), line_rope_from_slice(sys_of(&f), rec, 2, 2)};
    LineRopeId rope = line_rope_inner_create(sys_of(&f), 2, kids, 2, 4, 4);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(line_rope_height(sys_of(&f), rope), 1u);
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), rope, err, 80)) << err;
    drop(&f);
}

TEST(LineVecInner, ParentSumsChildLeaves) {
    Fixture f = fresh();
    LineLink a[2] = {line_link_empty(LineEolLf), line_link_empty(LineEolNone)};
    LineLink b[2] = {line_link_empty(LineEolCr), line_link_empty(LineEolCrLf)};
    LineVecId left = line_vec_leaf_from_links(sys_of(&f), a, 2);
    LineVecId right = line_vec_leaf_from_links(sys_of(&f), b, 2);
    LineVecId kids[2] = {left, right};
    LineVecId root = line_vec_inner_from_kids(sys_of(&f), kids, 2);
    ASSERT_NE(root.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), root), 4u);
    EXPECT_EQ(line_vec_code_point_size(sys_of(&f), root), 4u);
    check_ok(&f, root);
    drop(&f);
}

TEST(LineVec4Node, MixedEmptyAndRopeLines) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "slice-bytes");
    LineRopeId slice = line_rope_from_slice(sys_of(&f), rec, 0, 5);
    LineRopeId hi = line_rope_from_slice(sys_of(&f), rec, 5, 2);
    LineRopeId s0 = line_rope_from_slice(sys_of(&f), rec, 7, 1);
    LineRopeId s1 = line_rope_from_slice(sys_of(&f), rec, 8, 3);
    LineRopeId kids[2] = {s0, s1};
    LineRopeId rope = line_rope_inner_create(sys_of(&f), 2, kids, 2, 4, 4);
    LineLink links[4] = {
        line_link_empty(LineEolLf),
        line_link_make(LineEolLf, slice, 5, 6),
        line_link_make(LineEolCr, hi, 2, 3),
        line_link_make(LineEolCrLf, rope, 4, 6),
    };
    LineVecId root = line_vec_leaf_from_links(sys_of(&f), links, 4);
    ASSERT_NE(root.v, 0u);
    check_ok(&f, root);
    drop(&f);
}

TEST(LineVecLeaf, EmptyLeafStoresZeroCountAndVersion) {
    Fixture f = fresh();
    LineVecId id = line_vec_leaf_create(sys_of(&f), 2, nullptr, 0);
    ASSERT_NE(id.v, 0u);
    U8* body = segment_record_body(sys_of(&f), id.v);
    EXPECT_EQ(segment_node_count(body), 0u);
    EXPECT_NE(segment_node_version(body), 0u);
    LineLink got[2];
    U32 count = 9;
    ASSERT_TRUE(line_vec_leaf_read(sys_of(&f), id, got, 2, &count));
    EXPECT_EQ(count, 0u);
    char err[80];
    EXPECT_TRUE(line_vec_check(sys_of(&f), id, true, err, 80)) << err;
    ASSERT_TRUE(line_vec_leaf_delete(sys_of(&f), id));
    drop(&f);
}

TEST(LineRopeLeaf, EmptyLeafStoresZeroCountAndVersion) {
    Fixture f = fresh();
    LineRopeId id = line_rope_leaf_create(sys_of(&f), 1, nullptr, 0);
    ASSERT_NE(id.v, 0u);
    U8* body = segment_record_body(sys_of(&f), id.v);
    EXPECT_EQ(segment_node_count(body), 0u);
    EXPECT_NE(segment_node_version(body), 0u);
    EXPECT_EQ(line_rope_size(sys_of(&f), id), 0u);
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), id, err, 80)) << err;
    ASSERT_TRUE(line_rope_leaf_delete(sys_of(&f), id));
    drop(&f);
}

TEST(LineVecInner, EmptyInnerStoresZeroSumsAndVersion) {
    Fixture f = fresh();
    LineVecId id = line_vec_inner_create(sys_of(&f), 2, nullptr, 0, 0, 0, 0);
    ASSERT_NE(id.v, 0u);
    U8* body = segment_record_body(sys_of(&f), id.v);
    EXPECT_EQ(segment_node_count(body), 0u);
    EXPECT_NE(segment_node_version(body), 0u);
    char err[80];
    EXPECT_TRUE(line_vec_check(sys_of(&f), id, true, err, 80)) << err;
    ASSERT_TRUE(line_vec_inner_delete(sys_of(&f), id));
    drop(&f);
}

TEST(LineRopeInner, EmptyInnerStoresZeroSumsAndVersion) {
    Fixture f = fresh();
    LineRopeId id = line_rope_inner_create(sys_of(&f), 2, nullptr, 0, 0, 0);
    ASSERT_NE(id.v, 0u);
    U8* body = segment_record_body(sys_of(&f), id.v);
    EXPECT_EQ(segment_node_count(body), 0u);
    EXPECT_NE(segment_node_version(body), 0u);
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), id, err, 80)) << err;
    ASSERT_TRUE(line_rope_inner_delete(sys_of(&f), id));
    drop(&f);
}

TEST(LineVec, BuildAcceptsPastOldMaxLines) {
    Fixture f = fresh();
    LineLink links[16385];
    for (U32 i = 0; i < 16385u; i++) links[i] = line_link_empty(i + 1u == 16385u ? LineEolNone : LineEolLf);
    LineVecId id = line_vec_build(sys_of(&f), links, 16385);
    ASSERT_NE(id.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), id), 16385u);
    check_ok(&f, id);
    drop(&f);
}

TEST(LineVec, BuildSeventeenLinesMakesInnerRoot) {
    Fixture f = fresh();
    LineLink links[17];
    for (U32 i = 0; i < 17u; i++) links[i] = line_link_empty(i == 16u ? LineEolNone : LineEolLf);
    LineVecId id = line_vec_build(sys_of(&f), links, 17);
    ASSERT_NE(id.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), id), 17u);
    EXPECT_EQ(line_vec_code_point_size(sys_of(&f), id), 16u);
    LineLink got{};
    U32 start = 0;
    ASSERT_TRUE(line_vec_line_at(sys_of(&f), id, 16, &got, &start));
    EXPECT_EQ(start, 16u);
    EXPECT_EQ(line_link_eol(got), LineEolNone);
    check_ok(&f, id);
    drop(&f);
}

TEST(LineVec, BasicLeafHoldsEightLines) {
    Fixture f = fresh();
    LineLink links[8];
    for (U32 i = 0; i < 8u; i++) links[i] = line_link_empty(i == 7u ? LineEolNone : LineEolLf);
    LineVecId id = line_vec_build(sys_of(&f), links, 8);
    ASSERT_NE(id.v, 0u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), id), 8);
    EXPECT_EQ(line_vec_lines(sys_of(&f), id), 8u);
    EXPECT_EQ(line_vec_code_point_size(sys_of(&f), id), 7u);
    LineLink got{};
    U32 start = 0;
    ASSERT_TRUE(line_vec_line_at(sys_of(&f), id, 7, &got, &start));
    EXPECT_EQ(start, 7u);
    EXPECT_EQ(line_link_eol(got), LineEolNone);
    check_ok(&f, id);
    drop(&f);
}

TEST(LineVec, SplitAndConcatRestoresLineCount) {
    Fixture f = fresh();
    LineLink links[8];
    for (U32 i = 0; i < 8u; i++) links[i] = line_link_empty(LineEolCr);
    LineVecId id = line_vec_build(sys_of(&f), links, 8);
    LineVecId left{};
    LineVecId right{};
    ASSERT_TRUE(line_vec_split(sys_of(&f), id, 3, &left, &right));
    EXPECT_EQ(line_vec_lines(sys_of(&f), left), 3u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), right), 5u);
    LineVecId joined = line_vec_concat(sys_of(&f), left, right);
    ASSERT_NE(joined.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), joined), 8u);
    check_ok(&f, joined);
    drop(&f);
}

TEST(LineVec, ReplaceSpanInsertsAndDeletesLines) {
    Fixture f = fresh();
    LineLink links[4] = {
        line_link_empty(LineEolLf),
        line_link_empty(LineEolLf),
        line_link_empty(LineEolLf),
        line_link_empty(LineEolNone),
    };
    LineVecId id = line_vec_build(sys_of(&f), links, 4);
    LineLink add[2] = {line_link_empty(LineEolCr), line_link_empty(LineEolCrLf)};
    LineVecId grown = line_vec_replace_span(sys_of(&f), id, 1, 1, add, 2);
    ASSERT_NE(grown.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), grown), 5u);
    LineVecId shrunk = line_vec_replace_span(sys_of(&f), grown, 1, 2, nullptr, 0);
    ASSERT_NE(shrunk.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), shrunk), 3u);
    check_ok(&f, shrunk);
    drop(&f);
}

TEST(LineVec, ConcatTwoLeavesKeepsSixteenLines) {
    Fixture f = fresh();
    LineLink left_links[8];
    LineLink right_links[8];
    for (U32 i = 0; i < 8u; i++) left_links[i] = line_link_empty(LineEolCr);
    for (U32 i = 0; i < 8u; i++) right_links[i] = line_link_empty(LineEolLf);
    LineVecId left = line_vec_build(sys_of(&f), left_links, 8);
    LineVecId right = line_vec_build(sys_of(&f), right_links, 8);
    LineVecId joined = line_vec_concat(sys_of(&f), left, right);
    ASSERT_NE(joined.v, 0u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), joined), 16);
    EXPECT_EQ(line_vec_lines(sys_of(&f), joined), 16u);
    check_ok(&f, joined);
    drop(&f);
}

TEST(LineVec, CollectAndLineOfUnitsWalkLeaf) {
    Fixture f = fresh();
    LineLink links[8];
    for (U32 i = 0; i < 8u; i++) links[i] = line_link_empty(LineEolLf);
    LineVecId id = line_vec_build(sys_of(&f), links, 8);
    LineLink got[8];
    EXPECT_EQ(line_vec_collect(sys_of(&f), id, got, 8), 8u);
    U32 start = 99;
    EXPECT_EQ(line_vec_line_of_units(sys_of(&f), id, 5, &start), 5u);
    EXPECT_EQ(start, 5u);
    drop(&f);
}

TEST(LineVec, ReplaceSpanOnLeafInsertsLine) {
    Fixture f = fresh();
    LineLink links[8];
    for (U32 i = 0; i < 8u; i++) links[i] = line_link_empty(LineEolLf);
    LineVecId id = line_vec_build(sys_of(&f), links, 8);
    LineLink add = line_link_empty(LineEolCr);
    LineVecId next = line_vec_replace_span(sys_of(&f), id, 3, 3, &add, 1);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 8u);
    LineLink got{};
    ASSERT_TRUE(line_vec_line_at(sys_of(&f), next, 3, &got, nullptr));
    EXPECT_EQ(line_link_eol(got), LineEolCr);
    check_ok(&f, next);
    drop(&f);
}

TEST(LineRope, BuildRejectsEmptySliceList) {
    Fixture f = fresh();
    EXPECT_EQ(line_rope_build(sys_of(&f), nullptr, 0).v, 0u);
    EXPECT_EQ(line_rope_collect(sys_of(&f), LineRopeId{}, nullptr, 0), 0u);
    EXPECT_EQ(line_rope_read(sys_of(&f), LineRopeId{}, 0, nullptr, 0), 0u);
    drop(&f);
}

TEST(LineRope, BuildFromFourSlicesMakesInner) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    SliceLink slices[4];
    for (U32 i = 0; i < 4u; i++) {
        slices[i].rec = rec;
        slices[i].off = i * 2u;
        slices[i].size = 2;
    }
    LineRopeId rope = line_rope_build(sys_of(&f), slices, 4);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(line_rope_size(sys_of(&f), rope), 8u);
    U8 buf[8];
    EXPECT_EQ(line_rope_read(sys_of(&f), rope, 0, buf, 8), 8u);
    EXPECT_EQ(buf[0], (U8)'a');
    EXPECT_EQ(buf[7], (U8)'h');
    SliceLink got[8];
    EXPECT_EQ(line_rope_collect(sys_of(&f), rope, got, 8), 4u);
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), rope, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, InsertSecondSliceLeavesSealedLine) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    SliceLink first{};
    first.rec = rec;
    first.off = 0;
    first.size = 2;
    LineRopeId rope = line_rope_insert(sys_of(&f), LineRopeId{}, 0, first);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(text_node_hdl_kind(sys_of(&f), segment_record_hdl(sys_of(&f), rope.v)), SegmentRecordSealedLine);
    SliceLink second{};
    second.rec = rec;
    second.off = 2;
    second.size = 2;
    rope = line_rope_insert(sys_of(&f), rope, 2, second);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(text_node_hdl_kind(sys_of(&f), segment_record_hdl(sys_of(&f), rope.v)), SegmentRecordLineRopeLeaf2);
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), rope, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, DeleteToOneSliceCollapsesToSealedLine) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    SliceLink first{};
    first.rec = rec;
    first.off = 0;
    first.size = 2;
    LineRopeId rope = line_rope_insert(sys_of(&f), LineRopeId{}, 0, first);
    SliceLink second{};
    second.rec = rec;
    second.off = 2;
    second.size = 2;
    rope = line_rope_insert(sys_of(&f), rope, 2, second);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(text_node_hdl_kind(sys_of(&f), segment_record_hdl(sys_of(&f), rope.v)), SegmentRecordLineRopeLeaf2);
    LineRopeId next = line_rope_delete(sys_of(&f), rope, 2, 2);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(text_node_hdl_kind(sys_of(&f), segment_record_hdl(sys_of(&f), next.v)), SegmentRecordSealedLine);
    EXPECT_EQ(line_rope_size(sys_of(&f), next), 2u);
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), next, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, InsertPastThreeSlicesMakesInner) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    LineRopeId rope{};
    for (U32 i = 0; i < 4u; i++) {
        SliceLink slice{};
        slice.rec = rec;
        slice.off = i * 2u;
        slice.size = 2;
        rope = line_rope_insert(sys_of(&f), rope, line_rope_size(sys_of(&f), rope), slice);
        ASSERT_NE(rope.v, 0u);
        char err[80];
        EXPECT_TRUE(line_rope_check(sys_of(&f), rope, err, 80)) << err;
    }
    EXPECT_EQ(text_node_hdl_kind(sys_of(&f), segment_record_hdl(sys_of(&f), rope.v)), SegmentRecordLineRopeInner2);
    EXPECT_EQ(line_rope_size(sys_of(&f), rope), 8u);
    U8 buf[8];
    EXPECT_EQ(line_rope_read(sys_of(&f), rope, 0, buf, 8), 8u);
    EXPECT_EQ(buf[0], (U8)'a');
    EXPECT_EQ(buf[7], (U8)'h');
    drop(&f);
}

TEST(LineRope, InsertInMiddleKeepsTwoThreeInvariants) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefghij");
    SliceLink first{};
    first.rec = rec;
    first.off = 0;
    first.size = 4;
    LineRopeId rope = line_rope_insert(sys_of(&f), LineRopeId{}, 0, first);
    SliceLink mid{};
    mid.rec = rec;
    mid.off = 4;
    mid.size = 2;
    rope = line_rope_insert(sys_of(&f), rope, 2, mid);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(line_rope_size(sys_of(&f), rope), 6u);
    U8 buf[6];
    EXPECT_EQ(line_rope_read(sys_of(&f), rope, 0, buf, 6), 6u);
    EXPECT_EQ(buf[0], (U8)'a');
    EXPECT_EQ(buf[2], (U8)'e');
    EXPECT_EQ(buf[4], (U8)'c');
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), rope, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, DeleteRangeKeepsTwoThreeInvariants) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    LineRopeId rope{};
    for (U32 i = 0; i < 4u; i++) {
        SliceLink slice{};
        slice.rec = rec;
        slice.off = i * 2u;
        slice.size = 2;
        rope = line_rope_insert(sys_of(&f), rope, line_rope_size(sys_of(&f), rope), slice);
    }
    LineRopeId next = line_rope_delete(sys_of(&f), rope, 2, 4);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_rope_size(sys_of(&f), next), 4u);
    U8 buf[4];
    EXPECT_EQ(line_rope_read(sys_of(&f), next, 0, buf, 4), 4u);
    EXPECT_EQ(buf[0], (U8)'a');
    EXPECT_EQ(buf[1], (U8)'b');
    EXPECT_EQ(buf[2], (U8)'g');
    EXPECT_EQ(buf[3], (U8)'h');
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), next, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, InsertAtSliceStartBoundary) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    SliceLink first{};
    first.rec = rec;
    first.off = 0;
    first.size = 4;
    LineRopeId rope = line_rope_insert(sys_of(&f), LineRopeId{}, 0, first);
    SliceLink head{};
    head.rec = rec;
    head.off = 4;
    head.size = 2;
    rope = line_rope_insert(sys_of(&f), rope, 0, head);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(line_rope_size(sys_of(&f), rope), 6u);
    U8 buf[6];
    EXPECT_EQ(line_rope_read(sys_of(&f), rope, 0, buf, 6), 6u);
    EXPECT_EQ(buf[0], (U8)'e');
    EXPECT_EQ(buf[1], (U8)'f');
    EXPECT_EQ(buf[2], (U8)'a');
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), rope, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, InsertAtInternalSliceBoundary) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    LineRopeId rope{};
    for (U32 i = 0; i < 3u; i++) {
        SliceLink slice{};
        slice.rec = rec;
        slice.off = i * 2u;
        slice.size = 2;
        rope = line_rope_insert(sys_of(&f), rope, line_rope_size(sys_of(&f), rope), slice);
    }
    SliceLink mid{};
    mid.rec = rec;
    mid.off = 6;
    mid.size = 2;
    rope = line_rope_insert(sys_of(&f), rope, 2, mid);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(line_rope_size(sys_of(&f), rope), 8u);
    U8 buf[8];
    EXPECT_EQ(line_rope_read(sys_of(&f), rope, 0, buf, 8), 8u);
    EXPECT_EQ(buf[0], (U8)'a');
    EXPECT_EQ(buf[2], (U8)'g');
    EXPECT_EQ(buf[4], (U8)'c');
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), rope, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, DeleteKeepsSlicePrefix) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    SliceLink slice{};
    slice.rec = rec;
    slice.off = 0;
    slice.size = 8;
    LineRopeId rope = line_rope_insert(sys_of(&f), LineRopeId{}, 0, slice);
    LineRopeId next = line_rope_delete(sys_of(&f), rope, 3, 5);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_rope_size(sys_of(&f), next), 3u);
    U8 buf[3];
    EXPECT_EQ(line_rope_read(sys_of(&f), next, 0, buf, 3), 3u);
    EXPECT_EQ(buf[0], (U8)'a');
    EXPECT_EQ(buf[1], (U8)'b');
    EXPECT_EQ(buf[2], (U8)'c');
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), next, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, DeleteKeepsSliceSuffix) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    SliceLink slice{};
    slice.rec = rec;
    slice.off = 0;
    slice.size = 8;
    LineRopeId rope = line_rope_insert(sys_of(&f), LineRopeId{}, 0, slice);
    LineRopeId next = line_rope_delete(sys_of(&f), rope, 0, 3);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_rope_size(sys_of(&f), next), 5u);
    U8 buf[5];
    EXPECT_EQ(line_rope_read(sys_of(&f), next, 0, buf, 5), 5u);
    EXPECT_EQ(buf[0], (U8)'d');
    EXPECT_EQ(buf[4], (U8)'h');
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), next, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, InsertAtLeafEndAppendsSlice) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    SliceLink first{};
    first.rec = rec;
    first.off = 0;
    first.size = 4;
    LineRopeId rope = line_rope_insert(sys_of(&f), LineRopeId{}, 0, first);
    SliceLink tail{};
    tail.rec = rec;
    tail.off = 4;
    tail.size = 4;
    rope = line_rope_insert(sys_of(&f), rope, 4, tail);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(line_rope_size(sys_of(&f), rope), 8u);
    U8 buf[8];
    EXPECT_EQ(line_rope_read(sys_of(&f), rope, 0, buf, 8), 8u);
    EXPECT_EQ(buf[0], (U8)'a');
    EXPECT_EQ(buf[7], (U8)'h');
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), rope, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, InsertSplitsInnerWhenLeafOverflows) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefghijklmnop");
    LineRopeId rope{};
    for (U32 i = 0; i < 7u; i++) {
        SliceLink slice{};
        slice.rec = rec;
        slice.off = i * 2u;
        slice.size = 2;
        rope = line_rope_insert(sys_of(&f), rope, line_rope_size(sys_of(&f), rope), slice);
        ASSERT_NE(rope.v, 0u);
        char err[80];
        EXPECT_TRUE(line_rope_check(sys_of(&f), rope, err, 80)) << err;
    }
    EXPECT_EQ(line_rope_size(sys_of(&f), rope), 14u);
    U8 buf[14];
    EXPECT_EQ(line_rope_read(sys_of(&f), rope, 0, buf, 14), 14u);
    EXPECT_EQ(buf[0], (U8)'a');
    EXPECT_EQ(buf[13], (U8)'n');
    drop(&f);
}

TEST(LineRope, ReadFromMiddleOfSlice) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    LineRopeId rope{};
    for (U32 i = 0; i < 4u; i++) {
        SliceLink slice{};
        slice.rec = rec;
        slice.off = i * 2u;
        slice.size = 2;
        rope = line_rope_insert(sys_of(&f), rope, line_rope_size(sys_of(&f), rope), slice);
    }
    U8 buf[3];
    EXPECT_EQ(line_rope_read(sys_of(&f), rope, 3, buf, 3), 3u);
    EXPECT_EQ(buf[0], (U8)'d');
    EXPECT_EQ(buf[1], (U8)'e');
    EXPECT_EQ(buf[2], (U8)'f');
    EXPECT_EQ(line_rope_read(sys_of(&f), rope, 8, buf, 3), 0u);
    drop(&f);
}

TEST(LineRope, CollectHonorsSmallCap) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    LineRopeId rope{};
    for (U32 i = 0; i < 4u; i++) {
        SliceLink slice{};
        slice.rec = rec;
        slice.off = i * 2u;
        slice.size = 2;
        rope = line_rope_insert(sys_of(&f), rope, line_rope_size(sys_of(&f), rope), slice);
    }
    SliceLink got[1];
    EXPECT_EQ(line_rope_collect(sys_of(&f), rope, got, 1), 4u);
    EXPECT_EQ(got[0].size, 2u);
    drop(&f);
}

TEST(LineRope, DeleteZeroLengthKeepsRope) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    SliceLink slice{};
    slice.rec = rec;
    slice.off = 0;
    slice.size = 4;
    LineRopeId rope = line_rope_insert(sys_of(&f), LineRopeId{}, 0, slice);
    LineRopeId next = line_rope_delete(sys_of(&f), rope, 1, 0);
    EXPECT_EQ(next.v, rope.v);
    drop(&f);
}

TEST(LineRope, DeleteEntireRopeReturnsNone) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    SliceLink slice{};
    slice.rec = rec;
    slice.off = 0;
    slice.size = 4;
    LineRopeId rope = line_rope_insert(sys_of(&f), LineRopeId{}, 0, slice);
    EXPECT_EQ(line_rope_delete(sys_of(&f), rope, 0, 4).v, 0u);
    drop(&f);
}

TEST(LineRope, InsertKeepsUnchangedSliceMeasures) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    LineRopeId rope{};
    for (U32 i = 0; i < 4u; i++) {
        SliceLink slice{};
        slice.rec = rec;
        slice.off = i * 2u;
        slice.size = 2;
        rope = line_rope_insert(sys_of(&f), rope, line_rope_size(sys_of(&f), rope), slice);
    }
    TextRecId ins = rec_with(f.state, "XY");
    SliceLink mid{};
    mid.rec = ins;
    mid.off = 0;
    mid.size = 2;
    LineRopeId next = line_rope_insert(sys_of(&f), rope, 2, mid);
    ASSERT_NE(next.v, 0u);
    SliceLink got[8];
    U32 n = line_rope_collect(sys_of(&f), next, got, 8);
    ASSERT_EQ(n, 5u);
    EXPECT_EQ(got[0].rec.v, rec.v);
    EXPECT_EQ(got[0].off, 0u);
    EXPECT_EQ(got[0].size, 2u);
    EXPECT_EQ(got[0].code_point_size, 2u);
    EXPECT_EQ(got[1].rec.v, ins.v);
    EXPECT_EQ(got[4].rec.v, rec.v);
    EXPECT_EQ(got[4].off, 6u);
    EXPECT_EQ(got[4].size, 2u);
    EXPECT_EQ(got[4].code_point_size, 2u);
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), next, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, SealedLineSplitOnInsert) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    SliceLink slice{};
    slice.rec = rec;
    slice.off = 0;
    slice.size = 8;
    LineRopeId rope = line_rope_insert(sys_of(&f), LineRopeId{}, 0, slice);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(text_node_hdl_kind(sys_of(&f), segment_record_hdl(sys_of(&f), rope.v)), SegmentRecordSealedLine);
    TextRecId ins = rec_with(f.state, "XY");
    SliceLink mid{};
    mid.rec = ins;
    mid.off = 0;
    mid.size = 2;
    LineRopeId next = line_rope_insert(sys_of(&f), rope, 3, mid);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(text_node_hdl_kind(sys_of(&f), segment_record_hdl(sys_of(&f), next.v)), SegmentRecordLineRopeLeaf3);
    SliceLink got[4];
    ASSERT_EQ(line_rope_collect(sys_of(&f), next, got, 4), 3u);
    EXPECT_EQ(got[0].rec.v, rec.v);
    EXPECT_EQ(got[0].off, 0u);
    EXPECT_EQ(got[0].size, 3u);
    EXPECT_EQ(got[0].code_point_size, 3u);
    EXPECT_EQ(got[2].rec.v, rec.v);
    EXPECT_EQ(got[2].off, 3u);
    EXPECT_EQ(got[2].size, 5u);
    EXPECT_EQ(got[2].code_point_size, 5u);
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), next, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, DeleteKeepsUnchangedSliceMeasures) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    LineRopeId rope{};
    for (U32 i = 0; i < 4u; i++) {
        SliceLink slice{};
        slice.rec = rec;
        slice.off = i * 2u;
        slice.size = 2;
        rope = line_rope_insert(sys_of(&f), rope, line_rope_size(sys_of(&f), rope), slice);
    }
    LineRopeId next = line_rope_delete(sys_of(&f), rope, 2, 4);
    ASSERT_NE(next.v, 0u);
    SliceLink got[4];
    U32 n = line_rope_collect(sys_of(&f), next, got, 4);
    ASSERT_EQ(n, 2u);
    EXPECT_EQ(got[0].rec.v, rec.v);
    EXPECT_EQ(got[0].off, 0u);
    EXPECT_EQ(got[0].size, 2u);
    EXPECT_EQ(got[0].code_point_size, 2u);
    EXPECT_EQ(got[1].rec.v, rec.v);
    EXPECT_EQ(got[1].off, 6u);
    EXPECT_EQ(got[1].size, 2u);
    EXPECT_EQ(got[1].code_point_size, 2u);
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), next, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, DeleteAcrossSliceBoundaryKeepsPrefixAndSuffix) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefgh");
    LineRopeId rope{};
    for (U32 i = 0; i < 4u; i++) {
        SliceLink slice{};
        slice.rec = rec;
        slice.off = i * 2u;
        slice.size = 2;
        rope = line_rope_insert(sys_of(&f), rope, line_rope_size(sys_of(&f), rope), slice);
    }
    LineRopeId next = line_rope_delete(sys_of(&f), rope, 1, 5);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_rope_size(sys_of(&f), next), 3u);
    U8 buf[3];
    EXPECT_EQ(line_rope_read(sys_of(&f), next, 0, buf, 3), 3u);
    EXPECT_EQ(buf[0], (U8)'a');
    EXPECT_EQ(buf[1], (U8)'g');
    EXPECT_EQ(buf[2], (U8)'h');
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), next, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, BuildFiveSlicesMakesBalancedInner) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcdefghij");
    SliceLink slices[5];
    for (U32 i = 0; i < 5u; i++) {
        slices[i].rec = rec;
        slices[i].off = i * 2u;
        slices[i].size = 2;
    }
    LineRopeId rope = line_rope_build(sys_of(&f), slices, 5);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(line_rope_size(sys_of(&f), rope), 10u);
    U8 buf[10];
    EXPECT_EQ(line_rope_read(sys_of(&f), rope, 0, buf, 10), 10u);
    EXPECT_EQ(buf[9], (U8)'j');
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), rope, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, BuildSevenLeavesRebalancesLeftoverParent) {
    Fixture f = fresh();
    U8 text[19];
    for (U32 i = 0; i < 19u; i++) text[i] = (U8)('a' + (i % 26u));
    TextRecId rec = text_rec_alloc(f.state, 19);
    ASSERT_FALSE(text_rec_is_none(rec));
    EXPECT_EQ(text_rec_write(f.state, rec, 0, text, 19), 19u);
    SliceLink slices[19];
    for (U32 i = 0; i < 19u; i++) {
        slices[i].rec = rec;
        slices[i].off = i;
        slices[i].size = 1;
    }
    LineRopeId rope = line_rope_build(sys_of(&f), slices, 19);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(line_rope_size(sys_of(&f), rope), 19u);
    U8 buf[19];
    EXPECT_EQ(line_rope_read(sys_of(&f), rope, 0, buf, 19), 19u);
    EXPECT_EQ(buf[0], text[0]);
    EXPECT_EQ(buf[18], text[18]);
    SliceLink got[19];
    EXPECT_EQ(line_rope_collect(sys_of(&f), rope, got, 19), 19u);
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), rope, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, BuildTenSlicesMakesDeeperTree) {
    Fixture f = fresh();
    U8 text[20];
    for (U32 i = 0; i < 20u; i++) text[i] = (U8)('a' + (i % 26u));
    TextRecId rec = text_rec_alloc(f.state, 20);
    ASSERT_FALSE(text_rec_is_none(rec));
    EXPECT_EQ(text_rec_write(f.state, rec, 0, text, 20), 20u);
    SliceLink slices[10];
    for (U32 i = 0; i < 10u; i++) {
        slices[i].rec = rec;
        slices[i].off = i * 2u;
        slices[i].size = 2;
    }
    LineRopeId rope = line_rope_build(sys_of(&f), slices, 10);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(line_rope_size(sys_of(&f), rope), 20u);
    U8 buf[20];
    EXPECT_EQ(line_rope_read(sys_of(&f), rope, 0, buf, 20), 20u);
    EXPECT_EQ(buf[0], text[0]);
    EXPECT_EQ(buf[19], text[19]);
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), rope, err, 80)) << err;
    drop(&f);
}

TEST(LineRope, InsertRejectsOffsetPastEnd) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    SliceLink slice{};
    slice.rec = rec;
    slice.off = 0;
    slice.size = 2;
    LineRopeId rope = line_rope_insert(sys_of(&f), LineRopeId{}, 0, slice);
    SliceLink extra{};
    extra.rec = rec;
    extra.off = 2;
    extra.size = 2;
    EXPECT_EQ(line_rope_insert(sys_of(&f), rope, 3, extra).v, 0u);
    EXPECT_EQ(line_rope_insert(nullptr, rope, 0, extra).v, 0u);
    drop(&f);
}

TEST(LineRope, DeleteRejectsBadRange) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    SliceLink slice{};
    slice.rec = rec;
    slice.off = 0;
    slice.size = 4;
    LineRopeId rope = line_rope_insert(sys_of(&f), LineRopeId{}, 0, slice);
    EXPECT_EQ(line_rope_delete(sys_of(&f), rope, 5, 1).v, 0u);
    EXPECT_EQ(line_rope_delete(sys_of(&f), rope, 2, 3).v, 0u);
    EXPECT_EQ(line_rope_delete(nullptr, rope, 0, 1).v, 0u);
    EXPECT_EQ(line_rope_delete(sys_of(&f), LineRopeId{}, 0, 1).v, 0u);
    drop(&f);
}

TEST(LineRope, BuildTwentyEightSlicesRebalancesLeftoverParent) {
    Fixture f = fresh();
    U8 text[28];
    for (U32 i = 0; i < 28u; i++) text[i] = (U8)('a' + (i % 26u));
    TextRecId rec = text_rec_alloc(f.state, 28);
    ASSERT_FALSE(text_rec_is_none(rec));
    EXPECT_EQ(text_rec_write(f.state, rec, 0, text, 28), 28u);
    SliceLink slices[28];
    for (U32 i = 0; i < 28u; i++) {
        slices[i].rec = rec;
        slices[i].off = i;
        slices[i].size = 1;
    }
    LineRopeId rope = line_rope_build(sys_of(&f), slices, 28);
    ASSERT_NE(rope.v, 0u);
    EXPECT_EQ(line_rope_size(sys_of(&f), rope), 28u);
    U8 buf[28];
    EXPECT_EQ(line_rope_read(sys_of(&f), rope, 0, buf, 28), 28u);
    EXPECT_EQ(buf[0], text[0]);
    EXPECT_EQ(buf[27], text[27]);
    SliceLink got[28];
    EXPECT_EQ(line_rope_collect(sys_of(&f), rope, got, 28), 28u);
    char err[80];
    EXPECT_TRUE(line_rope_check(sys_of(&f), rope, err, 80)) << err;
    drop(&f);
}

TEST(LineLink, StaleRopeGenerationFailsCheck) {
    Fixture f = fresh();
    TextRecId rec = rec_with(f.state, "abcd");
    LineRopeId rope = line_rope_from_slice(sys_of(&f), rec, 0, 4);
    ASSERT_NE(rope.v, 0u);
    ASSERT_NE(rope.gen, 0u);
    LineLink link = line_link_make(LineEolNone, rope, 4, 4);
    LineLink links[2] = {link, line_link_empty(LineEolNone)};
    LineVecId leaf = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    ASSERT_NE(leaf.v, 0u);
    ASSERT_TRUE(line_rope_leaf_delete(sys_of(&f), rope));
    char err[80];
    EXPECT_FALSE(line_vec_check(sys_of(&f), leaf, true, err, 80));
    EXPECT_STREQ(err, "link gen");
    drop(&f);
}

TEST(LineVecInner, StaleChildGenerationFailsCheck) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId a = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineVecId b = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    LineVecId kids[2] = {a, b};
    LineVecId inner = line_vec_inner_create(sys_of(&f), 2, kids, 2, 0, 0, 4);
    ASSERT_NE(inner.v, 0u);
    ASSERT_TRUE(line_vec_leaf_delete(sys_of(&f), b));
    char err[80];
    EXPECT_FALSE(line_vec_check(sys_of(&f), inner, true, err, 80));
    EXPECT_STREQ(err, "child gen");
    drop(&f);
}

TEST(TextNodeHdlPool, FromSlotReturnsLiveHandle) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId id = line_vec_leaf_create(sys_of(&f), 2, links, 2);
    TextNodeHdl hdl = segment_record_hdl(sys_of(&f), id.v);
    TextNodeHdl got = text_node_hdl_from_slot(f.state->text.hdls, hdl.v);
    EXPECT_EQ(got.v, hdl.v);
    EXPECT_EQ(got.gen, hdl.gen);
    EXPECT_TRUE(text_node_hdl_is_none(text_node_hdl_from_slot(f.state->text.hdls, 0)));
    drop(&f);
}
