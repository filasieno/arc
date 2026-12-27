#include "piecetable3/document.hpp"
#include "piecetable3/line_node.hpp"
#include "piecetable3/text_document_system.hpp"
#include "text_document_system_store.hpp"
#include "piecetable3/segment_pool.hpp"
#include "piecetable3/text_node_hdl_pool.hpp"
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
    text_system_gc_begin(state);
    EXPECT_EQ(text_node_hdl_color(state->text.hdls, tree), TextNodeWhite);
    EXPECT_TRUE(text_system_gc_pending(state));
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
    TextNodeHdl extra = text_node_create(state->text.segs, state->text.hdls, TextNodeInline, 48, 1);
    ASSERT_TRUE(text_node_hdl_free(state->text.hdls, extra));
    text_system_collect(state);
    EXPECT_TRUE(text_system_has(state, id));
    arc_state_destroy(state);
}

TEST(Gc, CompactMovesLiveNodesFromSparseSegment) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"abcd", 4, 0);
    TextNodeHdl tree = text_system_tree(state, id);
    while (segment_pool_count(state->text.segs) < 2u) {
        TextNodeHdl h = text_node_create(state->text.segs, state->text.hdls, TextNodeLeaf16, 512, 1);
        ASSERT_FALSE(text_node_hdl_is_none(h));
        ASSERT_TRUE(text_node_hdl_free(state->text.hdls, h));
    }
    TextNodeHdl keep = text_node_create(state->text.segs, state->text.hdls, TextNodeLeaf16, 512, 1);
    ASSERT_FALSE(text_node_hdl_is_none(keep));
    text_system_collect(state);
    EXPECT_TRUE(text_node_hdl_live(state->text.hdls, tree));
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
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
