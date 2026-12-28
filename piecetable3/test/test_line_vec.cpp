#include "line_node.hpp"
#include "line_node_store.hpp"
#include "segment_record.hpp"
#include "text_node_hdl_pool.hpp"
#include "piecetable3/state.hpp"
#include "text_rec_store.hpp"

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
    EXPECT_EQ(line_vec_units(sys_of(&f), id), 39u);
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
