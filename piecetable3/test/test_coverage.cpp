#include "piecetable3/state.hpp"
#include "piecetable3/text_rec.hpp"
#include "text_rec_store.hpp"

#include "ecs/arena.hpp"

#include <gtest/gtest.h>
#include <string.h>
#include <sys/mman.h>

using namespace piecetable3;

namespace piecetable3 {
extern U32 piecetable3_test_fail_map;
extern U32 piecetable3_test_fail_recs_create;
extern U32 piecetable3_test_fail_table_init;
extern U32 piecetable3_test_fail_cover_grow;
extern U32 piecetable3_test_fail_commit;
extern U32 piecetable3_test_fail_meminfo;
extern U32 piecetable3_test_fail_grow_target;
}

static ArcState* fresh() {
    ArcState* state = arc_state_create();
    EXPECT_NE(state, nullptr);
    return state;
}

static void reset_hooks() {
    piecetable3_test_fail_map = 0;
    piecetable3_test_fail_recs_create = 0;
    piecetable3_test_fail_table_init = 0;
    piecetable3_test_fail_cover_grow = 0;
    piecetable3_test_fail_commit = 0;
    piecetable3_test_fail_meminfo = 0;
    piecetable3_test_fail_grow_target = 0;
    pe::ecs_test_fail_map = 0;
    pe::ecs_test_fail_alloc = pe::id_none();
    pe::ecs_test_fail_mremap = false;
    pe::ecs_test_fail_remap_map = false;
}

TEST(Coverage, DefaultCreateAndNullDestroy) {
    reset_hooks();
    ArcState* state = arc_state_create();
    ASSERT_NE(state, nullptr);
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u);
    arc_state_destroy(state);
    arc_state_destroy(nullptr);
}

TEST(Coverage, CreateRoundsSmallCap) {
    reset_hooks();
    ArcState* state = arc_state_create_cap(100);
    ASSERT_NE(state, nullptr);
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u);
    arc_state_destroy(state);
}

TEST(Coverage, CreateFailsWhenStateMapFails) {
    reset_hooks();
    piecetable3_test_fail_map = 1;
    EXPECT_EQ(arc_state_create_cap(4096), nullptr);
    reset_hooks();
}

TEST(Coverage, CreateFailsWhenBytesProbeFails) {
    reset_hooks();
    pe::ecs_test_fail_map = 1;
    EXPECT_EQ(arc_state_create_cap(4096), nullptr);
    reset_hooks();
}

TEST(Coverage, CreateFailsWhenBytesArenaFails) {
    reset_hooks();
    pe::ecs_test_fail_map = 2;
    EXPECT_EQ(arc_state_create_cap(4096), nullptr);
    reset_hooks();
}

TEST(Coverage, CreateFailsWhenRecordArenaFails) {
    reset_hooks();
    piecetable3_test_fail_recs_create = 1;
    EXPECT_EQ(arc_state_create_cap(4096), nullptr);
    reset_hooks();
}

TEST(Coverage, CreateFailsWhenTableInitFails) {
    reset_hooks();
    piecetable3_test_fail_table_init = 1;
    EXPECT_EQ(arc_state_create_cap(4096), nullptr);
    reset_hooks();
}

TEST(Coverage, StoreRejectsNullAndEmptyIo) {
    reset_hooks();
    ArcState* state = fresh();
    char buf[4] = {1, 2, 3, 4};
    EXPECT_EQ(textdoc_doc_store_size(nullptr), 0u);
    EXPECT_EQ(textdoc_doc_store_read(nullptr, 0, buf, 4), 0u);
    EXPECT_EQ(textdoc_doc_store_read(state, 0, nullptr, 4), 0u);
    EXPECT_EQ(textdoc_doc_store_read(state, 0, buf, 0), 0u);
    EXPECT_EQ(textdoc_doc_store_read(state, 4096, buf, 4), 0u);
    EXPECT_EQ(textdoc_doc_store_write(nullptr, 0, buf, 4), 0u);
    EXPECT_EQ(textdoc_doc_store_write(state, 0, nullptr, 4), 0u);
    EXPECT_EQ(textdoc_doc_store_write(state, 0, buf, 0), 0u);
    EXPECT_EQ(textdoc_doc_store_write(state, 4096, buf, 4), 0u);
    EXPECT_FALSE(textdoc_doc_store_truncate(nullptr, 4096));
    arc_state_destroy(state);
}

TEST(Coverage, StoreClampsReadWriteAndKeepsSameTruncate) {
    reset_hooks();
    ArcState* state = fresh();
    const char text[] = "abcd";
    ASSERT_EQ(textdoc_doc_store_write(state, 4094, text, 4), 2u);
    char out[4];
    memset(out, 0, sizeof(out));
    EXPECT_EQ(textdoc_doc_store_read(state, 4094, out, 4), 2u);
    EXPECT_EQ(out[0], 'a');
    EXPECT_EQ(out[1], 'b');
    EXPECT_TRUE(textdoc_doc_store_truncate(state, 100));
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u);
    arc_state_destroy(state);
}

TEST(Coverage, TruncateGrowFailsWhenResizeFails) {
    reset_hooks();
    ArcState* state = fresh();
    pe::ecs_test_fail_alloc = 0;
    EXPECT_FALSE(textdoc_doc_store_truncate(state, 9000));
    reset_hooks();
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u);
    arc_state_destroy(state);
}

TEST(Coverage, TruncateShrinkKeepsWildBlock) {
    reset_hooks();
    ArcState* state = fresh();
    U64 size = textdoc_doc_store_size(state);
    TextRecId live = text_rec_alloc(state, size);
    ASSERT_FALSE(text_rec_is_none(live));
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 9000));
    EXPECT_EQ(text_rec_table_used(state), 2u);
    TextRecId wild = text_rec_rightmost(state);
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 8192));
    EXPECT_EQ(textdoc_doc_store_size(state), 8192u);
    EXPECT_EQ(text_rec_table_used(state), 2u);
    EXPECT_EQ(text_rec_rightmost(state).v, wild.v);
    EXPECT_EQ(text_rec_rightmost(state).gen, wild.gen);
    EXPECT_EQ(text_rec_refcount(state, wild), 0u);
    EXPECT_GT(text_rec_size(state, wild), 0u);
    EXPECT_EQ(text_rec_refcount(state, live), 1u);
    arc_state_destroy(state);
}

TEST(Coverage, RecordApisRejectNullAndInvalidIds) {
    reset_hooks();
    ArcState* state = fresh();
    TextRecId none = text_rec_none();
    TextRecId bad{};
    bad.v = 99;
    bad.gen = 1;
    char buf[4];
    EXPECT_TRUE(text_rec_is_none(none));
    EXPECT_EQ(none.v, 0u);
    EXPECT_EQ(state->text.table.slots > 0u, true);
    EXPECT_EQ(((TextRec*)state->text.recs.ptr)[0].live, 0u);
    EXPECT_TRUE(text_rec_is_none(text_rec_alloc(nullptr, 8)));
    EXPECT_TRUE(text_rec_is_none(text_rec_alloc(state, 0)));
    EXPECT_FALSE(text_rec_free(nullptr, none));
    EXPECT_FALSE(text_rec_free(state, none));
    EXPECT_FALSE(text_rec_free(state, bad));
    EXPECT_FALSE(text_rec_retain(nullptr, none));
    EXPECT_FALSE(text_rec_retain(state, none));
    EXPECT_FALSE(text_rec_compact_step(nullptr));
    EXPECT_FALSE(text_rec_compact(nullptr));
    EXPECT_TRUE(text_rec_is_none(text_rec_iter_first(nullptr)));
    EXPECT_TRUE(text_rec_is_none(text_rec_iter_next(nullptr, none)));
    EXPECT_TRUE(text_rec_is_none(text_rec_iter_next(state, none)));
    EXPECT_TRUE(text_rec_is_none(text_rec_leftmost(nullptr)));
    EXPECT_TRUE(text_rec_is_none(text_rec_rightmost(nullptr)));
    EXPECT_EQ(text_rec_off(nullptr, none), 0u);
    EXPECT_EQ(text_rec_off(state, none), 0u);
    EXPECT_EQ(text_rec_size(nullptr, none), 0u);
    EXPECT_EQ(text_rec_size(state, bad), 0u);
    EXPECT_EQ(text_rec_refcount(nullptr, none), 0u);
    EXPECT_EQ(text_rec_refcount(state, none), 0u);
    EXPECT_EQ(text_rec_read(nullptr, none, 0, buf, 4), 0u);
    EXPECT_EQ(text_rec_write(nullptr, none, 0, buf, 4), 0u);
    EXPECT_EQ(text_rec_table_cap(nullptr), 0u);
    EXPECT_EQ(text_rec_table_used(nullptr), 0u);
    EXPECT_EQ(text_rec_table_free(nullptr), 0u);
    EXPECT_FALSE(text_rec_stats(nullptr, nullptr));
    EXPECT_FALSE(text_rec_stats(state, nullptr));
    TextRecStats stats{};
    EXPECT_FALSE(text_rec_stats(nullptr, &stats));
    EXPECT_TRUE(text_rec_stats(state, &stats));
    EXPECT_EQ(stats.used_bytes, 0u);
    EXPECT_EQ(stats.unused_bytes, 4096u);
    EXPECT_GT(text_rec_table_cap(state), 0u);
    arc_state_destroy(state);
}

TEST(Coverage, RecordReadWriteClampAndRejectZeroOrFreed) {
    reset_hooks();
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 4);
    ASSERT_EQ(text_rec_write(state, a, 0, "wxyz", 4), 4u);
    char out[4];
    EXPECT_EQ(text_rec_read(state, a, 2, out, 4), 2u);
    EXPECT_EQ(text_rec_write(state, a, 2, "QR", 2), 2u);
    EXPECT_EQ(text_rec_read(state, a, 4, out, 4), 0u);
    EXPECT_EQ(text_rec_write(state, a, 4, "Q", 1), 0u);
    ASSERT_TRUE(text_rec_free(state, a));
    EXPECT_EQ(text_rec_read(state, a, 0, out, 4), 0u);
    EXPECT_EQ(text_rec_write(state, a, 0, "Q", 1), 0u);
    EXPECT_FALSE(text_rec_retain(state, a));
    EXPECT_FALSE(text_rec_free(state, a));
    arc_state_destroy(state);
}

TEST(Coverage, AllocGrowsWhenWildRemainderIsTooSmall) {
    reset_hooks();
    ArcState* state = fresh();
    U64 size = textdoc_doc_store_size(state);
    TextRecId a = text_rec_alloc(state, size - 8u);
    ASSERT_FALSE(text_rec_is_none(a));
    EXPECT_EQ(text_rec_size(state, text_rec_rightmost(state)), 8u);
    TextRecId b = text_rec_alloc(state, 16);
    ASSERT_FALSE(text_rec_is_none(b));
    EXPECT_EQ(text_rec_off(state, b), size - 8u);
    EXPECT_GT(textdoc_doc_store_size(state), size);
    arc_state_destroy(state);
}

TEST(Coverage, ExactWildAllocGrowsAndKeepsWild) {
    reset_hooks();
    ArcState* state = fresh();
    TextRecId wild = text_rec_rightmost(state);
    TextRecId a = text_rec_alloc(state, textdoc_doc_store_size(state));
    ASSERT_FALSE(text_rec_is_none(a));
    EXPECT_GT(textdoc_doc_store_size(state), 4096u);
    EXPECT_EQ(text_rec_table_used(state), 2u);
    EXPECT_EQ(text_rec_rightmost(state).v, wild.v);
    EXPECT_EQ(text_rec_rightmost(state).gen, wild.gen);
    EXPECT_EQ(text_rec_refcount(state, wild), 0u);
    EXPECT_GT(text_rec_size(state, wild), 0u);
    arc_state_destroy(state);
}

TEST(Coverage, RecordTableGrowsAfterManySplits) {
    reset_hooks();
    ArcState* state = fresh();
    U32 cap = text_rec_table_cap(state);
    for (U32 i = 0; i < cap; i++) {
        TextRecId id = text_rec_alloc(state, 8);
        ASSERT_FALSE(text_rec_is_none(id));
    }
    EXPECT_GT(text_rec_table_cap(state), cap);
    EXPECT_EQ(state->text.recs.cap, 8192u);
    arc_state_destroy(state);
}

TEST(Coverage, CompactStepLeavesLiveNeighborUnmerged) {
    reset_hooks();
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 8);
    TextRecId b = text_rec_alloc(state, 8);
    TextRecId c = text_rec_alloc(state, 8);
    ASSERT_TRUE(text_rec_free(state, a));
    ASSERT_TRUE(text_rec_compact_step(state));
    EXPECT_EQ(text_rec_off(state, b), 0u);
    EXPECT_EQ(text_rec_refcount(state, c), 1u);
    arc_state_destroy(state);
}

TEST(Coverage, CheckInvariantsRejectsNullAndTruncatesError) {
    reset_hooks();
    char err[2];
    err[0] = 'x';
    err[1] = 'y';
    EXPECT_FALSE(text_rec_check_invariants(nullptr, err, 2));
    EXPECT_EQ(err[0], 's');
    EXPECT_EQ(err[1], 0);
    EXPECT_FALSE(text_rec_check_invariants(nullptr, nullptr, 8));
    EXPECT_FALSE(text_rec_check_invariants(nullptr, err, 0));
}

TEST(Coverage, InternalInitAndCoverRejectBadArgs) {
    reset_hooks();
    TextRecTable table{};
    pe::EcsArena arena{};
    EXPECT_FALSE(text_rec_table_init(nullptr, &arena, 4096));
    EXPECT_FALSE(text_rec_table_init(&table, nullptr, 4096));
    EXPECT_FALSE(text_rec_table_init(&table, &arena, 4096));
    EXPECT_FALSE(text_rec_table_init(&table, &arena, 0));
    EXPECT_FALSE(text_rec_table_cover_grow(nullptr, 8192));
    EXPECT_FALSE(text_rec_table_can_cover_grow(nullptr, 8192));
    EXPECT_FALSE(text_rec_table_cover_shrink(nullptr, 4096));
    ArcState* state = fresh();
    EXPECT_FALSE(text_rec_table_can_cover_grow(state, 100));
    EXPECT_TRUE(text_rec_table_can_cover_grow(state, state->text.size));
    EXPECT_FALSE(text_rec_table_cover_grow(state, 100));
    EXPECT_TRUE(text_rec_table_cover_grow(state, state->text.size));
    EXPECT_FALSE(text_rec_table_cover_shrink(state, 0));
    EXPECT_FALSE(text_rec_table_cover_shrink(state, state->text.size + 1u));
    EXPECT_TRUE(text_rec_table_cover_shrink(state, state->text.size));
    EXPECT_TRUE(text_rec_table_cover_shrink(state, 2048));
    EXPECT_FALSE(text_rec_table_cover_shrink(state, 1024));
    text_rec_table_cover_shrink_abort(state);
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u);
    text_rec_table_cover_shrink_commit(nullptr);
    text_rec_table_cover_shrink_abort(nullptr);
    text_rec_table_cover_shrink_commit(state);
    text_rec_table_cover_shrink_abort(state);
    text_rec_debug_check(nullptr, "null");
    arc_state_destroy(state);
}

TEST(Coverage, SlotGenerationWrapRetiresSlot) {
    reset_hooks();
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 16);
    TextRecId b = text_rec_alloc(state, 16);
    ASSERT_TRUE(text_rec_free(state, a));
    ASSERT_TRUE(text_rec_free(state, b));
    ASSERT_TRUE(text_rec_compact(state));
    ASSERT_GT(state->text.table.free, 0u);
    TextRec* rec = (TextRec*)state->text.table.arena->ptr;
    TextRecId x = text_rec_alloc(state, 16);
    U32 slot = state->text.table.free_head;
    rec[slot].gen = 0xffffffffu;
    TextRecId c = text_rec_alloc(state, 16);
    ASSERT_FALSE(text_rec_is_none(x));
    ASSERT_FALSE(text_rec_is_none(c));
    EXPECT_EQ(c.v, slot);
    ASSERT_TRUE(text_rec_free(state, x));
    ASSERT_TRUE(text_rec_free(state, c));
    ASSERT_TRUE(text_rec_compact(state));
    EXPECT_EQ(rec[slot].gen, 0u);
    EXPECT_EQ(rec[slot].live, 0u);
    TextRecId again = text_rec_alloc(state, 16);
    ASSERT_FALSE(text_rec_is_none(again));
    EXPECT_NE(again.v, slot);
    ASSERT_TRUE(text_rec_free(state, again));
    ASSERT_TRUE(text_rec_compact(state));
    arc_state_destroy(state);
}

TEST(Coverage, StaleIdStaysInvalidAfterGenerationWrap) {
    reset_hooks();
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 16);
    TextRecId b = text_rec_alloc(state, 16);
    ASSERT_FALSE(text_rec_is_none(a));
    ASSERT_FALSE(text_rec_is_none(b));
    ASSERT_EQ(b.gen, 1u);
    ASSERT_TRUE(text_rec_free(state, a));
    ASSERT_TRUE(text_rec_free(state, b));
    ASSERT_TRUE(text_rec_compact(state));
    TextRec* rec = (TextRec*)state->text.table.arena->ptr;
    TextRecId x = text_rec_alloc(state, 16);
    U32 slot = state->text.table.free_head;
    rec[slot].gen = 0xffffffffu;
    TextRecId c = text_rec_alloc(state, 16);
    ASSERT_FALSE(text_rec_is_none(x));
    ASSERT_FALSE(text_rec_is_none(c));
    ASSERT_EQ(c.v, slot);
    ASSERT_EQ(c.gen, 0xffffffffu);
    ASSERT_TRUE(text_rec_free(state, x));
    ASSERT_TRUE(text_rec_free(state, c));
    ASSERT_TRUE(text_rec_compact(state));
    TextRecId reused = text_rec_none();
    for (U32 i = 0; i < 8; i++) {
        TextRecId id = text_rec_alloc(state, 16);
        if (text_rec_is_none(id)) break;
        if (id.v == slot) {
            reused = id;
            break;
        }
    }
    if (!text_rec_is_none(reused)) {
        ASSERT_EQ(text_rec_write(state, reused, 0, "REUSED-SLOT-BYTE", 16), 16u);
    }
    TextRecId stale{slot, 1};
    char out[16];
    memset(out, 0, sizeof(out));
    EXPECT_EQ(text_rec_read(state, stale, 0, out, 16), 0u);
    EXPECT_EQ(text_rec_refcount(state, stale), 0u);
    EXPECT_EQ(text_rec_size(state, stale), 0u);
    EXPECT_EQ(text_rec_read(state, b, 0, out, 16), 0u);
    EXPECT_EQ(text_rec_refcount(state, b), 0u);
    arc_state_destroy(state);
}

static void expect_broken(ArcState* state, const char* needle) {
    char err[80];
    err[0] = 0;
    EXPECT_FALSE(text_rec_check_invariants(state, err, 80));
    EXPECT_STREQ(err, needle);
}

TEST(Coverage, InvariantsDetectBrokenEnds) {
    reset_hooks();
    ArcState* state = fresh();
    U32 root = state->text.table.root;
    state->text.table.root = text_rec_none_index();
    expect_broken(state, "ends");
    state->text.table.root = root;
    arc_state_destroy(state);
}

TEST(Coverage, InvariantsDetectBrokenRootParent) {
    reset_hooks();
    ArcState* state = fresh();
    TextRec* rec = (TextRec*)state->text.table.arena->ptr;
    rec[state->text.table.root].parent = state->text.table.root;
    expect_broken(state, "root parent");
    rec[state->text.table.root].parent = text_rec_none_index();
    arc_state_destroy(state);
}

TEST(Coverage, InvariantsDetectBrokenLeftmost) {
    reset_hooks();
    ArcState* state = fresh();
    ASSERT_FALSE(text_rec_is_none(text_rec_alloc(state, 16)));
    U32 left = state->text.table.left;
    state->text.table.left = state->text.table.right;
    expect_broken(state, "leftmost or rightmost");
    state->text.table.left = left;
    arc_state_destroy(state);
}

TEST(Coverage, InvariantsDetectBrokenParentLink) {
    reset_hooks();
    ArcState* state = fresh();
    ASSERT_FALSE(text_rec_is_none(text_rec_alloc(state, 16)));
    TextRec* rec = (TextRec*)state->text.table.arena->ptr;
    U32 child = rec[state->text.table.root].left != text_rec_none_index() ? rec[state->text.table.root].left : rec[state->text.table.root].right;
    U32 parent = rec[child].parent;
    rec[child].parent = child;
    expect_broken(state, "parent");
    rec[child].parent = parent;
    arc_state_destroy(state);
}

TEST(Coverage, InvariantsDetectBrokenOffset) {
    reset_hooks();
    ArcState* state = fresh();
    TextRec* rec = (TextRec*)state->text.table.arena->ptr;
    rec[state->text.table.root].off = 1;
    expect_broken(state, "record offset");
    rec[state->text.table.root].off = 0;
    arc_state_destroy(state);
}

TEST(Coverage, InvariantsDetectZeroSize) {
    reset_hooks();
    ArcState* state = fresh();
    TextRec* rec = (TextRec*)state->text.table.arena->ptr;
    U64 size = rec[state->text.table.root].size;
    rec[state->text.table.root].size = 0;
    expect_broken(state, "record size");
    rec[state->text.table.root].size = size;
    arc_state_destroy(state);
}

TEST(Coverage, InvariantsDetectBrokenOffsetOrder) {
    reset_hooks();
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 16);
    ASSERT_FALSE(text_rec_is_none(a));
    TextRec* rec = (TextRec*)state->text.table.arena->ptr;
    U32 left = rec[state->text.table.root].left != text_rec_none_index() ? rec[state->text.table.root].left : a.v;
    U64 off = rec[left].off;
    rec[left].off = rec[state->text.table.root].off + rec[state->text.table.root].size;
    expect_broken(state, "record offset");
    rec[left].off = off;
    arc_state_destroy(state);
}

TEST(Coverage, InvariantsDetectBrokenHeight) {
    reset_hooks();
    ArcState* state = fresh();
    TextRec* rec = (TextRec*)state->text.table.arena->ptr;
    rec[state->text.table.root].height = 9;
    expect_broken(state, "height");
    rec[state->text.table.root].height = 1;
    arc_state_destroy(state);
}

TEST(Coverage, InvariantsDetectBrokenBalance) {
    reset_hooks();
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 8);
    TextRecId b = text_rec_alloc(state, 8);
    TextRecId c = text_rec_alloc(state, 8);
    ASSERT_FALSE(text_rec_is_none(a));
    ASSERT_FALSE(text_rec_is_none(b));
    ASSERT_FALSE(text_rec_is_none(c));
    TextRec* rec = (TextRec*)state->text.table.arena->ptr;
    U32 n0 = a.v;
    U32 n1 = b.v;
    U32 n2 = c.v;
    U32 n3 = state->text.table.right;
    U32 none = text_rec_none_index();
    rec[n3].parent = none;
    rec[n3].left = n2;
    rec[n3].right = none;
    rec[n3].height = 4;
    rec[n2].parent = n3;
    rec[n2].left = n1;
    rec[n2].right = none;
    rec[n2].height = 3;
    rec[n1].parent = n2;
    rec[n1].left = n0;
    rec[n1].right = none;
    rec[n1].height = 2;
    rec[n0].parent = n1;
    rec[n0].left = none;
    rec[n0].right = none;
    rec[n0].height = 1;
    state->text.table.root = n3;
    state->text.table.left = n0;
    state->text.table.right = n3;
    expect_broken(state, "balance");
    EXPECT_DEATH(arc_state_destroy(state), "TEXTDOC_DEBUG_SLOW");
}

TEST(Coverage, InvariantsDetectBrokenCoverAndUsed) {
    reset_hooks();
    ArcState* state = fresh();
    U64 size = state->text.size;
    state->text.size = size + 1u;
    expect_broken(state, "cover");
    state->text.size = size;
    U64 extent = state->text.extent;
    state->text.extent = 0;
    expect_broken(state, "extent");
    state->text.extent = extent + 1u;
    expect_broken(state, "extent");
    state->text.extent = extent;
    U32 used = state->text.table.used;
    state->text.table.used = used + 1u;
    expect_broken(state, "used");
    state->text.table.used = used;
    arc_state_destroy(state);
}

TEST(Coverage, InvariantsDetectBrokenFreeList) {
    reset_hooks();
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 16);
    TextRecId b = text_rec_alloc(state, 16);
    ASSERT_TRUE(text_rec_free(state, a));
    ASSERT_TRUE(text_rec_free(state, b));
    ASSERT_TRUE(text_rec_compact(state));
    ASSERT_GT(state->text.table.free, 0u);
    TextRec* rec = (TextRec*)state->text.table.arena->ptr;
    U32 head = state->text.table.free_head;
    rec[head].live = 1;
    expect_broken(state, "free list");
    rec[head].live = 0;
    U32 free_n = state->text.table.free;
    state->text.table.free = free_n + 1u;
    expect_broken(state, "free count");
    state->text.table.free = free_n;
    rec[head].next_free = head;
    expect_broken(state, "free cycle");
    rec[head].next_free = text_rec_none_index();
    state->text.table.free = 0;
    state->text.table.free_head = text_rec_none_index();
    arc_state_destroy(state);
}

TEST(Coverage, InvariantsDetectDeadTreeIndex) {
    reset_hooks();
    ArcState* state = fresh();
    TextRec* rec = (TextRec*)state->text.table.arena->ptr;
    rec[state->text.table.root].live = 0;
    expect_broken(state, "record index");
    rec[state->text.table.root].live = 1;
    arc_state_destroy(state);
}

TEST(Coverage, InvariantsDetectBrokenStats) {
    reset_hooks();
    ArcState* state = fresh();
    ASSERT_FALSE(text_rec_is_none(text_rec_alloc(state, 32)));
    U32 free_blocks = state->text.table.free_blocks;
    state->text.table.free_blocks = free_blocks + 1u;
    expect_broken(state, "block stats");
    state->text.table.free_blocks = free_blocks;
    U32 live_blocks = state->text.table.live_blocks;
    state->text.table.live_blocks = live_blocks + 1u;
    expect_broken(state, "block stats");
    state->text.table.live_blocks = live_blocks;
    U64 used_bytes = state->text.table.used_bytes;
    state->text.table.used_bytes = used_bytes + 1u;
    expect_broken(state, "byte stats");
    state->text.table.used_bytes = used_bytes;
    U64 unused_bytes = state->text.table.unused_bytes;
    state->text.table.unused_bytes = unused_bytes + 1u;
    expect_broken(state, "byte stats");
    state->text.table.unused_bytes = unused_bytes;
    arc_state_destroy(state);
}

TEST(Coverage, DebugSlowTrapsOnBrokenTree) {
    reset_hooks();
    ASSERT_DEATH({
        ArcState* state = arc_state_create_cap(4096);
        state->text.table.root = text_rec_none_index();
        text_rec_table_used(state);
    }, "TEXTDOC_DEBUG_SLOW");
}

TEST(Coverage, StaleAndDeadRecordIdsAreRejected) {
    reset_hooks();
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 16);
    TextRecId b = text_rec_alloc(state, 16);
    ASSERT_TRUE(text_rec_free(state, a));
    ASSERT_TRUE(text_rec_free(state, b));
    ASSERT_TRUE(text_rec_compact(state));
    EXPECT_EQ(text_rec_size(state, b), 0u);
    TextRecId c = text_rec_alloc(state, 16);
    ASSERT_FALSE(text_rec_is_none(c));
    TextRecId stale = c;
    stale.gen = c.gen + 1u;
    EXPECT_EQ(text_rec_refcount(state, stale), 0u);
    arc_state_destroy(state);
}

TEST(Coverage, FreeingSoleLiveRecordHasNoNextNeighbor) {
    reset_hooks();
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 16);
    ASSERT_FALSE(text_rec_is_none(a));
    ASSERT_TRUE(text_rec_free(state, a));
    EXPECT_EQ(text_rec_table_used(state), 2u);
    EXPECT_EQ(text_rec_refcount(state, text_rec_leftmost(state)), 0u);
    EXPECT_EQ(text_rec_refcount(state, text_rec_rightmost(state)), 0u);
    arc_state_destroy(state);
}

TEST(Coverage, ShrinkFailsWhenWildWouldVanish) {
    reset_hooks();
    ArcState* state = fresh();
    TextRecId live = text_rec_alloc(state, 4096);
    ASSERT_FALSE(text_rec_is_none(live));
    U64 size = textdoc_doc_store_size(state);
    U32 right = state->text.table.right;
    EXPECT_FALSE(textdoc_doc_store_truncate(state, 4096));
    EXPECT_FALSE(text_rec_table_cover_shrink(state, 4096));
    state->text.table.right = text_rec_none_index();
    EXPECT_FALSE(text_rec_table_cover_shrink(state, 4096));
    state->text.table.right = right;
    TextRec* rec = (TextRec*)state->text.table.arena->ptr;
    rec[right].refcount = 1;
    EXPECT_FALSE(text_rec_table_cover_shrink(state, 4096));
    rec[right].refcount = 0;
    EXPECT_EQ(textdoc_doc_store_size(state), size);
    EXPECT_EQ(text_rec_refcount(state, text_rec_rightmost(state)), 0u);
    EXPECT_GT(text_rec_size(state, text_rec_rightmost(state)), 0u);
    arc_state_destroy(state);
}

TEST(Coverage, ShrinkFailsWhenLeftSubtreeHoldsLiveTail) {
    reset_hooks();
    ArcState* state = fresh();
    ASSERT_FALSE(text_rec_is_none(text_rec_alloc(state, 100)));
    ASSERT_FALSE(text_rec_is_none(text_rec_alloc(state, 100)));
    ASSERT_FALSE(text_rec_is_none(text_rec_alloc(state, 100)));
    EXPECT_FALSE(text_rec_table_cover_shrink(state, 50));
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u);
    arc_state_destroy(state);
}

TEST(Coverage, CompactStepWalksPastAdjacentZeroRecords) {
    reset_hooks();
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 8);
    TextRecId b = text_rec_alloc(state, 8);
    TextRecId c = text_rec_alloc(state, 8);
    ASSERT_FALSE(text_rec_is_none(a));
    ASSERT_FALSE(text_rec_is_none(b));
    ASSERT_FALSE(text_rec_is_none(c));
    ASSERT_TRUE(text_rec_free(state, a));
    ASSERT_TRUE(text_rec_free(state, b));
    ASSERT_TRUE(text_rec_compact_step(state));
    EXPECT_EQ(text_rec_size(state, a), 16u);
    EXPECT_EQ(text_rec_refcount(state, a), 0u);
    EXPECT_EQ(text_rec_size(state, b), 0u);
    EXPECT_EQ(text_rec_off(state, c), 16u);
    arc_state_destroy(state);
}

TEST(Coverage, CompactStepLeavesRightmostHoleUnmerged) {
    reset_hooks();
    ArcState* state = fresh();
    U64 size = textdoc_doc_store_size(state);
    TextRecId a = text_rec_alloc(state, 16);
    TextRecId b = text_rec_alloc(state, size - 16u);
    ASSERT_FALSE(text_rec_is_none(a));
    ASSERT_FALSE(text_rec_is_none(b));
    ASSERT_TRUE(text_rec_free(state, a));
    ASSERT_TRUE(text_rec_compact_step(state));
    EXPECT_EQ(text_rec_off(state, b), 0u);
    EXPECT_EQ(text_rec_refcount(state, text_rec_rightmost(state)), 0u);
    arc_state_destroy(state);
}

TEST(Coverage, FailedShrinkTruncateKeepsWildIdentity) {
    reset_hooks();
    ArcState* state = fresh();
    TextRecId live = text_rec_alloc(state, 4096);
    ASSERT_FALSE(text_rec_is_none(live));
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 12288));
    TextRecId wild = text_rec_rightmost(state);
    ASSERT_FALSE(text_rec_is_none(wild));
    EXPECT_EQ(text_rec_off(state, wild), 4096u);
    pe::ecs_test_fail_mremap = true;
    pe::ecs_test_fail_remap_map = true;
    EXPECT_FALSE(textdoc_doc_store_truncate(state, 8192));
    reset_hooks();
    EXPECT_EQ(textdoc_doc_store_size(state), 12288u);
    EXPECT_EQ(state->text.bytes.cap, 12288u);
    TextRecId again = text_rec_rightmost(state);
    EXPECT_EQ(again.v, wild.v);
    EXPECT_EQ(again.gen, wild.gen);
    EXPECT_EQ(text_rec_size(state, wild), 8192u);
    EXPECT_EQ(text_rec_size(state, live), 4096u);
    arc_state_destroy(state);
}

TEST(Coverage, FailedAllocKeepsStoreSizeAndCap) {
    reset_hooks();
    ArcState* state = fresh();
    while (state->text.table.slots < state->text.table.cap) {
        TextRecId id = text_rec_alloc(state, 8);
        ASSERT_FALSE(text_rec_is_none(id));
    }
    U64 size = textdoc_doc_store_size(state);
    U64 cap = state->text.bytes.cap;
    pe::ecs_test_fail_alloc = 0;
    EXPECT_TRUE(text_rec_is_none(text_rec_alloc(state, 16)));
    reset_hooks();
    EXPECT_EQ(textdoc_doc_store_size(state), size);
    EXPECT_EQ(state->text.bytes.cap, cap);
    arc_state_destroy(state);
}

TEST(Coverage, FailedShrinkTruncateKeepsSizeAndCap) {
    reset_hooks();
    ArcState* state = fresh();
    ASSERT_TRUE(textdoc_doc_store_truncate(state, 9000));
    U64 size = textdoc_doc_store_size(state);
    U64 cap = state->text.bytes.cap;
    pe::ecs_test_fail_mremap = true;
    pe::ecs_test_fail_remap_map = true;
    EXPECT_FALSE(textdoc_doc_store_truncate(state, 4096));
    EXPECT_EQ(textdoc_doc_store_size(state), size);
    EXPECT_EQ(state->text.bytes.cap, cap);
    reset_hooks();
    arc_state_destroy(state);
}

TEST(Coverage, FailedGrowTruncateKeepsByteCap) {
    reset_hooks();
    ArcState* state = fresh();
    U64 size = textdoc_doc_store_size(state);
    U64 cap = state->text.bytes.cap;
    piecetable3_test_fail_cover_grow = 1;
    EXPECT_FALSE(textdoc_doc_store_truncate(state, size + 4096u));
    EXPECT_EQ(textdoc_doc_store_size(state), size);
    EXPECT_EQ(state->text.bytes.cap, cap);
    reset_hooks();
    arc_state_destroy(state);
}

TEST(Coverage, RetainRejectsRefcountOverflow) {
    reset_hooks();
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 8);
    ASSERT_FALSE(text_rec_is_none(a));
    TextRec* rec = (TextRec*)state->text.table.arena->ptr;
    rec[a.v].refcount = 0xffffffffu;
    EXPECT_FALSE(text_rec_retain(state, a));
    EXPECT_EQ(text_rec_refcount(state, a), 0xffffffffu);
    rec[a.v].refcount = 1;
    arc_state_destroy(state);
}

TEST(Coverage, InvariantsDetectWrappedRecordSpan) {
    reset_hooks();
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 100);
    ASSERT_FALSE(text_rec_is_none(a));
    TextRecId wild = text_rec_rightmost(state);
    TextRec* rec = (TextRec*)state->text.table.arena->ptr;
    U64 live_size = rec[a.v].size;
    U64 wild_off = rec[wild.v].off;
    U64 wild_size = rec[wild.v].size;
    rec[a.v].size = 18446744073709551515ull;
    rec[wild.v].off = 18446744073709551515ull;
    rec[wild.v].size = 4197u;
    state->text.table.used_bytes = 18446744073709551515ull;
    state->text.table.unused_bytes = 4197u;
    expect_broken(state, "record span");
    rec[a.v].size = live_size;
    rec[wild.v].off = wild_off;
    rec[wild.v].size = wild_size;
    state->text.table.used_bytes = live_size;
    state->text.table.unused_bytes = wild_size;
    arc_state_destroy(state);
}

TEST(Coverage, AllocFailsWhenStoreOrTableCannotGrow) {
    reset_hooks();
    ArcState* state = fresh();
    U64 size = textdoc_doc_store_size(state);
    TextRecId full = text_rec_alloc(state, size - 8u);
    ASSERT_FALSE(text_rec_is_none(full));
    pe::ecs_test_fail_alloc = 0;
    EXPECT_TRUE(text_rec_is_none(text_rec_alloc(state, 16)));
    reset_hooks();
    ASSERT_TRUE(text_rec_free(state, full));
    while (state->text.table.slots < state->text.table.cap) {
        TextRecId id = text_rec_alloc(state, 8);
        ASSERT_FALSE(text_rec_is_none(id));
    }
    pe::ecs_test_fail_alloc = 0;
    EXPECT_TRUE(text_rec_is_none(text_rec_alloc(state, 8)));
    reset_hooks();
    arc_state_destroy(state);
}

TEST(Coverage, AvlTableGrowFailsWhenCommitProbeFails) {
    reset_hooks();
    ArcState* state = fresh();
    while (state->text.table.slots < state->text.table.cap) {
        TextRecId id = text_rec_alloc(state, 8);
        ASSERT_FALSE(text_rec_is_none(id));
    }
    U64 table_cap = state->text.recs.cap;
    piecetable3_test_fail_commit = 1;
    EXPECT_TRUE(text_rec_is_none(text_rec_alloc(state, 8)));
    EXPECT_EQ(state->text.recs.cap, table_cap);
    reset_hooks();
    arc_state_destroy(state);
}

TEST(Coverage, TableInitAndCoverGrowFailWhenArenaResizeFails) {
    reset_hooks();
    pe::EcsArena arena{};
    ASSERT_EQ(pe::ecs_arena_create(&arena, 4096), pe::Status::Ok);
    TextRecTable table{};
    EXPECT_TRUE(text_rec_table_init(&table, &arena, 4096));
    EXPECT_EQ(arena.cap, 4096u);
    pe::ecs_arena_destroy(&arena);
    ArcState* state = arc_state_create_cap(4096);
    ASSERT_NE(state, nullptr);
    while (state->text.table.slots < state->text.table.cap) {
        ASSERT_TRUE(textdoc_doc_store_truncate(state, textdoc_doc_store_size(state) + 4096u));
        TextRecId extra = text_rec_alloc(state, 8);
        ASSERT_FALSE(text_rec_is_none(extra));
    }
    piecetable3_test_fail_cover_grow = 1;
    EXPECT_FALSE(text_rec_table_cover_grow(state, state->text.size + 4096u));
    reset_hooks();
    U32 right = state->text.table.right;
    TextRec* recs_ptr = (TextRec*)state->text.table.arena->ptr;
    recs_ptr[right].refcount = 1;
    EXPECT_FALSE(text_rec_table_cover_grow(state, state->text.size + 4096u));
    recs_ptr[right].refcount = 0;
    state->text.table.right = text_rec_none_index();
    EXPECT_FALSE(text_rec_table_cover_grow(state, state->text.size + 4096u));
    state->text.table.right = right;
    U32 root = state->text.table.root;
    U32 left = state->text.table.left;
    right = state->text.table.right;
    state->text.table.root = text_rec_none_index();
    state->text.table.left = text_rec_none_index();
    state->text.table.right = text_rec_none_index();
    EXPECT_FALSE(text_rec_table_cover_shrink(state, 4096));
    state->text.table.root = root;
    state->text.table.left = left;
    state->text.table.right = right;
    arc_state_destroy(state);
}

TEST(Coverage, InvariantsDetectBrokenRightEndsAndIndex) {
    reset_hooks();
    ArcState* state = fresh();
    ASSERT_FALSE(text_rec_is_none(text_rec_alloc(state, 16)));
    ASSERT_FALSE(text_rec_is_none(text_rec_alloc(state, 16)));
    ASSERT_FALSE(text_rec_is_none(text_rec_alloc(state, 16)));
    U32 left = state->text.table.left;
    U32 right = state->text.table.right;
    state->text.table.left = text_rec_none_index();
    expect_broken(state, "ends");
    state->text.table.left = left;
    state->text.table.right = text_rec_none_index();
    expect_broken(state, "ends");
    state->text.table.right = left;
    expect_broken(state, "leftmost or rightmost");
    state->text.table.right = right;
    TextRec* rec = (TextRec*)state->text.table.arena->ptr;
    rec[right].refcount = 1;
    expect_broken(state, "wild");
    rec[right].refcount = 0;
    ASSERT_NE(rec[state->text.table.root].right, text_rec_none_index());
    U32 right_child = rec[state->text.table.root].right;
    U32 saved = rec[right_child].left;
    rec[right_child].left = state->text.table.slots;
    expect_broken(state, "record index");
    rec[right_child].left = saved;
    arc_state_destroy(state);
}

TEST(Coverage, InvariantsDetectRightHeavyBalanceAndFreeIndex) {
    reset_hooks();
    ArcState* state = fresh();
    TextRecId a = text_rec_alloc(state, 8);
    TextRecId b = text_rec_alloc(state, 8);
    TextRecId c = text_rec_alloc(state, 8);
    ASSERT_FALSE(text_rec_is_none(a));
    ASSERT_FALSE(text_rec_is_none(b));
    ASSERT_FALSE(text_rec_is_none(c));
    TextRec* rec = (TextRec*)state->text.table.arena->ptr;
    U32 n0 = a.v;
    U32 n1 = b.v;
    U32 n2 = c.v;
    U32 n3 = state->text.table.right;
    U32 none = text_rec_none_index();
    rec[n0].parent = none;
    rec[n0].left = none;
    rec[n0].right = n1;
    rec[n0].height = 4;
    rec[n1].parent = n0;
    rec[n1].left = none;
    rec[n1].right = n2;
    rec[n1].height = 3;
    rec[n2].parent = n1;
    rec[n2].left = none;
    rec[n2].right = n3;
    rec[n2].height = 2;
    rec[n3].parent = n2;
    rec[n3].left = none;
    rec[n3].right = none;
    rec[n3].height = 1;
    state->text.table.root = n0;
    state->text.table.left = n0;
    state->text.table.right = n3;
    expect_broken(state, "balance");
    rec[n0].right = none;
    rec[n0].height = 1;
    rec[n1].parent = none;
    rec[n2].parent = none;
    rec[n3].parent = none;
    state->text.table.root = n0;
    state->text.table.left = n0;
    state->text.table.right = n0;
    rec[n0].refcount = 0;
    state->text.size = rec[n0].size;
    state->text.table.used = 1;
    state->text.table.free = 1;
    state->text.table.free_head = state->text.table.slots;
    expect_broken(state, "free list");
    EXPECT_DEATH(arc_state_destroy(state), "TEXTDOC_DEBUG_SLOW");
}

TEST(Coverage, StoreHelpersRejectBadGrowAndCommitArgs) {
    reset_hooks();
    U64 out = 0;
    EXPECT_FALSE(text_store_round(4096, nullptr));
    EXPECT_FALSE(text_store_grow_target(4096, 8192, 4096, nullptr));
    EXPECT_FALSE(text_store_grow_target(4096, 8192, 100, &out));
    EXPECT_FALSE(text_store_grow_target(4096, 8192, 4097, &out));
    EXPECT_TRUE(text_store_grow_target(8192, 4096, 4096, &out));
    EXPECT_EQ(out, 4096u);
    EXPECT_FALSE(text_store_grow_target(~0ull - 100u, ~0ull, 4096, &out));
    EXPECT_TRUE(text_store_commit_pages(nullptr, 0, 0));
    EXPECT_FALSE(text_store_commit_pages(nullptr, 0, 4096));
    EXPECT_TRUE(text_store_probe_alloc(0));
    EXPECT_FALSE(text_store_probe_alloc(1ull << 40));
    ArcState* state = fresh();
    void* unmapped = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    ASSERT_NE(unmapped, MAP_FAILED);
    munmap(unmapped, 4096);
    EXPECT_FALSE(text_store_commit_pages(unmapped, 0, 4096));
    EXPECT_FALSE(text_store_can_alloc(1ull << 40));
    EXPECT_FALSE(text_store_ready_grow(nullptr, 8192, &out));
    EXPECT_FALSE(text_store_ready_grow(state, 8192, nullptr));
    EXPECT_FALSE(text_store_ready_grow(state, 100, &out));
    piecetable3_test_fail_meminfo = 1;
    EXPECT_TRUE(text_store_can_alloc(4096));
    EXPECT_TRUE(text_store_probe_alloc(4096));
    EXPECT_FALSE(text_store_probe_alloc(1ull << 40));
    reset_hooks();
    piecetable3_test_fail_meminfo = 2;
    EXPECT_TRUE(text_store_can_alloc(4096));
    EXPECT_FALSE(text_store_probe_alloc(1ull << 40));
    reset_hooks();
    EXPECT_FALSE(text_store_ready_grow(state, ~0ull, &out));
    U64 extent = state->text.extent;
    state->text.extent = 100;
    EXPECT_FALSE(text_store_ready_grow(state, 8192, &out));
    state->text.extent = extent;
    U32 right = state->text.table.right;
    state->text.table.right = text_rec_none_index();
    EXPECT_FALSE(text_rec_table_can_cover_grow(state, state->text.size + 4096u));
    state->text.table.right = right;
    TextRec* rec = (TextRec*)state->text.table.arena->ptr;
    rec[right].refcount = 1;
    EXPECT_FALSE(text_rec_table_can_cover_grow(state, state->text.size + 4096u));
    rec[right].refcount = 0;
    piecetable3_test_fail_commit = 1;
    EXPECT_FALSE(text_store_probe_alloc(4096));
    reset_hooks();
    arc_state_destroy(state);
}

TEST(Coverage, ProbeFailsWhenMemfdMapFails) {
    reset_hooks();
    pe::ecs_test_fail_map = 1;
    EXPECT_FALSE(text_store_probe_alloc(4096));
    reset_hooks();
}

TEST(Coverage, CreateFailsWhenCommitFails) {
    reset_hooks();
    piecetable3_test_fail_commit = 1;
    EXPECT_EQ(arc_state_create(), nullptr);
    reset_hooks();
}

TEST(Coverage, CreateFailsWhenBytesCommitFails) {
    reset_hooks();
    piecetable3_test_fail_commit = 2;
    EXPECT_EQ(arc_state_create(), nullptr);
    reset_hooks();
}

TEST(Coverage, CreateFailsWhenRecordProbeFails) {
    reset_hooks();
    piecetable3_test_fail_commit = 3;
    EXPECT_EQ(arc_state_create(), nullptr);
    reset_hooks();
}

TEST(Coverage, CreateFailsWhenRecordCommitFails) {
    reset_hooks();
    piecetable3_test_fail_commit = 4;
    EXPECT_EQ(arc_state_create(), nullptr);
    reset_hooks();
}

TEST(Coverage, TruncateGrowFailsWhenCommitFails) {
    reset_hooks();
    ArcState* state = fresh();
    piecetable3_test_fail_commit = 1;
    EXPECT_FALSE(textdoc_doc_store_truncate(state, 8192));
    reset_hooks();
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u);
    EXPECT_EQ(state->text.bytes.cap, 4096u);
    EXPECT_EQ(text_rec_size(state, text_rec_rightmost(state)), 4096u);
    char err[80];
    err[0] = 0;
    EXPECT_TRUE(text_rec_check_invariants(state, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Coverage, TruncateGrowFailsWhenCoverGrowFailsAfterResize) {
    reset_hooks();
    ArcState* state = fresh();
    piecetable3_test_fail_cover_grow = 2;
    EXPECT_FALSE(textdoc_doc_store_truncate(state, 8192));
    reset_hooks();
    arc_state_destroy(state);
}

TEST(Coverage, TruncateGrowFailsWhenCommitFailsAfterResize) {
    reset_hooks();
    ArcState* state = fresh();
    piecetable3_test_fail_commit = 2;
    EXPECT_FALSE(textdoc_doc_store_truncate(state, 8192));
    reset_hooks();
    arc_state_destroy(state);
}

TEST(Coverage, MemAvailableFallsBackWhenSysinfoFails) {
    reset_hooks();
    piecetable3_test_fail_meminfo = 3;
    EXPECT_TRUE(text_store_can_alloc(4096));
    reset_hooks();
}

TEST(Coverage, MemAvailableFallsBackWhenMeminfoHasNoAvailableLine) {
    reset_hooks();
    piecetable3_test_fail_meminfo = 4;
    EXPECT_TRUE(text_store_can_alloc(4096));
    EXPECT_FALSE(text_store_can_alloc(1ull << 40));
    reset_hooks();
}

TEST(Coverage, AvlTableGrowFailsWhenGrowTargetFails) {
    reset_hooks();
    ArcState* state = fresh();
    while (state->text.table.slots < state->text.table.cap) {
        TextRecId id = text_rec_alloc(state, 8);
        ASSERT_FALSE(text_rec_is_none(id));
    }
    piecetable3_test_fail_grow_target = 1;
    EXPECT_TRUE(text_rec_is_none(text_rec_alloc(state, 8)));
    reset_hooks();
    arc_state_destroy(state);
}

TEST(Coverage, AvlTableGrowFailsWhenCommitFailsAfterResize) {
    reset_hooks();
    ArcState* state = fresh();
    while (state->text.table.slots < state->text.table.cap) {
        TextRecId id = text_rec_alloc(state, 8);
        ASSERT_FALSE(text_rec_is_none(id));
    }
    piecetable3_test_fail_commit = 2;
    EXPECT_TRUE(text_rec_is_none(text_rec_alloc(state, 8)));
    reset_hooks();
    arc_state_destroy(state);
}
