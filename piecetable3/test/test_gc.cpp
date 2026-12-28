#include "piecetable3/document.hpp"
#include "line_node.hpp"
#include "piecetable3/text_document_system.hpp"
#include "text_document_system_store.hpp"
#include "segment_pool.hpp"
#include "segment_record.hpp"
#include "text_node_hdl_pool.hpp"
#include "text_node_hdl_pool_store.hpp"
#include "text_rec_store.hpp"

#include <gtest/gtest.h>
#include <string.h>

using namespace piecetable3;

static ArcState* fresh() {
    ArcState* state = arc_state_create();
    EXPECT_NE(state, nullptr);
    return state;
}

TEST(Gc, BeginPaintsLiveHandlesWhite) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"abcd", 4, 0);
    TextNodeHdl tree = text_system_tree(state, id);
    text_system_collect(state);
    EXPECT_EQ(text_node_hdl_color(state->text.hdls, tree), TextNodeBlack);
    text_system_gc_begin(state);
    EXPECT_EQ(text_node_hdl_color(state->text.hdls, tree), TextNodeBlack);
    EXPECT_TRUE(text_system_gc_pending(state));
    U32 guard = 0;
    while (text_node_hdl_color(state->text.hdls, tree) != TextNodeWhite && guard < 10000u) {
        text_system_gc_step(state, 1);
        guard += 1u;
    }
    EXPECT_EQ(text_node_hdl_color(state->text.hdls, tree), TextNodeWhite);
    arc_state_destroy(state);
}

TEST(Gc, BeginStaysWithinOneBudgetStep) {
    ArcState* state = fresh();
    text_system_open(state, (const U8*)"abcd", 4, 0);
    text_system_collect(state);
    text_system_gc_begin(state);
    EXPECT_EQ(text_system_gc_step(state, 1), 1u);
    EXPECT_TRUE(text_system_gc_pending(state));
    arc_state_destroy(state);
}

TEST(Gc, MutateLiveTreeBetweenMarkStepsKeepsNewNodes) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"abcd\nefgh\nijkl", 14, 0);
    text_system_gc_begin(state);
    for (U32 i = 0; i < 4u && text_system_gc_pending(state); i++) text_system_gc_step(state, 1);
    ASSERT_TRUE(text_system_change_full(state, id, (const U8*)"zzzz\nyyyy\nxxxx", 14, 1));
    TextNodeHdl tree = text_system_tree(state, id);
    while (text_system_gc_pending(state)) text_system_gc_step(state, 8);
    EXPECT_TRUE(text_node_hdl_live(state->text.hdls, tree));
    U8 out[32];
    EXPECT_EQ(text_system_get_text(state, id, out, 32), 14u);
    EXPECT_EQ(memcmp(out, "zzzz\nyyyy\nxxxx", 14), 0);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Gc, DroppedVersionIsCollectedAfterMutateDuringMark) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"abcd", 4, 0);
    TextNodeHdl old = text_system_tree(state, id);
    text_system_gc_begin(state);
    U32 guard = 0;
    while (text_system_gc_pending(state) && state->text.gc_phase != 1u && guard < 10000u) {
        text_system_gc_step(state, 1);
        guard += 1u;
    }
    ASSERT_EQ(state->text.gc_phase, 1u);
    ASSERT_TRUE(text_system_change_full(state, id, (const U8*)"zzzz", 4, 1));
    ASSERT_TRUE(text_system_drop_old_versions(state, id));
    TextNodeHdl now = text_system_tree(state, id);
    while (text_system_gc_pending(state)) text_system_gc_step(state, 8);
    EXPECT_TRUE(text_node_hdl_live(state->text.hdls, now));
    text_system_collect(state);
    EXPECT_TRUE(text_node_hdl_live(state->text.hdls, now));
    EXPECT_FALSE(text_node_hdl_live(state->text.hdls, old));
    arc_state_destroy(state);
}

TEST(Gc, MarkStepPushesRootAndStopsAtBudget) {
    ArcState* state = fresh();
    text_system_open(state, (const U8*)"abcd", 4, 0);
    text_system_gc_begin(state);
    EXPECT_EQ(text_system_gc_step(state, 1), 1u);
    EXPECT_TRUE(text_system_gc_pending(state));
    arc_state_destroy(state);
}

TEST(Gc, FullCollectKeepsLiveTree) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"abcd\\nefgh", 9, 0);
    TextNodeHdl tree = text_system_tree(state, id);
    text_system_collect(state);
    EXPECT_TRUE(text_node_hdl_live(state->text.hdls, tree));
    EXPECT_FALSE(text_system_gc_pending(state));
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Gc, ClosedDocumentFreesOldAndNewTrees) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"abcd", 4, 0);
    TextNodeHdl old = text_system_tree(state, id);
    ASSERT_TRUE(text_system_change_full(state, id, (const U8*)"zzzz", 4, 1));
    TextNodeHdl now = text_system_tree(state, id);
    EXPECT_NE(old.v, now.v);
    ASSERT_TRUE(text_system_close(state, id));
    text_system_collect(state);
    EXPECT_FALSE(text_node_hdl_live(state->text.hdls, old));
    EXPECT_FALSE(text_node_hdl_live(state->text.hdls, now));
    arc_state_destroy(state);
}

TEST(Gc, ZeroBudgetDoesNothing) {
    ArcState* state = fresh();
    text_system_open(state, (const U8*)"a", 1, 0);
    EXPECT_EQ(text_system_gc_step(state, 0), 0u);
    arc_state_destroy(state);
}

TEST(Gc, SweepAndCompactPhasesRunAfterMark) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"abcdefghijklmnopqr", 18, 0);
    ASSERT_TRUE(text_system_change_full(state, id, (const U8*)"xy", 2, 1));
    ASSERT_TRUE(text_system_close(state, id));
    text_system_gc_begin(state);
    U32 steps = 0;
    while (text_system_gc_pending(state) && steps < 10000u) {
        text_system_gc_step(state, 1);
        steps += 1u;
    }
    EXPECT_FALSE(text_system_gc_pending(state));
    EXPECT_GT(steps, 2u);
    arc_state_destroy(state);
}

TEST(Gc, RopeNodesStayReachableFromRoot) {
    ArcState* state = fresh();
    char text[40];
    memset(text, 'q', 32);
    TextDocId id = text_system_open(state, (const U8*)text, 32, 0);
    text_system_collect(state);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    U8 out[40];
    EXPECT_EQ(text_system_get_text(state, id, out, 40), 32u);
    arc_state_destroy(state);
}

TEST(Gc, NullStateIsSafe) {
    text_system_gc_begin(nullptr);
    EXPECT_EQ(text_system_gc_step(nullptr, 4), 0u);
    EXPECT_FALSE(text_system_gc_pending(nullptr));
    text_system_collect(nullptr);
}

TEST(Gc, FreedHandleIsSkippedWhilePaintingWhite) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"abcd", 4, 0);
    LineLink links[2] = {line_link_empty(LineEolNone), line_link_empty(LineEolNone)};
    LineVecId extra = line_vec_leaf_create(&state->text, 2, links, 2);
    TextNodeHdl extra_hdl = segment_record_hdl(&state->text, extra.v);
    ASSERT_TRUE(text_node_hdl_free(state->text.hdls, extra_hdl));
    text_system_collect(state);
    EXPECT_TRUE(text_system_has(state, id));
    arc_state_destroy(state);
}

TEST(Gc, CompactMovesLiveNodesFromSparseSegment) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"abcd", 4, 0);
    TextNodeHdl tree = text_system_tree(state, id);
    SegmentId before = text_node_hdl_segment(state->text.hdls, tree);
    LineLink links[16];
    for (U32 i = 0; i < 16u; i++) links[i] = line_link_empty(LineEolLf);
    U32 guard = 0;
    while (segment_count(&state->text) < 2u && guard < 20000u) {
        ASSERT_NE(line_vec_leaf_create(&state->text, 16, links, 16).v, 0u);
        guard += 1u;
    }
    EXPECT_EQ(before.v, 1u);
    text_system_collect(state);
    EXPECT_TRUE(text_node_hdl_live(state->text.hdls, tree));
    EXPECT_NE(text_node_hdl_segment(state->text.hdls, tree).v, before.v);
    EXPECT_GE(segment_free_count(&state->text), 1u);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    EXPECT_TRUE(segment_check(&state->text, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Gc, ClosedDocumentRootsAreNotMarked) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"abcd", 4, 0);
    TextNodeHdl tree = text_system_tree(state, id);
    ASSERT_TRUE(text_system_close(state, id));
    text_system_collect(state);
    EXPECT_FALSE(text_node_hdl_live(state->text.hdls, tree));
    arc_state_destroy(state);
}
