#include "line_node.hpp"
#include "line_node_store.hpp"
#include "segment_record.hpp"
#include "segment_pool.hpp"
#include "text_node_hdl_pool.hpp"
#include "piecetable3/state.hpp"
#include "text_rec_store.hpp"

#include "ecs/arena.hpp"

#include <gtest/gtest.h>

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

static void fill_links(LineLink* links, U32 n) {
    for (U32 i = 0; i < n; i++) links[i] = line_link_empty(i + 1u == n ? LineEolNone : LineEolLf);
}

static U32 current_wild_bytes(Fixture* f) {
    SegmentId seg = segment_current(sys_of(f));
    U8* body = segment_record_first(sys_of(f), seg);
    while (body != nullptr) {
        if (segment_record_is_wild(body)) return wild_seg_block_bytes(body);
        body = segment_record_next(sys_of(f), seg, body);
    }
    return 0;
}

static void fill_segment(Fixture* f) {
    LineLink wide[16];
    fill_links(wide, 16);
    U32 start = segment_count(sys_of(f));
    while (segment_count(sys_of(f)) == start) {
        ASSERT_NE(line_vec_leaf_create(sys_of(f), 16, wide, 16).v, 0u);
    }
    U32 cur = segment_count(sys_of(f));
    while (current_wild_bytes(f) >= 276u) {
        ASSERT_EQ(segment_count(sys_of(f)), cur);
        ASSERT_NE(line_vec_leaf_create(sys_of(f), 16, wide, 16).v, 0u);
    }
    LineLink narrow[2];
    fill_links(narrow, 2);
    LineVecId keep[2] = {
        line_vec_leaf_create(sys_of(f), 2, narrow, 2),
        line_vec_leaf_create(sys_of(f), 2, narrow, 2),
    };
    ASSERT_NE(keep[0].v, 0u);
    ASSERT_NE(keep[1].v, 0u);
    pe::ecs_test_fail_mremap = true;
    pe::ecs_test_fail_remap_map = true;
    while (line_vec_leaf_create(sys_of(f), 2, narrow, 2).v != 0) {
    }
    while (line_vec_inner_create(sys_of(f), 2, keep, 2, 0, 0, 4).v != 0) {
    }
}

static void unfill_segment() {
    pe::ecs_test_fail_mremap = false;
    pe::ecs_test_fail_remap_map = false;
}

static void expect_links(Fixture* f, LineVecId id, const LineLink* want, U32 n) {
    EXPECT_EQ(line_vec_lines(sys_of(f), id), n);
    for (U32 i = 0; i < n; i++) {
        LineLink at{};
        U32 start = 0;
        ASSERT_TRUE(line_vec_line_at(sys_of(f), id, i, &at, &start));
        EXPECT_EQ(line_link_eol(at), line_link_eol(want[i]));
        EXPECT_EQ(start, i);
        U32 of_start = 99;
        EXPECT_EQ(line_vec_line_of_units(sys_of(f), id, i, &of_start), i);
        EXPECT_EQ(of_start, i);
    }
    EXPECT_EQ(line_vec_collect(sys_of(f), id, nullptr, 0), n);
}

TEST(LineVecTree, NullAndEmptyInputsFailClosed) {
    LineLink link = line_link_empty(LineEolNone);
    EXPECT_EQ(line_vec_build(nullptr, &link, 1).v, 0u);
    EXPECT_EQ(line_vec_concat(nullptr, LineVecId{}, LineVecId{}).v, 0u);
    EXPECT_EQ(line_vec_replace_span(nullptr, LineVecId{}, 0, 0, &link, 1).v, 0u);
    LineVecId left{};
    LineVecId right{};
    EXPECT_FALSE(line_vec_split(nullptr, LineVecId{}, 0, nullptr, &right));
    EXPECT_FALSE(line_vec_split(nullptr, LineVecId{}, 0, &left, nullptr));
    EXPECT_TRUE(line_vec_split(nullptr, LineVecId{}, 0, &left, &right));
    EXPECT_EQ(left.v, 0u);
    EXPECT_EQ(right.v, 0u);
}

TEST(LineVecTree, BuildFortyLinesWalksInnerSums) {
    Fixture f = fresh();
    LineLink links[40];
    fill_links(links, 40);
    LineVecId id = line_vec_build(sys_of(&f), links, 40);
    ASSERT_NE(id.v, 0u);
    expect_links(&f, id, links, 40);
    EXPECT_EQ(line_vec_code_point_size(sys_of(&f), id), 39u);
    check_ok(&f, id);
    drop(&f);
}

TEST(LineVecTree, BuildThreeHundredLinesKeepsBalance) {
    Fixture f = fresh();
    LineLink links[300];
    fill_links(links, 300);
    LineVecId id = line_vec_build(sys_of(&f), links, 300);
    ASSERT_NE(id.v, 0u);
    expect_links(&f, id, links, 300);
    check_ok(&f, id);
    drop(&f);
}

TEST(LineVecTree, SplitAndConcatFortyLines) {
    Fixture f = fresh();
    LineLink links[40];
    fill_links(links, 40);
    LineVecId id = line_vec_build(sys_of(&f), links, 40);
    LineVecId left{};
    LineVecId right{};
    ASSERT_TRUE(line_vec_split(sys_of(&f), id, 17, &left, &right));
    EXPECT_EQ(line_vec_lines(sys_of(&f), left), 17u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), right), 23u);
    check_ok(&f, left);
    check_ok(&f, right);
    LineVecId joined = line_vec_concat(sys_of(&f), left, right);
    ASSERT_NE(joined.v, 0u);
    expect_links(&f, joined, links, 40);
    check_ok(&f, joined);
    drop(&f);
}

TEST(LineVecTree, SplitAtZeroAndPastEnd) {
    Fixture f = fresh();
    LineLink links[20];
    fill_links(links, 20);
    LineVecId id = line_vec_build(sys_of(&f), links, 20);
    LineVecId left{};
    LineVecId right{};
    ASSERT_TRUE(line_vec_split(sys_of(&f), id, 0, &left, &right));
    EXPECT_EQ(left.v, 0u);
    EXPECT_EQ(right.v, id.v);
    ASSERT_TRUE(line_vec_split(sys_of(&f), id, 20, &left, &right));
    EXPECT_EQ(left.v, id.v);
    EXPECT_EQ(right.v, 0u);
    drop(&f);
}

TEST(LineVecTree, ConcatZeroLineLeafKeepsTheOtherSide) {
    Fixture f = fresh();
    LineVecId empty = line_vec_leaf_create(sys_of(&f), 2, nullptr, 0);
    LineLink links[8];
    fill_links(links, 8);
    LineVecId tree = line_vec_build(sys_of(&f), links, 8);
    LineVecId right = line_vec_concat(sys_of(&f), empty, tree);
    LineVecId left = line_vec_concat(sys_of(&f), tree, empty);
    ASSERT_NE(right.v, 0u);
    ASSERT_NE(left.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), right), 8u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), left), 8u);
    check_ok(&f, right);
    check_ok(&f, left);
    LineLink tall_links[40];
    fill_links(tall_links, 40);
    LineVecId tall = line_vec_build(sys_of(&f), tall_links, 40);
    LineVecId grown = line_vec_concat(sys_of(&f), empty, tall);
    ASSERT_NE(grown.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), grown), 40u);
    check_ok(&f, grown);
    drop(&f);
}

TEST(LineVecTree, CheckerRejectsUnaryInner) {
    Fixture f = fresh();
    LineLink links[4];
    fill_links(links, 4);
    LineVecId leaf = line_vec_build(sys_of(&f), links, 4);
    LineVecId kids[1] = {leaf};
    LineVecId unary = line_vec_inner_from_kids(sys_of(&f), kids, 1);
    char err[80];
    EXPECT_FALSE(line_vec_check(sys_of(&f), unary, true, err, 80));
    EXPECT_STREQ(err, "inner count");
    drop(&f);
}

TEST(LineVecTree, SameLeafInsertPastCapFallsBackToSplitConcat) {
    Fixture f = fresh();
    LineLink links[16];
    fill_links(links, 16);
    LineVecId id = line_vec_build(sys_of(&f), links, 16);
    LineLink add[2] = {line_link_empty(LineEolCr), line_link_empty(LineEolCrLf)};
    LineVecId next = line_vec_replace_span(sys_of(&f), id, 8, 8, add, 2);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 17u);
    check_ok(&f, next);
    drop(&f);
}

TEST(LineVecTree, LineOfUnitsAtExactChildBoundary) {
    Fixture f = fresh();
    LineLink links[40];
    fill_links(links, 40);
    LineVecId id = line_vec_build(sys_of(&f), links, 40);
    U32 start = 99;
    EXPECT_EQ(line_vec_line_of_units(sys_of(&f), id, 13, &start), 13u);
    EXPECT_EQ(start, 13u);
    drop(&f);
}

TEST(LineVecTree, ConcatEmptyIdentity) {
    Fixture f = fresh();
    LineLink links[8];
    fill_links(links, 8);
    LineVecId id = line_vec_build(sys_of(&f), links, 8);
    EXPECT_EQ(line_vec_concat(sys_of(&f), LineVecId{}, id).v, id.v);
    EXPECT_EQ(line_vec_concat(sys_of(&f), id, LineVecId{}).v, id.v);
    drop(&f);
}

TEST(LineVecTree, ConcatLeafAndInnerKeepsOrder) {
    Fixture f = fresh();
    LineLink left_links[8];
    LineLink right_links[24];
    fill_links(left_links, 8);
    fill_links(right_links, 24);
    LineVecId left = line_vec_build(sys_of(&f), left_links, 8);
    LineVecId right = line_vec_build(sys_of(&f), right_links, 24);
    LineVecId joined = line_vec_concat(sys_of(&f), left, right);
    ASSERT_NE(joined.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), joined), 32u);
    LineLink got[32];
    EXPECT_EQ(line_vec_collect(sys_of(&f), joined, got, 32), 32u);
    for (U32 i = 0; i < 8u; i++) EXPECT_EQ(line_link_eol(got[i]), line_link_eol(left_links[i]));
    for (U32 i = 0; i < 24u; i++) EXPECT_EQ(line_link_eol(got[8u + i]), line_link_eol(right_links[i]));
    check_ok(&f, joined);
    drop(&f);
}

TEST(LineVecTree, ReplaceSpanAcrossInnerLeaves) {
    Fixture f = fresh();
    LineLink links[40];
    fill_links(links, 40);
    LineVecId id = line_vec_build(sys_of(&f), links, 40);
    LineLink add[3] = {line_link_empty(LineEolCr), line_link_empty(LineEolCrLf), line_link_empty(LineEolCr)};
    LineVecId next = line_vec_replace_span(sys_of(&f), id, 10, 20, add, 3);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 32u);
    LineLink got{};
    ASSERT_TRUE(line_vec_line_at(sys_of(&f), next, 10, &got, nullptr));
    EXPECT_EQ(line_link_eol(got), LineEolCr);
    ASSERT_TRUE(line_vec_line_at(sys_of(&f), next, 11, &got, nullptr));
    EXPECT_EQ(line_link_eol(got), LineEolCrLf);
    check_ok(&f, next);
    drop(&f);
}

TEST(LineVecTree, ReplaceSpanInsertsPastSixteen) {
    Fixture f = fresh();
    LineLink links[8];
    fill_links(links, 8);
    LineVecId id = line_vec_build(sys_of(&f), links, 8);
    LineLink add[20];
    fill_links(add, 20);
    LineVecId next = line_vec_replace_span(sys_of(&f), id, 3, 3, add, 20);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 27u);
    check_ok(&f, next);
    drop(&f);
}

TEST(LineVecTree, ReplaceSpanDeletesDownToLeaf) {
    Fixture f = fresh();
    LineLink links[40];
    fill_links(links, 40);
    LineVecId id = line_vec_build(sys_of(&f), links, 40);
    LineVecId next = line_vec_replace_span(sys_of(&f), id, 4, 35, nullptr, 0);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 8u);
    check_ok(&f, next);
    drop(&f);
}

TEST(LineVecTree, CollectTruncatesButReturnsFullCount) {
    Fixture f = fresh();
    LineLink links[20];
    fill_links(links, 20);
    LineVecId id = line_vec_build(sys_of(&f), links, 20);
    LineLink got[4];
    EXPECT_EQ(line_vec_collect(sys_of(&f), id, got, 4), 20u);
    EXPECT_EQ(line_link_eol(got[0]), LineEolLf);
    drop(&f);
}

TEST(LineVecTree, LineOfUnitsPastEndReturnsLastLine) {
    Fixture f = fresh();
    LineLink links[20];
    fill_links(links, 20);
    LineVecId id = line_vec_build(sys_of(&f), links, 20);
    U32 start = 0;
    EXPECT_EQ(line_vec_line_of_units(sys_of(&f), id, 100, &start), 19u);
    EXPECT_EQ(start, 19u);
    drop(&f);
}

TEST(LineVecTree, SplitConcatStressKeepsOrderAndBalance) {
    Fixture f = fresh();
    LineLink links[300];
    fill_links(links, 300);
    LineVecId root = line_vec_build(sys_of(&f), links, 300);
    ASSERT_NE(root.v, 0u);
    U32 rng = 42;
    for (U32 step = 0; step < 92u; step++) {
        U32 lines = line_vec_lines(sys_of(&f), root);
        rng = rng * 1664525u + 1013904223u;
        U32 at = rng % (lines + 1u);
        LineVecId left{};
        LineVecId right{};
        ASSERT_TRUE(line_vec_split(sys_of(&f), root, at, &left, &right));
        if (left.v != 0) check_ok(&f, left);
        if (right.v != 0) check_ok(&f, right);
        root = line_vec_concat(sys_of(&f), left, right);
        ASSERT_NE(root.v, 0u);
        check_ok(&f, root);
        expect_links(&f, root, links, 300);
    }
    LineVecId left{};
    LineVecId right{};
    ASSERT_TRUE(line_vec_split(sys_of(&f), root, 120, &left, &right));
    root = line_vec_concat(sys_of(&f), left, right);
    ASSERT_NE(root.v, 0u);
    expect_links(&f, root, links, 300);
    check_ok(&f, root);
    drop(&f);
}

TEST(LineVecTree, ReplaceSpanShrinksAndRebalancesLeaves) {
    Fixture f = fresh();
    LineLink links[48];
    fill_links(links, 48);
    LineVecId id = line_vec_build(sys_of(&f), links, 48);
    LineVecId next = line_vec_replace_span(sys_of(&f), id, 8, 30, nullptr, 0);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 25u);
    check_ok(&f, next);
    drop(&f);
}

TEST(LineVecTree, ConcatInnerWithLeafOnBothSides) {
    Fixture f = fresh();
    LineLink tall_links[40];
    LineLink leaf_links[5];
    fill_links(tall_links, 40);
    fill_links(leaf_links, 5);
    LineVecId tall = line_vec_build(sys_of(&f), tall_links, 40);
    LineVecId leaf = line_vec_build(sys_of(&f), leaf_links, 5);
    LineVecId right = line_vec_concat(sys_of(&f), tall, leaf);
    LineVecId left = line_vec_concat(sys_of(&f), leaf, tall);
    ASSERT_NE(right.v, 0u);
    ASSERT_NE(left.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), right), 45u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), left), 45u);
    check_ok(&f, right);
    check_ok(&f, left);
    drop(&f);
}

TEST(LineVecTree, ReplaceSpanInsertsAtEndAndClamps) {
    Fixture f = fresh();
    LineLink links[20];
    fill_links(links, 20);
    LineVecId id = line_vec_build(sys_of(&f), links, 20);
    LineLink add = line_link_empty(LineEolCr);
    LineVecId grown = line_vec_replace_span(sys_of(&f), id, 20, 20, &add, 1);
    ASSERT_NE(grown.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), grown), 21u);
    LineLink got{};
    ASSERT_TRUE(line_vec_line_at(sys_of(&f), grown, 20, &got, nullptr));
    EXPECT_EQ(line_link_eol(got), LineEolCr);
    LineVecId clamped = line_vec_replace_span(sys_of(&f), grown, 40, 40, &add, 1);
    ASSERT_NE(clamped.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), clamped), 22u);
    check_ok(&f, clamped);
    drop(&f);
}

TEST(LineVecTree, ReplaceSpanRejectsBadInputs) {
    Fixture f = fresh();
    LineLink links[4];
    fill_links(links, 4);
    LineVecId id = line_vec_build(sys_of(&f), links, 4);
    EXPECT_EQ(line_vec_replace_span(sys_of(&f), id, 0, 0, nullptr, 1).v, 0u);
    LineVecId missing{};
    missing.v = 99;
    EXPECT_EQ(line_vec_replace_span(sys_of(&f), missing, 0, 0, links, 1).v, 0u);
    EXPECT_EQ(line_vec_build(sys_of(&f), nullptr, 2).v, 0u);
    EXPECT_EQ(line_vec_build(sys_of(&f), links, 0).v, 0u);
    drop(&f);
}

TEST(LineVecTree, QueriesAcceptNullStartsAndEmptyCollect) {
    Fixture f = fresh();
    LineLink links[20];
    fill_links(links, 20);
    LineVecId id = line_vec_build(sys_of(&f), links, 20);
    LineLink got{};
    ASSERT_TRUE(line_vec_line_at(sys_of(&f), id, 3, &got, nullptr));
    EXPECT_EQ(line_vec_line_of_units(sys_of(&f), id, 3, nullptr), 3u);
    EXPECT_EQ(line_vec_line_of_units(sys_of(&f), LineVecId{}, 0, nullptr), 0u);
    EXPECT_EQ(line_vec_collect(sys_of(&f), id, nullptr, 0), 20u);
    LineVecId left{};
    LineVecId right{};
    LineVecId missing{};
    missing.v = 99;
    EXPECT_FALSE(line_vec_split(sys_of(&f), missing, 1, &left, &right));
    drop(&f);
}

TEST(LineVecTree, CheckerRejectsUnbalancedInner) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolLf), line_link_empty(LineEolNone)};
    LineVecId leaf = line_vec_leaf_from_links(sys_of(&f), links, 2);
    LineVecId kids[2] = {leaf, leaf};
    LineVecId inner = line_vec_inner_from_kids(sys_of(&f), kids, 2);
    LineVecId top_kids[2] = {leaf, inner};
    LineVecId top = line_vec_inner_from_kids(sys_of(&f), top_kids, 2);
    char err[80];
    EXPECT_FALSE(line_vec_check(sys_of(&f), top, true, err, 80));
    EXPECT_STREQ(err, "height");
    drop(&f);
}

TEST(LineVecTree, RebalanceMergesMinSiblings) {
    Fixture f = fresh();
    LineLink links[32];
    fill_links(links, 32);
    LineVecId id = line_vec_build(sys_of(&f), links, 32);
    LineVecId next = line_vec_replace_span(sys_of(&f), id, 4, 11, nullptr, 0);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 24u);
    check_ok(&f, next);
    LineVecId again = line_vec_replace_span(sys_of(&f), next, 16, 23, nullptr, 0);
    ASSERT_NE(again.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), again), 16u);
    check_ok(&f, again);
    drop(&f);
}

TEST(LineVecTree, ReplaceSpanDeletesAllAndInsertsWhenEndBeforeStart) {
    Fixture f = fresh();
    LineLink links[20];
    fill_links(links, 20);
    LineVecId id = line_vec_build(sys_of(&f), links, 20);
    EXPECT_EQ(line_vec_replace_span(sys_of(&f), id, 0, 19, nullptr, 0).v, 0u);
    LineLink add = line_link_empty(LineEolCr);
    LineVecId inserted = line_vec_replace_span(sys_of(&f), id, 5, 3, &add, 1);
    ASSERT_NE(inserted.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), inserted), 21u);
    LineVecId from_empty = line_vec_replace_span(sys_of(&f), LineVecId{}, 0, 0, links, 4);
    ASSERT_NE(from_empty.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), from_empty), 4u);
    drop(&f);
}

TEST(LineVecTree, RebalanceMergesUnderfullMiddleLeafWithRightSibling) {
    Fixture f = fresh();
    LineLink links[48];
    fill_links(links, 48);
    LineVecId id = line_vec_build(sys_of(&f), links, 48);
    LineVecId a = line_vec_replace_span(sys_of(&f), id, 0, 7, nullptr, 0);
    LineVecId b = line_vec_replace_span(sys_of(&f), a, 32, 39, nullptr, 0);
    ASSERT_NE(b.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), b), 32u);
    check_ok(&f, b);
    LineVecId merged = line_vec_replace_span(sys_of(&f), b, 8, 16, nullptr, 0);
    ASSERT_NE(merged.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), merged), 23u);
    check_ok(&f, merged);
    drop(&f);
}

TEST(LineVecTree, RebalanceMergesUnderfullLastLeafWithLeftSibling) {
    Fixture f = fresh();
    LineLink links[48];
    fill_links(links, 48);
    LineVecId id = line_vec_build(sys_of(&f), links, 48);
    LineVecId a = line_vec_replace_span(sys_of(&f), id, 0, 7, nullptr, 0);
    LineVecId b = line_vec_replace_span(sys_of(&f), a, 8, 15, nullptr, 0);
    ASSERT_NE(b.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), b), 32u);
    check_ok(&f, b);
    LineVecId merged = line_vec_replace_span(sys_of(&f), b, 23, 31, nullptr, 0);
    ASSERT_NE(merged.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), merged), 23u);
    check_ok(&f, merged);
    drop(&f);
}

TEST(LineVecTree, ConcatRebalanceMergesMinEdgeLeaves) {
    Fixture f = fresh();
    LineLink links[80];
    fill_links(links, 80);
    LineVecId root = line_vec_build(sys_of(&f), links, 80);
    LineVecId left{};
    LineVecId right{};
    ASSERT_TRUE(line_vec_split(sys_of(&f), root, 48, &left, &right));
    left = line_vec_replace_span(sys_of(&f), left, 32, 40, nullptr, 0);
    right = line_vec_replace_span(sys_of(&f), right, 0, 7, nullptr, 0);
    ASSERT_NE(left.v, 0u);
    ASSERT_NE(right.v, 0u);
    check_ok(&f, left);
    check_ok(&f, right);
    LineVecId joined = line_vec_concat(sys_of(&f), left, right);
    ASSERT_NE(joined.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), joined), line_vec_lines(sys_of(&f), left) + line_vec_lines(sys_of(&f), right));
    check_ok(&f, joined);
    LineVecId joined_left = line_vec_concat(sys_of(&f), right, left);
    ASSERT_NE(joined_left.v, 0u);
    check_ok(&f, joined_left);
    drop(&f);
}

TEST(LineVecTree, SameLeafDeleteCollapsesMergedRoot) {
    Fixture f = fresh();
    LineLink links[32];
    fill_links(links, 32);
    LineVecId id = line_vec_build(sys_of(&f), links, 32);
    LineVecId a = line_vec_replace_span(sys_of(&f), id, 0, 7, nullptr, 0);
    LineVecId b = line_vec_replace_span(sys_of(&f), a, 16, 23, nullptr, 0);
    ASSERT_NE(b.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), b), 16u);
    check_ok(&f, b);
    LineVecId merged = line_vec_replace_span(sys_of(&f), b, 0, 0, nullptr, 0);
    ASSERT_NE(merged.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), merged), 15u);
    check_ok(&f, merged);
    drop(&f);
}

TEST(LineVecTree, SameLeafDeleteRemovesWholeLeaf) {
    Fixture f = fresh();
    LineLink links[32];
    fill_links(links, 32);
    LineVecId id = line_vec_build(sys_of(&f), links, 32);
    LineVecId next = line_vec_replace_span(sys_of(&f), id, 0, 15, nullptr, 0);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 16u);
    check_ok(&f, next);
    LineVecId empty_leaf = line_vec_replace_span(sys_of(&f), next, 0, 15, nullptr, 0);
    EXPECT_EQ(empty_leaf.v, 0u);
    drop(&f);
}

TEST(LineVecTree, SameLeafDeleteRemovesLastWholeLeaf) {
    Fixture f = fresh();
    LineLink links[32];
    fill_links(links, 32);
    LineVecId id = line_vec_build(sys_of(&f), links, 32);
    LineVecId next = line_vec_replace_span(sys_of(&f), id, 16, 31, nullptr, 0);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 16u);
    check_ok(&f, next);
    drop(&f);
}

TEST(LineVecTree, SameLeafDeleteOnUnaryRootReturnsEmpty) {
    Fixture f = fresh();
    LineLink links[8];
    fill_links(links, 8);
    LineVecId leaf = line_vec_build(sys_of(&f), links, 8);
    LineVecId kids[1] = {leaf};
    LineVecId unary = line_vec_inner_from_kids(sys_of(&f), kids, 1);
    ASSERT_NE(unary.v, 0u);
    EXPECT_EQ(line_vec_replace_span(sys_of(&f), unary, 0, 7, nullptr, 0).v, 0u);
    drop(&f);
}

TEST(LineVecTree, SameLeafRewriteCollapsesUnaryRoot) {
    Fixture f = fresh();
    LineLink links[8];
    fill_links(links, 8);
    LineVecId leaf = line_vec_build(sys_of(&f), links, 8);
    LineVecId kids[1] = {leaf};
    LineVecId unary = line_vec_inner_from_kids(sys_of(&f), kids, 1);
    ASSERT_NE(unary.v, 0u);
    LineVecId next = line_vec_replace_span(sys_of(&f), unary, 0, 0, nullptr, 0);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 7u);
    check_ok(&f, next);
    drop(&f);
}

TEST(LineVecTree, ReplaceSpanDeletePastEndRebalancesLastLine) {
    Fixture f = fresh();
    LineLink links[20];
    fill_links(links, 20);
    LineVecId id = line_vec_build(sys_of(&f), links, 20);
    LineVecId next = line_vec_replace_span(sys_of(&f), id, 18, 40, nullptr, 0);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 18u);
    check_ok(&f, next);
    drop(&f);
}

TEST(LineVecTree, ReplaceSpanDeletesSuffixAcrossLeaves) {
    Fixture f = fresh();
    LineLink links[40];
    fill_links(links, 40);
    LineVecId id = line_vec_build(sys_of(&f), links, 40);
    LineVecId next = line_vec_replace_span(sys_of(&f), id, 20, 39, nullptr, 0);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 20u);
    check_ok(&f, next);
    drop(&f);
}

TEST(LineVecTree, RebalanceMergesUnderfullInnerNodes) {
    Fixture f = fresh();
    LineLink links[512];
    fill_links(links, 512);
    LineVecId root = line_vec_build(sys_of(&f), links, 512);
    ASSERT_NE(root.v, 0u);
    U32 at = 0;
    for (U32 leaf = 0; leaf < 32u; leaf++) {
        root = line_vec_replace_span(sys_of(&f), root, at, at + 7u, nullptr, 0);
        ASSERT_NE(root.v, 0u);
        check_ok(&f, root);
        at += 8u;
    }
    EXPECT_EQ(line_vec_lines(sys_of(&f), root), 256u);
    for (U32 leaf = 0; leaf < 9u; leaf++) {
        root = line_vec_replace_span(sys_of(&f), root, 0, 7, nullptr, 0);
        ASSERT_NE(root.v, 0u);
        check_ok(&f, root);
    }
    for (U32 leaf = 0; leaf < 8u; leaf++) {
        U32 n = line_vec_lines(sys_of(&f), root);
        root = line_vec_replace_span(sys_of(&f), root, n - 8u, n - 1u, nullptr, 0);
        ASSERT_NE(root.v, 0u);
        check_ok(&f, root);
    }
    root = line_vec_replace_span(sys_of(&f), root, 0, 0, nullptr, 0);
    ASSERT_NE(root.v, 0u);
    check_ok(&f, root);
    drop(&f);
}

TEST(LineVecTree, ConcatTallTreeWithLeafWalksTheEdge) {
    Fixture f = fresh();
    LineLink tall_links[300];
    LineLink leaf_links[4];
    fill_links(tall_links, 300);
    fill_links(leaf_links, 4);
    LineVecId tall = line_vec_build(sys_of(&f), tall_links, 300);
    LineVecId leaf = line_vec_build(sys_of(&f), leaf_links, 4);
    LineVecId right = line_vec_concat(sys_of(&f), tall, leaf);
    LineVecId left = line_vec_concat(sys_of(&f), leaf, tall);
    ASSERT_NE(right.v, 0u);
    ASSERT_NE(left.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), right), 304u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), left), 304u);
    check_ok(&f, right);
    check_ok(&f, left);
    drop(&f);
}

TEST(LineVecTree, ConcatOverflowsFullInnerRoot) {
    Fixture f = fresh();
    LineLink links[256];
    LineLink extra[16];
    fill_links(links, 256);
    fill_links(extra, 16);
    LineVecId root = line_vec_build(sys_of(&f), links, 256);
    LineVecId leaf = line_vec_build(sys_of(&f), extra, 16);
    LineVecId joined = line_vec_concat(sys_of(&f), root, leaf);
    ASSERT_NE(joined.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), joined), 272u);
    check_ok(&f, joined);
    drop(&f);
}

TEST(LineVecTree, SplitEveryCutKeepsBothSides) {
    Fixture f = fresh();
    LineLink links[40];
    fill_links(links, 40);
    LineVecId id = line_vec_build(sys_of(&f), links, 40);
    for (U32 at = 1; at < 40u; at++) {
        LineVecId left{};
        LineVecId right{};
        ASSERT_TRUE(line_vec_split(sys_of(&f), id, at, &left, &right));
        EXPECT_EQ(line_vec_lines(sys_of(&f), left), at);
        EXPECT_EQ(line_vec_lines(sys_of(&f), right), 40u - at);
        check_ok(&f, left);
        check_ok(&f, right);
        LineVecId joined = line_vec_concat(sys_of(&f), left, right);
        ASSERT_NE(joined.v, 0u);
        expect_links(&f, joined, links, 40);
    }
    drop(&f);
}

TEST(LineVecTree, CollectWritesEveryLinkWhenCapFits) {
    Fixture f = fresh();
    LineLink links[20];
    fill_links(links, 20);
    LineVecId id = line_vec_build(sys_of(&f), links, 20);
    LineLink got[20];
    EXPECT_EQ(line_vec_collect(sys_of(&f), id, got, 20), 20u);
    for (U32 i = 0; i < 20u; i++) EXPECT_EQ(line_link_eol(got[i]), line_link_eol(links[i]));
    drop(&f);
}

TEST(LineVecTree, QueriesRejectForeignRecordKinds) {
    Fixture f = fresh();
    LineLink links[2] = {line_link_empty(LineEolLf), line_link_empty(LineEolNone)};
    LineRopeId rope = line_rope_leaf_create(sys_of(&f), 1, nullptr, 0);
    LineVecId foreign{};
    foreign.v = rope.v;
    LineLink got{};
    EXPECT_FALSE(line_vec_line_at(sys_of(&f), foreign, 0, &got, nullptr));
    EXPECT_EQ(line_vec_collect(sys_of(&f), foreign, &got, 1), 0u);
    EXPECT_EQ(line_vec_replace_span(sys_of(&f), foreign, 0, 0, links, 2).v, 0u);
    drop(&f);
}

TEST(LineVecTree, EmptyLeafQueriesAndReplaceBuildFromZeroLines) {
    Fixture f = fresh();
    LineVecId empty = line_vec_leaf_create(sys_of(&f), 2, nullptr, 0);
    ASSERT_NE(empty.v, 0u);
    U32 start = 9;
    EXPECT_EQ(line_vec_line_of_units(sys_of(&f), empty, 0, &start), 0u);
    EXPECT_EQ(start, 0u);
    LineLink links[3];
    fill_links(links, 3);
    LineVecId built = line_vec_replace_span(sys_of(&f), empty, 0, 0, links, 3);
    ASSERT_NE(built.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), built), 3u);
    drop(&f);
}

TEST(LineVecTree, BuildAcceptsCountPastOldMaxLines) {
    Fixture f = fresh();
    LineLink links[16385];
    for (U32 i = 0; i < 16385u; i++) links[i] = line_link_empty(i + 1u == 16385u ? LineEolNone : LineEolLf);
    LineVecId id = line_vec_build(sys_of(&f), links, 16385);
    ASSERT_NE(id.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), id), 16385u);
    char err[80];
    EXPECT_TRUE(line_vec_check(sys_of(&f), id, true, err, 80)) << err;
    drop(&f);
}

TEST(LineVecTree, OwnedLeafRelocatesWhenClassGrows) {
    Fixture f = fresh();
    sys_of(&f)->write_version = 1;
    LineLink links[2];
    fill_links(links, 2);
    LineVecId id = line_vec_build(sys_of(&f), links, 2);
    ASSERT_NE(id.v, 0u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), id), 2);
    TextNodeHdl hdl = segment_record_hdl(sys_of(&f), id.v);
    SegmentId seg = text_node_hdl_segment(sys_of(&f)->hdls, hdl);
    U32 off = text_node_hdl_offset(sys_of(&f)->hdls, hdl);
    LineLink add[2] = {line_link_empty(LineEolCr), line_link_empty(LineEolNone)};
    LineVecId next = line_vec_replace_span(sys_of(&f), id, 0, 0, add, 2);
    ASSERT_EQ(next.v, id.v);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 3u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), next), 4);
    EXPECT_NE(text_node_hdl_offset(sys_of(&f)->hdls, hdl), off);
    SegmentRecord old_kind = segment_record_kind(segment_at(sys_of(&f), seg, off));
    EXPECT_EQ(old_kind, SegmentRecordFree);
    check_ok(&f, next);
    drop(&f);
}

TEST(LineVecTree, OwnedLeafRelocatesWhenClassShrinks) {
    Fixture f = fresh();
    sys_of(&f)->write_version = 1;
    LineLink links[5];
    fill_links(links, 5);
    LineVecId id = line_vec_build(sys_of(&f), links, 5);
    ASSERT_NE(id.v, 0u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), id), 8);
    TextNodeHdl hdl = segment_record_hdl(sys_of(&f), id.v);
    SegmentId seg = text_node_hdl_segment(sys_of(&f)->hdls, hdl);
    U32 off = text_node_hdl_offset(sys_of(&f)->hdls, hdl);
    LineVecId next = line_vec_replace_span(sys_of(&f), id, 2, 4, nullptr, 0);
    ASSERT_EQ(next.v, id.v);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 2u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), next), 2);
    EXPECT_NE(text_node_hdl_offset(sys_of(&f)->hdls, hdl), off);
    SegmentRecord old_kind = segment_record_kind(segment_at(sys_of(&f), seg, off));
    EXPECT_EQ(old_kind, SegmentRecordFree);
    check_ok(&f, next);
    drop(&f);
}

TEST(LineVecTree, OwnedLeafKeepsRecordWhenClassUnchanged) {
    Fixture f = fresh();
    sys_of(&f)->write_version = 1;
    LineLink links[3];
    fill_links(links, 3);
    LineVecId id = line_vec_build(sys_of(&f), links, 3);
    ASSERT_NE(id.v, 0u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), id), 4);
    TextNodeHdl hdl = segment_record_hdl(sys_of(&f), id.v);
    U32 off = text_node_hdl_offset(sys_of(&f)->hdls, hdl);
    LineLink add = line_link_empty(LineEolCr);
    LineVecId next = line_vec_replace_span(sys_of(&f), id, 1, 1, &add, 1);
    ASSERT_EQ(next.v, id.v);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 3u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), next), 4);
    EXPECT_EQ(text_node_hdl_offset(sys_of(&f)->hdls, hdl), off);
    check_ok(&f, next);
    drop(&f);
}

TEST(LineVecTree, OwnedInnerRelocatesWhenChildCountShrinks) {
    Fixture f = fresh();
    sys_of(&f)->write_version = 1;
    LineLink links[48];
    fill_links(links, 48);
    LineVecId id = line_vec_build(sys_of(&f), links, 48);
    ASSERT_NE(id.v, 0u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), id), 4);
    TextNodeHdl hdl = segment_record_hdl(sys_of(&f), id.v);
    SegmentId seg = text_node_hdl_segment(sys_of(&f)->hdls, hdl);
    U32 off = text_node_hdl_offset(sys_of(&f)->hdls, hdl);
    LineVecId next = line_vec_replace_span(sys_of(&f), id, 32, 47, nullptr, 0);
    ASSERT_EQ(next.v, id.v);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 32u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), next), 2);
    EXPECT_NE(text_node_hdl_offset(sys_of(&f)->hdls, hdl), off);
    SegmentRecord old_kind = segment_record_kind(segment_at(sys_of(&f), seg, off));
    EXPECT_EQ(old_kind, SegmentRecordFree);
    check_ok(&f, next);
    drop(&f);
}

TEST(LineVecTree, OwnedInnerGrowsToProportionalCap) {
    Fixture f = fresh();
    sys_of(&f)->write_version = 1;
    LineLink links[32];
    fill_links(links, 32);
    LineVecId id = line_vec_build(sys_of(&f), links, 32);
    ASSERT_NE(id.v, 0u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), id), 2);
    LineLink extra[16];
    fill_links(extra, 16);
    LineVecId next = line_vec_replace_span(sys_of(&f), id, 32, 31, extra, 16);
    ASSERT_NE(next.v, 0u);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 48u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), next), 4);
    check_ok(&f, next);
    drop(&f);
}

TEST(LineVecTree, OlderWriteKeepsPreviousLeafRecord) {
    Fixture f = fresh();
    sys_of(&f)->write_version = 1;
    LineLink links[2];
    fill_links(links, 2);
    LineVecId id = line_vec_build(sys_of(&f), links, 2);
    ASSERT_NE(id.v, 0u);
    sys_of(&f)->write_version = 2;
    LineLink add[2] = {line_link_empty(LineEolCr), line_link_empty(LineEolNone)};
    LineVecId next = line_vec_replace_span(sys_of(&f), id, 0, 0, add, 2);
    ASSERT_NE(next.v, 0u);
    EXPECT_NE(next.v, id.v);
    EXPECT_EQ(line_vec_lines(sys_of(&f), id), 2u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), id), 2);
    EXPECT_EQ(line_vec_lines(sys_of(&f), next), 3u);
    EXPECT_EQ(line_vec_cap(sys_of(&f), next), 4);
    check_ok(&f, id);
    check_ok(&f, next);
    drop(&f);
}

TEST(LineVecTree, OwnedLeafRewriteFailsWhenSegmentCannotGrow) {
    Fixture f = fresh();
    sys_of(&f)->write_version = 1;
    LineLink links[2];
    fill_links(links, 2);
    LineVecId id = line_vec_build(sys_of(&f), links, 2);
    ASSERT_NE(id.v, 0u);
    fill_segment(&f);
    LineLink add[2] = {line_link_empty(LineEolCr), line_link_empty(LineEolNone)};
    EXPECT_EQ(line_vec_replace_span(sys_of(&f), id, 0, 0, add, 2).v, 0u);
    unfill_segment();
    drop(&f);
}

TEST(LineVecTree, OwnedInnerRewriteFailsWhenSegmentCannotGrow) {
    Fixture f = fresh();
    sys_of(&f)->write_version = 1;
    LineLink links[48];
    fill_links(links, 48);
    LineVecId id = line_vec_build(sys_of(&f), links, 48);
    ASSERT_NE(id.v, 0u);
    fill_segment(&f);
    EXPECT_EQ(line_vec_replace_span(sys_of(&f), id, 32, 47, nullptr, 0).v, 0u);
    unfill_segment();
    drop(&f);
}

TEST(LineVecTree, QueriesRejectMissingLine) {
    Fixture f = fresh();
    LineLink links[20];
    fill_links(links, 20);
    LineVecId id = line_vec_build(sys_of(&f), links, 20);
    LineLink got{};
    EXPECT_FALSE(line_vec_line_at(sys_of(&f), id, 20, &got, nullptr));
    EXPECT_FALSE(line_vec_line_at(sys_of(&f), id, 0, nullptr, nullptr));
    EXPECT_EQ(line_vec_collect(sys_of(&f), LineVecId{}, &got, 1), 0u);
    drop(&f);
}
