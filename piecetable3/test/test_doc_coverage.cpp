#include "piecetable3/state.hpp"
#include "text_doc.hpp"
#include "text_doc_store.hpp"
#include "text_rec_store.hpp"

#include "ecs/arena.hpp"

#include <gtest/gtest.h>
#include <string.h>

using namespace piecetable3;

namespace piecetable3 {
extern U32 piecetable3_test_fail_commit;
extern U32 piecetable3_test_fail_grow_target;
extern U32 piecetable3_test_fail_doc_init;
extern U32 piecetable3_test_fail_root_init;
extern U32 piecetable3_test_skip_doc_check;
}

static ArcState* fresh() {
    ArcState* state = arc_state_create();
    EXPECT_NE(state, nullptr);
    return state;
}

static void reset_hooks() {
    piecetable3_test_fail_commit = 0;
    piecetable3_test_fail_grow_target = 0;
    piecetable3_test_fail_doc_init = 0;
    piecetable3_test_fail_root_init = 0;
    piecetable3_test_skip_doc_check = 0;
    pe::ecs_test_fail_map = 0;
    pe::ecs_test_fail_alloc = pe::id_none();
}

static void expect_broken(ArcState* state, const char* msg) {
    char err[80];
    err[0] = 0;
    EXPECT_FALSE(text_doc_check_invariants(state, err, 80));
    EXPECT_STREQ(err, msg);
}

static void fill_doc_table(ArcState* state) {
    while (state->text.doc_table.slots < state->text.doc_table.cap) ASSERT_FALSE(text_doc_is_none(text_doc_alloc(state)));
}

static TextDocId fill_root_table(ArcState* state) {
    TextDocId id = text_doc_alloc(state);
    EXPECT_FALSE(text_doc_is_none(id));
    while (state->text.root_table.slots < state->text.root_table.cap) {
        if (!text_doc_add_version(state, id)) {
            ADD_FAILURE();
            break;
        }
    }
    return id;
}

TEST(TextDocCoverage, CreateFailsWhenDocProbeFails) {
    reset_hooks();
    piecetable3_test_fail_commit = 5;
    EXPECT_EQ(arc_state_create(), nullptr);
    reset_hooks();
}

TEST(TextDocCoverage, CreateFailsWhenDocArenaFails) {
    reset_hooks();
    pe::ecs_test_fail_map = 6;
    EXPECT_EQ(arc_state_create(), nullptr);
    reset_hooks();
}

TEST(TextDocCoverage, CreateFailsWhenDocCommitFails) {
    reset_hooks();
    piecetable3_test_fail_commit = 6;
    EXPECT_EQ(arc_state_create(), nullptr);
    reset_hooks();
}

TEST(TextDocCoverage, CreateFailsWhenDocTableInitFails) {
    reset_hooks();
    piecetable3_test_fail_doc_init = 1;
    EXPECT_EQ(arc_state_create(), nullptr);
    reset_hooks();
}

TEST(TextDocCoverage, CreateFailsWhenRootProbeFails) {
    reset_hooks();
    piecetable3_test_fail_commit = 7;
    EXPECT_EQ(arc_state_create(), nullptr);
    reset_hooks();
}

TEST(TextDocCoverage, CreateFailsWhenRootArenaFails) {
    reset_hooks();
    pe::ecs_test_fail_map = 8;
    EXPECT_EQ(arc_state_create(), nullptr);
    reset_hooks();
}

TEST(TextDocCoverage, CreateFailsWhenRootCommitFails) {
    reset_hooks();
    piecetable3_test_fail_commit = 8;
    EXPECT_EQ(arc_state_create(), nullptr);
    reset_hooks();
}

TEST(TextDocCoverage, CreateFailsWhenRootTableInitFails) {
    reset_hooks();
    piecetable3_test_fail_root_init = 1;
    EXPECT_EQ(arc_state_create(), nullptr);
    reset_hooks();
}

TEST(TextDocCoverage, DocTableInitRejectsNullTable) {
    reset_hooks();
    EXPECT_FALSE(text_doc_table_init(nullptr, nullptr));
}

TEST(TextDocCoverage, RootTableInitRejectsNullTable) {
    reset_hooks();
    EXPECT_FALSE(text_doc_root_table_init(nullptr, nullptr));
}

TEST(TextDocCoverage, DocTableInitRejectsNullArena) {
    reset_hooks();
    TextDocTable docs{};
    EXPECT_FALSE(text_doc_table_init(&docs, nullptr));
}

TEST(TextDocCoverage, RootTableInitRejectsNullArena) {
    reset_hooks();
    TextDocRootTable roots{};
    EXPECT_FALSE(text_doc_root_table_init(&roots, nullptr));
}

TEST(TextDocCoverage, DocTableInitRejectsUnmappedArena) {
    reset_hooks();
    TextDocTable docs{};
    pe::EcsArena arena{};
    EXPECT_FALSE(text_doc_table_init(&docs, &arena));
}

TEST(TextDocCoverage, RootTableInitRejectsUnmappedArena) {
    reset_hooks();
    TextDocRootTable roots{};
    pe::EcsArena arena{};
    EXPECT_FALSE(text_doc_root_table_init(&roots, &arena));
}

TEST(TextDocCoverage, DocTableInitFailsWhenGrowTargetFails) {
    reset_hooks();
    pe::EcsArena arena{};
    ASSERT_EQ(pe::ecs_arena_create(&arena, 4096), pe::Status::Ok);
    U64 cap = arena.cap;
    arena.cap = 0;
    TextDocTable docs{};
    piecetable3_test_fail_grow_target = 1;
    EXPECT_FALSE(text_doc_table_init(&docs, &arena));
    reset_hooks();
    arena.cap = cap;
    pe::ecs_arena_destroy(&arena);
}

TEST(TextDocCoverage, RootTableInitFailsWhenGrowTargetFails) {
    reset_hooks();
    pe::EcsArena arena{};
    ASSERT_EQ(pe::ecs_arena_create(&arena, 4096), pe::Status::Ok);
    U64 cap = arena.cap;
    arena.cap = 0;
    TextDocRootTable roots{};
    piecetable3_test_fail_grow_target = 1;
    EXPECT_FALSE(text_doc_root_table_init(&roots, &arena));
    reset_hooks();
    arena.cap = cap;
    pe::ecs_arena_destroy(&arena);
}

TEST(TextDocCoverage, AccessorsRejectOutOfRangeId) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(id));
    TextDocId missing = id;
    missing.v = state->text.doc_table.slots + 3u;
    EXPECT_FALSE(text_doc_live(state, missing));
    EXPECT_EQ(text_doc_versions(state, missing), 0u);
    EXPECT_EQ(text_doc_version(state, missing), 0u);
    EXPECT_FALSE(text_doc_add_version(state, missing));
    EXPECT_FALSE(text_doc_free(state, missing));
    arc_state_destroy(state);
}

TEST(TextDocCoverage, AccessorsRejectFreedId) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_doc_free(state, id));
    EXPECT_FALSE(text_doc_live(state, id));
    EXPECT_EQ(text_doc_versions(state, id), 0u);
    EXPECT_EQ(text_doc_version(state, id), 0u);
    EXPECT_FALSE(text_doc_add_version(state, id));
    arc_state_destroy(state);
}

TEST(TextDocCoverage, NoneIndexWithGenerationIsNone) {
    reset_hooks();
    TextDocId none_v = text_doc_none();
    none_v.v = text_doc_none_index();
    none_v.gen = 1;
    EXPECT_TRUE(text_doc_is_none(none_v));
}

TEST(TextDocCoverage, AllocFailsWhenRootGrowProbeFails) {
    reset_hooks();
    ArcState* state = fresh();
    fill_root_table(state);
    piecetable3_test_fail_commit = 1;
    EXPECT_TRUE(text_doc_is_none(text_doc_alloc(state)));
    reset_hooks();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, AllocFailsWhenDocGrowProbeFails) {
    reset_hooks();
    ArcState* state = fresh();
    fill_doc_table(state);
    piecetable3_test_fail_commit = 1;
    EXPECT_TRUE(text_doc_is_none(text_doc_alloc(state)));
    reset_hooks();
    EXPECT_EQ(state->text.docs.cap, 4096u);
    arc_state_destroy(state);
}

TEST(TextDocCoverage, AddVersionFailsWhenRootGrowProbeFails) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = fill_root_table(state);
    piecetable3_test_fail_commit = 1;
    EXPECT_FALSE(text_doc_add_version(state, id));
    reset_hooks();
    EXPECT_EQ(state->text.roots.cap, 4096u);
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableReusesSpareArenaBytes) {
    reset_hooks();
    ArcState* state = fresh();
    state->text.doc_table.cap = state->text.doc_table.slots;
    TextDocId id = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(state->text.docs.cap, 4096u);
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableReusesSpareArenaBytes) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(id));
    state->text.root_table.cap = state->text.root_table.slots;
    ASSERT_TRUE(text_doc_add_version(state, id));
    EXPECT_EQ(state->text.roots.cap, 4096u);
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableGrowFailsWhenTargetFails) {
    reset_hooks();
    ArcState* state = fresh();
    fill_doc_table(state);
    piecetable3_test_fail_grow_target = 1;
    EXPECT_TRUE(text_doc_is_none(text_doc_alloc(state)));
    reset_hooks();
    EXPECT_EQ(state->text.docs.cap, 4096u);
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableGrowFailsWhenTargetFails) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = fill_root_table(state);
    piecetable3_test_fail_grow_target = 1;
    EXPECT_FALSE(text_doc_add_version(state, id));
    reset_hooks();
    EXPECT_EQ(state->text.roots.cap, 4096u);
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableGrowFailsWhenResizeFails) {
    reset_hooks();
    ArcState* state = fresh();
    fill_doc_table(state);
    pe::ecs_test_fail_alloc = 0;
    EXPECT_TRUE(text_doc_is_none(text_doc_alloc(state)));
    reset_hooks();
    EXPECT_EQ(state->text.docs.cap, 4096u);
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableGrowFailsWhenResizeFails) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = fill_root_table(state);
    pe::ecs_test_fail_alloc = 0;
    EXPECT_FALSE(text_doc_add_version(state, id));
    reset_hooks();
    EXPECT_EQ(state->text.roots.cap, 4096u);
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableGrowFailsWhenCommitFails) {
    reset_hooks();
    ArcState* state = fresh();
    fill_doc_table(state);
    piecetable3_test_fail_commit = 2;
    EXPECT_TRUE(text_doc_is_none(text_doc_alloc(state)));
    reset_hooks();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableGrowFailsWhenCommitFails) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = fill_root_table(state);
    piecetable3_test_fail_commit = 2;
    EXPECT_FALSE(text_doc_add_version(state, id));
    reset_hooks();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, AddVersionRejectsMaxVersion) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    piecetable3_test_skip_doc_check = 1;
    roots[docs[id.v].root].version = 0xffffffffu;
    EXPECT_FALSE(text_doc_add_version(state, id));
    roots[docs[id.v].root].version = 1;
    reset_hooks();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootAllocRejectsNullTable) {
    reset_hooks();
    EXPECT_EQ(text_doc_root_alloc(nullptr, 1), text_doc_none_index());
}

TEST(TextDocCoverage, RootFreeRejectsNullTable) {
    reset_hooks();
    EXPECT_FALSE(text_doc_root_free(nullptr, 1));
}

TEST(TextDocCoverage, RootLiveRejectsNullTable) {
    reset_hooks();
    EXPECT_FALSE(text_doc_root_live(nullptr, 1));
}

TEST(TextDocCoverage, RootVersionRejectsNullTable) {
    reset_hooks();
    EXPECT_EQ(text_doc_root_version(nullptr, 1), 0u);
}

TEST(TextDocCoverage, RootGenRejectsNullTable) {
    reset_hooks();
    EXPECT_EQ(text_doc_root_gen(nullptr, 1), 0u);
}

TEST(TextDocCoverage, RootPrevRejectsNullTable) {
    reset_hooks();
    EXPECT_EQ(text_doc_root_prev(nullptr, 1), text_doc_none_index());
}

TEST(TextDocCoverage, RootNextRejectsNullTable) {
    reset_hooks();
    EXPECT_EQ(text_doc_root_next(nullptr, 1), text_doc_none_index());
}

TEST(TextDocCoverage, RootLinkRejectsNullTable) {
    reset_hooks();
    EXPECT_FALSE(text_doc_root_link(nullptr, 1, 2));
}

TEST(TextDocCoverage, RootNextFreeRejectsNullTable) {
    reset_hooks();
    EXPECT_EQ(text_doc_root_next_free(nullptr, 1), text_doc_none_index());
}

TEST(TextDocCoverage, RootUnlinkAllRejectsNullTable) {
    reset_hooks();
    EXPECT_FALSE(text_doc_root_unlink_all(nullptr, 1, 1));
}

TEST(TextDocCoverage, RootAllocRejectsVersionZero) {
    reset_hooks();
    ArcState* state = fresh();
    EXPECT_EQ(text_doc_root_alloc(&state->text.root_table, 0), text_doc_none_index());
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootFreeRejectsReservedIndex) {
    reset_hooks();
    ArcState* state = fresh();
    EXPECT_FALSE(text_doc_root_free(&state->text.root_table, 0));
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootLiveRejectsNoneIndex) {
    reset_hooks();
    ArcState* state = fresh();
    EXPECT_FALSE(text_doc_root_live(&state->text.root_table, text_doc_none_index()));
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootLiveRejectsOutOfRangeIndex) {
    reset_hooks();
    ArcState* state = fresh();
    EXPECT_FALSE(text_doc_root_live(&state->text.root_table, 99));
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootGenRejectsOutOfRangeIndex) {
    reset_hooks();
    ArcState* state = fresh();
    EXPECT_EQ(text_doc_root_gen(&state->text.root_table, 99), 0u);
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootNextFreeRejectsOutOfRangeIndex) {
    reset_hooks();
    ArcState* state = fresh();
    EXPECT_EQ(text_doc_root_next_free(&state->text.root_table, 99), text_doc_none_index());
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootUnlinkAllRejectsReservedIndex) {
    reset_hooks();
    ArcState* state = fresh();
    EXPECT_FALSE(text_doc_root_unlink_all(&state->text.root_table, 0, 1));
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootUnlinkAllRejectsZeroVersions) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    EXPECT_FALSE(text_doc_root_unlink_all(&state->text.root_table, docs[id.v].root, 0));
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootLinkRejectsSameIndex) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 root = docs[id.v].root;
    EXPECT_FALSE(text_doc_root_link(&state->text.root_table, root, root));
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootLinkRejectsReservedAdded) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    EXPECT_FALSE(text_doc_root_link(&state->text.root_table, docs[id.v].root, 0));
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootLinkRejectsDeadNext) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 root = docs[id.v].root;
    U32 next = roots[root].next;
    U32 added = text_doc_root_alloc(&state->text.root_table, 2);
    ASSERT_NE(added, text_doc_none_index());
    roots[root].next = 0;
    EXPECT_FALSE(text_doc_root_link(&state->text.root_table, root, added));
    roots[root].next = next;
    ASSERT_TRUE(text_doc_root_free(&state->text.root_table, added));
    arc_state_destroy(state);
}

TEST(TextDocCoverage, CheckInvariantsRejectsNullErrorBuffer) {
    reset_hooks();
    ArcState* state = fresh();
    pe::EcsArena* docs_arena = state->text.doc_table.arena;
    state->text.doc_table.arena = nullptr;
    EXPECT_FALSE(text_doc_check_invariants(state, nullptr, 8));
    state->text.doc_table.arena = docs_arena;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, CheckInvariantsRejectsZeroErrorCap) {
    reset_hooks();
    ArcState* state = fresh();
    char err[8];
    err[0] = 'x';
    pe::EcsArena* docs_arena = state->text.doc_table.arena;
    state->text.doc_table.arena = nullptr;
    EXPECT_FALSE(text_doc_check_invariants(state, err, 0));
    EXPECT_EQ(err[0], 'x');
    state->text.doc_table.arena = docs_arena;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, CheckInvariantsTruncatesErrorText) {
    reset_hooks();
    ArcState* state = fresh();
    char err[2];
    err[0] = 0;
    state->text.doc_table.arena = nullptr;
    EXPECT_FALSE(text_doc_check_invariants(state, err, 2));
    EXPECT_EQ(err[1], 0);
    state->text.doc_table.arena = &state->text.docs;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectNullDocArena) {
    reset_hooks();
    ArcState* state = fresh();
    pe::EcsArena* docs_arena = state->text.doc_table.arena;
    state->text.doc_table.arena = nullptr;
    expect_broken(state, "null");
    state->text.doc_table.arena = docs_arena;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectNullRootArena) {
    reset_hooks();
    ArcState* state = fresh();
    pe::EcsArena* roots_arena = state->text.root_table.arena;
    state->text.root_table.arena = nullptr;
    expect_broken(state, "null");
    state->text.root_table.arena = roots_arena;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectZeroDocSlots) {
    reset_hooks();
    ArcState* state = fresh();
    U32 slots = state->text.doc_table.slots;
    state->text.doc_table.slots = 0;
    expect_broken(state, "reserved");
    state->text.doc_table.slots = slots;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectZeroRootSlots) {
    reset_hooks();
    ArcState* state = fresh();
    U32 slots = state->text.root_table.slots;
    state->text.root_table.slots = 0;
    expect_broken(state, "reserved");
    state->text.root_table.slots = slots;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectLiveReservedDoc) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[0].live = 1;
    expect_broken(state, "doc reserved");
    docs[0].live = 0;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectReservedRootGeneration) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    roots[0].gen = 1;
    expect_broken(state, "root reserved");
    roots[0].gen = 0;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectLiveDocWithZeroGeneration) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[id.v].gen = 0;
    expect_broken(state, "doc live");
    docs[id.v].gen = id.gen;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectLiveDocWithDeadRoot) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 root = docs[id.v].root;
    roots[root].version = 0;
    expect_broken(state, "doc live");
    roots[root].version = 1;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectBrokenRootLinks) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 root = docs[id.v].root;
    U32 prev = roots[root].prev;
    roots[prev].next = 0;
    expect_broken(state, "root links");
    roots[prev].next = root;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectRootVersionAboveNewest) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 root = docs[id.v].root;
    U32 prev = roots[root].prev;
    roots[prev].version = 9;
    expect_broken(state, "root version");
    roots[prev].version = 1;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectVersionCountMismatch) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[id.v].versions = 1;
    expect_broken(state, "doc version");
    docs[id.v].versions = 2;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectReservedDocFreeHead) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_free(state, id));
    state->text.doc_table.free_head = 0;
    expect_broken(state, "doc free list");
    state->text.doc_table.free_head = id.v;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectDocFreeCycle) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_free(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[id.v].next_free = id.v;
    expect_broken(state, "doc free cycle");
    docs[id.v].next_free = text_doc_none_index();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectReservedRootFreeHead) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 root = docs[id.v].root;
    ASSERT_TRUE(text_doc_free(state, id));
    state->text.root_table.free_head = 0;
    expect_broken(state, "root free list");
    state->text.root_table.free_head = root;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectRootFreeCycle) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 root = docs[id.v].root;
    ASSERT_TRUE(text_doc_free(state, id));
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    roots[root].next_free = root;
    expect_broken(state, "root free cycle");
    roots[root].next_free = text_doc_none_index();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectDocUsedMismatch) {
    reset_hooks();
    ArcState* state = fresh();
    state->text.doc_table.used = 3;
    expect_broken(state, "doc stats");
    state->text.doc_table.used = 0;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectRootUsedMismatch) {
    reset_hooks();
    ArcState* state = fresh();
    state->text.root_table.used = 3;
    expect_broken(state, "root stats");
    state->text.root_table.used = 0;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DebugSlowTrapsOnBrokenDocTable) {
    reset_hooks();
    ArcState* state = fresh();
    state->text.doc_table.used = 9;
    EXPECT_DEATH(text_doc_alloc(state), "TEXTDOC_DEBUG_SLOW");
    state->text.doc_table.used = 0;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, LiveRejectsNoneIndexWithGeneration) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_none();
    id.gen = 1;
    EXPECT_FALSE(text_doc_live(state, id));
    arc_state_destroy(state);
}

TEST(TextDocCoverage, GenRejectsNullState) {
    reset_hooks();
    EXPECT_EQ(text_doc_gen(nullptr, text_doc_none()), 0u);
}

TEST(TextDocCoverage, AllocRejectsReservedFreeHead) {
    reset_hooks();
    ArcState* state = fresh();
    piecetable3_test_skip_doc_check = 1;
    state->text.doc_table.free_head = 0;
    state->text.doc_table.free = 1;
    EXPECT_TRUE(text_doc_is_none(text_doc_alloc(state)));
    state->text.doc_table.free_head = text_doc_none_index();
    state->text.doc_table.free = 0;
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[0].gen = 0;
    docs[0].live = 0;
    docs[0].next_free = text_doc_none_index();
    reset_hooks();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, FreeRejectsUnlinkFailure) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    piecetable3_test_skip_doc_check = 1;
    docs[id.v].versions = 0;
    EXPECT_FALSE(text_doc_free(state, id));
    docs[id.v].versions = 1;
    reset_hooks();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, AddVersionRejectsZeroRootVersion) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    piecetable3_test_skip_doc_check = 1;
    roots[docs[id.v].root].version = 0;
    EXPECT_FALSE(text_doc_add_version(state, id));
    roots[docs[id.v].root].version = 1;
    reset_hooks();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, AddVersionFreesRootWhenLinkFails) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 root = docs[id.v].root;
    U32 next = roots[root].next;
    piecetable3_test_skip_doc_check = 1;
    roots[root].next = 0;
    EXPECT_FALSE(text_doc_add_version(state, id));
    roots[root].next = next;
    reset_hooks();
    EXPECT_EQ(text_doc_root_table_used(state), 1u);
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootAllocRejectsNullArena) {
    reset_hooks();
    TextDocRootTable table{};
    EXPECT_EQ(text_doc_root_alloc(&table, 1), text_doc_none_index());
}

TEST(TextDocCoverage, RootAllocRejectsReservedSlot) {
    reset_hooks();
    ArcState* state = fresh();
    U32 slots = state->text.root_table.slots;
    U32 used = state->text.root_table.used;
    state->text.root_table.slots = 0;
    EXPECT_EQ(text_doc_root_alloc(&state->text.root_table, 1), text_doc_none_index());
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    roots[0].version = 0;
    roots[0].gen = 0;
    roots[0].prev = text_doc_none_index();
    roots[0].next = text_doc_none_index();
    roots[0].next_free = text_doc_none_index();
    state->text.root_table.slots = slots;
    state->text.root_table.used = used;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootLiveRejectsNullArena) {
    reset_hooks();
    TextDocRootTable table{};
    EXPECT_FALSE(text_doc_root_live(&table, 1));
}

TEST(TextDocCoverage, RootGenRejectsNullArena) {
    reset_hooks();
    TextDocRootTable table{};
    EXPECT_EQ(text_doc_root_gen(&table, 1), 0u);
}

TEST(TextDocCoverage, RootNextFreeRejectsNullArena) {
    reset_hooks();
    TextDocRootTable table{};
    EXPECT_EQ(text_doc_root_next_free(&table, 1), text_doc_none_index());
}

TEST(TextDocCoverage, RootSlotVersionReadsReservedTag) {
    reset_hooks();
    ArcState* state = fresh();
    EXPECT_EQ(text_doc_root_slot_version(&state->text.root_table, 0), 0u);
    EXPECT_EQ(text_doc_root_slot_version(nullptr, 0), 0u);
    TextDocRootTable table{};
    EXPECT_EQ(text_doc_root_slot_version(&table, 0), 0u);
    EXPECT_EQ(text_doc_root_slot_version(&state->text.root_table, 99), 0u);
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootPrevRejectsDeadIndex) {
    reset_hooks();
    ArcState* state = fresh();
    EXPECT_EQ(text_doc_root_prev(&state->text.root_table, 0), text_doc_none_index());
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootNextRejectsDeadIndex) {
    reset_hooks();
    ArcState* state = fresh();
    EXPECT_EQ(text_doc_root_next(&state->text.root_table, 0), text_doc_none_index());
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootUnlinkAllRejectsDeadPrev) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 current = docs[id.v].root;
    U32 prev = roots[current].prev;
    U32 current_next = roots[current].next;
    U32 prev_prev = roots[prev].prev;
    U32 prev_next = roots[prev].next;
    U32 current_gen = roots[current].gen;
    U32 prev_gen = roots[prev].gen;
    roots[current].prev = 0;
    EXPECT_FALSE(text_doc_root_unlink_all(&state->text.root_table, current, 2));
    roots[current].version = 2;
    roots[current].gen = current_gen;
    roots[current].prev = prev;
    roots[current].next = current_next;
    roots[current].next_free = text_doc_none_index();
    roots[current].tree = 0;
    roots[current].tree_gen = 0;
    roots[current].code_point_size = 0;
    roots[current].lines = 1;
    roots[current].size = 0;
    roots[current].rec = 0;
    roots[current].rec_gen = 0;
    roots[current].committed = 0;
    roots[prev].version = 1;
    roots[prev].gen = prev_gen;
    roots[prev].prev = prev_prev;
    roots[prev].next = prev_next;
    roots[prev].next_free = text_doc_none_index();
    state->text.root_table.used = 2;
    state->text.root_table.free = 0;
    state->text.root_table.free_head = text_doc_none_index();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectReservedDocGeneration) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[0].gen = 1;
    expect_broken(state, "doc reserved");
    docs[0].gen = 0;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectLiveReservedRoot) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    roots[0].version = 1;
    expect_broken(state, "root reserved");
    roots[0].version = 0;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectLiveDocWithZeroVersions) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[id.v].versions = 0;
    expect_broken(state, "doc live");
    docs[id.v].versions = 1;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectLiveRootWithZeroGeneration) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    roots[docs[id.v].root].gen = 0;
    expect_broken(state, "root live");
    roots[docs[id.v].root].gen = 1;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectBrokenNextPrevLinks) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 root = docs[id.v].root;
    U32 next = roots[root].next;
    U32 prev = roots[next].prev;
    roots[next].prev = next;
    expect_broken(state, "root circle");
    roots[next].prev = prev;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectBrokenPrevLinks) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 root = docs[id.v].root;
    U32 prev = roots[root].prev;
    roots[root].prev = root;
    expect_broken(state, "root circle");
    roots[root].prev = prev;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectShortVersionWalk) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    ASSERT_TRUE(text_doc_add_version(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[id.v].versions = 1;
    expect_broken(state, "doc version");
    docs[id.v].versions = 3;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectDocFreeHeadPastSlots) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_free(state, id));
    state->text.doc_table.free_head = state->text.doc_table.slots + 1u;
    expect_broken(state, "doc free list");
    state->text.doc_table.free_head = id.v;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectLiveDocOnFreeList) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_free(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocId again = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(again));
    ASSERT_TRUE(text_doc_free(state, again));
    docs[again.v].live = 1;
    docs[again.v].root = text_doc_root_alloc(&state->text.root_table, 1);
    docs[again.v].versions = 1;
    state->text.doc_table.used = 1;
    expect_broken(state, "doc free list");
    ASSERT_TRUE(text_doc_root_free(&state->text.root_table, docs[again.v].root));
    docs[again.v].live = 0;
    docs[again.v].root = text_doc_none_index();
    docs[again.v].versions = 0;
    state->text.doc_table.used = 0;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectRetiredDocOnFreeList) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_free(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[id.v].gen = 0;
    expect_broken(state, "doc free list");
    docs[id.v].gen = 2;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectRootFreeHeadPastSlots) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 root = docs[id.v].root;
    ASSERT_TRUE(text_doc_free(state, id));
    state->text.root_table.free_head = state->text.root_table.slots + 1u;
    expect_broken(state, "root free list");
    state->text.root_table.free_head = root;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectLiveRootOnFreeList) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 root = docs[id.v].root;
    ASSERT_TRUE(text_doc_free(state, id));
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    roots[root].version = 1;
    roots[root].prev = root;
    roots[root].next = root;
    expect_broken(state, "root free list");
    roots[root].version = 0;
    roots[root].prev = text_doc_none_index();
    roots[root].next = text_doc_none_index();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectRetiredRootOnFreeList) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 root = docs[id.v].root;
    ASSERT_TRUE(text_doc_free(state, id));
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    roots[root].gen = 0;
    expect_broken(state, "root free list");
    roots[root].gen = 2;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectDocFreeCountMismatch) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_free(state, id));
    state->text.doc_table.free = 0;
    expect_broken(state, "doc stats");
    state->text.doc_table.free = 1;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectUnlistedFreeDoc) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_free(state, id));
    state->text.doc_table.free_head = text_doc_none_index();
    expect_broken(state, "doc stats");
    state->text.doc_table.free_head = id.v;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectFreeDocCountMismatch) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId a = text_doc_alloc(state);
    TextDocId b = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(a));
    ASSERT_FALSE(text_doc_is_none(b));
    ASSERT_TRUE(text_doc_free(state, a));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 root_b = docs[b.v].root;
    docs[b.v].live = 0;
    docs[b.v].versions = 0;
    docs[b.v].root = text_doc_none_index();
    state->text.doc_table.used = 0;
    expect_broken(state, "doc stats");
    docs[b.v].live = 1;
    docs[b.v].versions = 1;
    docs[b.v].root = root_b;
    state->text.doc_table.used = 1;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, InvariantsRejectRootFreeCountMismatch) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_free(state, id));
    state->text.root_table.free = 0;
    expect_broken(state, "root stats");
    state->text.root_table.free = 1;
    arc_state_destroy(state);
}

static void expect_doc_table_broken(ArcState* state, const char* msg) {
    char err[80];
    err[0] = 0;
    EXPECT_FALSE(text_doc_table_check_invariants(state, err, 80));
    EXPECT_STREQ(err, msg);
}

static void expect_root_table_broken(ArcState* state, const char* msg) {
    char err[80];
    err[0] = 0;
    EXPECT_FALSE(text_doc_root_table_check_invariants(state, err, 80));
    EXPECT_STREQ(err, msg);
}

TEST(TextDocCoverage, DocTableInvariantsRejectNullState) {
    reset_hooks();
    char err[8];
    err[0] = 0;
    EXPECT_FALSE(text_doc_table_check_invariants(nullptr, err, 8));
    EXPECT_STREQ(err, "null");
}

TEST(TextDocCoverage, RootTableInvariantsRejectNullState) {
    reset_hooks();
    char err[8];
    err[0] = 0;
    EXPECT_FALSE(text_doc_root_table_check_invariants(nullptr, err, 8));
    EXPECT_STREQ(err, "null");
}

TEST(TextDocCoverage, DocTableInvariantsRejectBadArenaFd) {
    reset_hooks();
    ArcState* state = fresh();
    I32 fd = state->text.docs.fd;
    state->text.docs.fd = -1;
    expect_doc_table_broken(state, "doc arena");
    state->text.docs.fd = fd;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectBadArenaFd) {
    reset_hooks();
    ArcState* state = fresh();
    I32 fd = state->text.roots.fd;
    state->text.roots.fd = -1;
    expect_root_table_broken(state, "root arena");
    state->text.roots.fd = fd;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectCapMismatch) {
    reset_hooks();
    ArcState* state = fresh();
    U32 cap = state->text.doc_table.cap;
    state->text.doc_table.cap = (U32)(state->text.docs.cap / sizeof(TextDocRootRec)) + 1u;
    expect_doc_table_broken(state, "doc cap");
    state->text.doc_table.cap = cap;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectCapMismatch) {
    reset_hooks();
    ArcState* state = fresh();
    U32 cap = state->text.root_table.cap;
    state->text.root_table.cap = (U32)(state->text.roots.cap / sizeof(TextDocRoot)) + 1u;
    expect_root_table_broken(state, "root cap");
    state->text.root_table.cap = cap;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectSlotsPastCap) {
    reset_hooks();
    ArcState* state = fresh();
    U32 slots = state->text.doc_table.slots;
    state->text.doc_table.slots = state->text.doc_table.cap + 1u;
    expect_doc_table_broken(state, "doc cap");
    state->text.doc_table.slots = slots;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectSlotsPastCap) {
    reset_hooks();
    ArcState* state = fresh();
    U32 slots = state->text.root_table.slots;
    state->text.root_table.slots = state->text.root_table.cap + 1u;
    expect_root_table_broken(state, "root cap");
    state->text.root_table.slots = slots;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectReservedNextFree) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[0].next_free = 1;
    expect_doc_table_broken(state, "doc reserved");
    docs[0].next_free = text_doc_none_index();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectReservedNextFree) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    roots[0].next_free = 1;
    expect_root_table_broken(state, "root reserved");
    roots[0].next_free = text_doc_none_index();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectLiveNextFree) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[id.v].next_free = id.v;
    expect_doc_table_broken(state, "doc live");
    docs[id.v].next_free = text_doc_none_index();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectUnclearedFreeRecord) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_free(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[id.v].versions = 1;
    expect_doc_table_broken(state, "doc free");
    docs[id.v].versions = 0;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectRetiredLeftoverRoot) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId first = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_free(state, first));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[first.v].gen = 0xffffffffu;
    TextDocId wrapped = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_free(state, wrapped));
    docs[first.v].root = 1;
    expect_doc_table_broken(state, "doc retired");
    docs[first.v].root = text_doc_none_index();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectLiveNextFree) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    roots[docs[id.v].root].next_free = docs[id.v].root;
    expect_root_table_broken(state, "root live");
    roots[docs[id.v].root].next_free = text_doc_none_index();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectLinkedFreeRoot) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 root = docs[id.v].root;
    ASSERT_TRUE(text_doc_free(state, id));
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    roots[root].prev = root;
    expect_root_table_broken(state, "root free");
    roots[root].prev = text_doc_none_index();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectRetiredLeftoverLink) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 root = docs[id.v].root;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    roots[root].gen = 0xffffffffu;
    ASSERT_TRUE(text_doc_free(state, id));
    roots[root].next = root;
    expect_root_table_broken(state, "root retired");
    roots[root].next = text_doc_none_index();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectVersionCircleThatClosesEarly) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 root = docs[id.v].root;
    roots[root].version = 2;
    expect_root_table_broken(state, "root version");
    roots[root].version = 1;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectVersionGap) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 root = docs[id.v].root;
    U32 prev = roots[root].prev;
    roots[prev].version = 3;
    expect_root_table_broken(state, "root version");
    roots[prev].version = 1;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, CombinedInvariantsRejectCurrentRootThatIsNotNewest) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 newest = docs[id.v].root;
    docs[id.v].root = roots[newest].prev;
    expect_broken(state, "doc version");
    docs[id.v].root = newest;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, CombinedInvariantsRejectSharedRootCircle) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId a = text_doc_alloc(state);
    TextDocId b = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 root_b = docs[b.v].root;
    docs[b.v].root = docs[a.v].root;
    expect_broken(state, "root owner");
    docs[b.v].root = root_b;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, CombinedInvariantsRejectOrphanLiveRoot) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    U32 orphan = text_doc_root_alloc(&state->text.root_table, 1);
    ASSERT_NE(orphan, text_doc_none_index());
    expect_broken(state, "root stats");
    ASSERT_TRUE(text_doc_root_free(&state->text.root_table, orphan));
    ASSERT_TRUE(text_doc_live(state, id));
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectOpenCircle) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 root = docs[id.v].root;
    U32 next = roots[root].next;
    roots[root].next = root;
    roots[root].prev = root;
    expect_root_table_broken(state, "root circle");
    roots[root].next = next;
    roots[root].prev = next;
    roots[next].next = root;
    roots[next].prev = root;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, CombinedInvariantsRejectNullRootPointer) {
    reset_hooks();
    ArcState* state = fresh();
    U8* ptr = state->text.roots.ptr;
    state->text.roots.ptr = nullptr;
    expect_broken(state, "root arena");
    state->text.roots.ptr = ptr;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, CombinedInvariantsRejectZeroRootCap) {
    reset_hooks();
    ArcState* state = fresh();
    U32 cap = state->text.root_table.cap;
    state->text.root_table.cap = 0;
    expect_broken(state, "root cap");
    state->text.root_table.cap = cap;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, CombinedInvariantsRejectRootSlotsPastCap) {
    reset_hooks();
    ArcState* state = fresh();
    U32 slots = state->text.root_table.slots;
    state->text.root_table.slots = state->text.root_table.cap + 1u;
    expect_broken(state, "root cap");
    state->text.root_table.slots = slots;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, CombinedInvariantsRejectCircleShorterThanVersionCount) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    ASSERT_TRUE(text_doc_add_version(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 current = docs[id.v].root;
    U32 mid = roots[current].prev;
    U32 oldest = roots[mid].prev;
    roots[current].prev = mid;
    roots[mid].next = current;
    roots[mid].prev = current;
    roots[current].next = mid;
    expect_broken(state, "root circle");
    roots[current].prev = mid;
    roots[current].next = oldest;
    roots[mid].prev = oldest;
    roots[mid].next = current;
    roots[oldest].prev = current;
    roots[oldest].next = mid;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, CombinedInvariantsRejectWalkThatMissesCurrentRoot) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    ASSERT_TRUE(text_doc_add_version(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 newest = docs[id.v].root;
    U32 mid = roots[newest].prev;
    docs[id.v].root = mid;
    docs[id.v].versions = 2;
    expect_broken(state, "root circle");
    docs[id.v].root = newest;
    docs[id.v].versions = 3;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, CombinedInvariantsRejectDeadRootDuringVersionWalk) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 current = docs[id.v].root;
    U32 prev = roots[current].prev;
    roots[prev].version = 0;
    expect_broken(state, "doc live");
    roots[prev].version = 1;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectNullArena) {
    reset_hooks();
    ArcState* state = fresh();
    pe::EcsArena* arena = state->text.doc_table.arena;
    state->text.doc_table.arena = nullptr;
    expect_doc_table_broken(state, "doc arena");
    state->text.doc_table.arena = arena;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectNullArenaPointer) {
    reset_hooks();
    ArcState* state = fresh();
    U8* ptr = state->text.docs.ptr;
    state->text.docs.ptr = nullptr;
    expect_doc_table_broken(state, "doc arena");
    state->text.docs.ptr = ptr;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectSmallArenaCap) {
    reset_hooks();
    ArcState* state = fresh();
    U64 cap = state->text.docs.cap;
    state->text.docs.cap = 2048;
    expect_doc_table_broken(state, "doc arena");
    state->text.docs.cap = cap;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectUnalignedArenaCap) {
    reset_hooks();
    ArcState* state = fresh();
    U64 cap = state->text.docs.cap;
    state->text.docs.cap = 4097;
    expect_doc_table_broken(state, "doc arena");
    state->text.docs.cap = cap;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectArenaUsedMismatch) {
    reset_hooks();
    ArcState* state = fresh();
    U64 used = state->text.docs.used;
    state->text.docs.used = 0;
    expect_doc_table_broken(state, "doc arena");
    state->text.docs.used = used;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectZeroCap) {
    reset_hooks();
    ArcState* state = fresh();
    U32 cap = state->text.doc_table.cap;
    state->text.doc_table.cap = 0;
    expect_doc_table_broken(state, "doc cap");
    state->text.doc_table.cap = cap;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectZeroSlots) {
    reset_hooks();
    ArcState* state = fresh();
    U32 slots = state->text.doc_table.slots;
    state->text.doc_table.slots = 0;
    expect_doc_table_broken(state, "doc cap");
    state->text.doc_table.slots = slots;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectReservedVersions) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[0].versions = 1;
    expect_doc_table_broken(state, "doc reserved");
    docs[0].versions = 0;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectReservedRoot) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[0].root = 1;
    expect_doc_table_broken(state, "doc reserved");
    docs[0].root = text_doc_none_index();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectLiveNoneRoot) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 root = docs[id.v].root;
    docs[id.v].root = text_doc_none_index();
    expect_doc_table_broken(state, "doc live");
    docs[id.v].root = root;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectLiveReservedRoot) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 root = docs[id.v].root;
    docs[id.v].root = text_doc_reserved_index();
    expect_doc_table_broken(state, "doc live");
    docs[id.v].root = root;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectFreeRoot) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_free(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[id.v].root = 1;
    expect_doc_table_broken(state, "doc free");
    docs[id.v].root = text_doc_none_index();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectRetiredVersions) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId first = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_free(state, first));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[first.v].gen = 0xffffffffu;
    TextDocId wrapped = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_free(state, wrapped));
    docs[first.v].versions = 1;
    expect_doc_table_broken(state, "doc retired");
    docs[first.v].versions = 0;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectRetiredNextFree) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId first = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_free(state, first));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[first.v].gen = 0xffffffffu;
    TextDocId wrapped = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_free(state, wrapped));
    docs[first.v].next_free = 1;
    expect_doc_table_broken(state, "doc retired");
    docs[first.v].next_free = text_doc_none_index();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectNullErrorBuffer) {
    reset_hooks();
    ArcState* state = fresh();
    I32 fd = state->text.docs.fd;
    state->text.docs.fd = -1;
    EXPECT_FALSE(text_doc_table_check_invariants(state, nullptr, 8));
    state->text.docs.fd = fd;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, DocTableInvariantsRejectZeroErrorCap) {
    reset_hooks();
    ArcState* state = fresh();
    char err[8];
    err[0] = 'x';
    I32 fd = state->text.docs.fd;
    state->text.docs.fd = -1;
    EXPECT_FALSE(text_doc_table_check_invariants(state, err, 0));
    EXPECT_EQ(err[0], 'x');
    state->text.docs.fd = fd;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectNullArena) {
    reset_hooks();
    ArcState* state = fresh();
    pe::EcsArena* arena = state->text.root_table.arena;
    state->text.root_table.arena = nullptr;
    expect_root_table_broken(state, "root arena");
    state->text.root_table.arena = arena;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectSmallArenaCap) {
    reset_hooks();
    ArcState* state = fresh();
    U64 cap = state->text.roots.cap;
    state->text.roots.cap = 2048;
    expect_root_table_broken(state, "root arena");
    state->text.roots.cap = cap;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectUnalignedArenaCap) {
    reset_hooks();
    ArcState* state = fresh();
    U64 cap = state->text.roots.cap;
    state->text.roots.cap = 4097;
    expect_root_table_broken(state, "root arena");
    state->text.roots.cap = cap;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectArenaUsedMismatch) {
    reset_hooks();
    ArcState* state = fresh();
    U64 used = state->text.roots.used;
    state->text.roots.used = 0;
    expect_root_table_broken(state, "root arena");
    state->text.roots.used = used;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectZeroSlots) {
    reset_hooks();
    ArcState* state = fresh();
    U32 slots = state->text.root_table.slots;
    state->text.root_table.slots = 0;
    expect_root_table_broken(state, "root cap");
    state->text.root_table.slots = slots;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectPrevPastSlots) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 root = docs[id.v].root;
    U32 prev = roots[root].prev;
    roots[root].prev = state->text.root_table.slots;
    expect_root_table_broken(state, "root links");
    roots[root].prev = prev;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectNextPastSlots) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 root = docs[id.v].root;
    U32 next = roots[root].next;
    roots[root].next = state->text.root_table.slots;
    expect_root_table_broken(state, "root links");
    roots[root].next = next;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectPrevFreeRoot) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 root = docs[id.v].root;
    U32 prev = roots[root].prev;
    roots[root].prev = text_doc_reserved_index();
    expect_root_table_broken(state, "root links");
    roots[root].prev = prev;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectBrokenPrevNextLink) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 root = docs[id.v].root;
    U32 prev = roots[root].prev;
    U32 next = roots[prev].next;
    roots[prev].next = prev;
    expect_root_table_broken(state, "root links");
    roots[prev].next = next;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectFreeNextLink) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 root = docs[id.v].root;
    ASSERT_TRUE(text_doc_free(state, id));
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    roots[root].next = root;
    expect_root_table_broken(state, "root free");
    roots[root].next = text_doc_none_index();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectRetiredPrevLink) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 root = docs[id.v].root;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    roots[root].gen = 0xffffffffu;
    ASSERT_TRUE(text_doc_free(state, id));
    roots[root].prev = root;
    expect_root_table_broken(state, "root retired");
    roots[root].prev = text_doc_none_index();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectRetiredNextFree) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 root = docs[id.v].root;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    roots[root].gen = 0xffffffffu;
    ASSERT_TRUE(text_doc_free(state, id));
    roots[root].next_free = root;
    expect_root_table_broken(state, "root retired");
    roots[root].next_free = text_doc_none_index();
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectCircleWalkPastSlots) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId a = text_doc_alloc(state);
    TextDocId b = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 root_a = docs[a.v].root;
    U32 root_b = docs[b.v].root;
    U32 next_a = roots[root_a].next;
    roots[root_a].next = root_b;
    roots[root_b].next = root_b;
    expect_root_table_broken(state, "root circle");
    roots[root_a].next = next_a;
    roots[root_b].next = root_b;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectVersionWalkThatMissesNewest) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    ASSERT_TRUE(text_doc_add_version(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 newest = docs[id.v].root;
    U32 mid = roots[newest].prev;
    roots[newest].version = 2;
    roots[mid].version = 1;
    expect_root_table_broken(state, "root version");
    roots[newest].version = 3;
    roots[mid].version = 2;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectLiveCountMismatch) {
    reset_hooks();
    ArcState* state = fresh();
    state->text.root_table.used = 1;
    expect_root_table_broken(state, "root stats");
    state->text.root_table.used = 0;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectFreeRecordCountMismatch) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    U32 root = ((TextDocRootRec*)state->text.docs.ptr)[id.v].root;
    ASSERT_TRUE(text_doc_free(state, id));
    state->text.root_table.free = 0;
    state->text.root_table.free_head = text_doc_none_index();
    expect_root_table_broken(state, "root stats");
    state->text.root_table.free = 1;
    state->text.root_table.free_head = root;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectNullErrorBuffer) {
    reset_hooks();
    ArcState* state = fresh();
    I32 fd = state->text.roots.fd;
    state->text.roots.fd = -1;
    EXPECT_FALSE(text_doc_root_table_check_invariants(state, nullptr, 8));
    state->text.roots.fd = fd;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsRejectZeroErrorCap) {
    reset_hooks();
    ArcState* state = fresh();
    char err[8];
    err[0] = 'x';
    I32 fd = state->text.roots.fd;
    state->text.roots.fd = -1;
    EXPECT_FALSE(text_doc_root_table_check_invariants(state, err, 0));
    EXPECT_EQ(err[0], 'x');
    state->text.roots.fd = fd;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableInvariantsTruncateErrorText) {
    reset_hooks();
    ArcState* state = fresh();
    char err[2];
    err[0] = 0;
    I32 fd = state->text.roots.fd;
    state->text.roots.fd = -1;
    EXPECT_FALSE(text_doc_root_table_check_invariants(state, err, 2));
    EXPECT_EQ(err[1], 0);
    state->text.roots.fd = fd;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableCheckRejectsNullStateWithNullErrorBuffer) {
    reset_hooks();
    EXPECT_FALSE(text_doc_root_table_check_invariants(nullptr, nullptr, 8));
}

TEST(TextDocCoverage, RootTableInvariantsRejectPrevNextMismatch) {
    reset_hooks();
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    U32 root = docs[id.v].root;
    U32 prev = roots[root].prev;
    roots[root].prev = root;
    expect_root_table_broken(state, "root links");
    roots[root].prev = prev;
    arc_state_destroy(state);
}

TEST(TextDocCoverage, RootTableCheckRejectsNullStateWithZeroErrorCap) {
    reset_hooks();
    char err[8];
    err[0] = 'x';
    EXPECT_FALSE(text_doc_root_table_check_invariants(nullptr, err, 0));
    EXPECT_EQ(err[0], 'x');
}
