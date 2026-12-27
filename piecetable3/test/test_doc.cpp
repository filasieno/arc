#include "piecetable3/state.hpp"
#include "piecetable3/text_doc.hpp"
#include "text_doc_store.hpp"
#include "text_rec_store.hpp"

#include "ecs/arena.hpp"

#include <gtest/gtest.h>
#include <string.h>

using namespace piecetable3;

static ArcState* fresh() {
    ArcState* state = arc_state_create();
    EXPECT_NE(state, nullptr);
    return state;
}

static void check_docs(ArcState* state) {
    char err[80];
    err[0] = 'x';
    EXPECT_TRUE(text_doc_table_check_invariants(state, err, 80)) << err;
    EXPECT_STREQ(err, "");
    err[0] = 'x';
    EXPECT_TRUE(text_doc_root_table_check_invariants(state, err, 80)) << err;
    EXPECT_STREQ(err, "");
    err[0] = 'x';
    EXPECT_TRUE(text_doc_check_invariants(state, err, 80)) << err;
    EXPECT_STREQ(err, "");
}

TEST(TextDoc, CreateStartsBothTablesAt4KExtent) {
    ArcState* state = fresh();
    EXPECT_EQ(state->text.docs.cap, 4096u);
    EXPECT_EQ(state->text.roots.cap, 4096u);
    EXPECT_EQ(text_doc_table_cap(state), 4096u / sizeof(TextDocRootRec));
    EXPECT_EQ(text_doc_root_table_cap(state), 4096u / sizeof(TextDocRoot));
    EXPECT_EQ(sizeof(TextDocRoot), 64u);
    EXPECT_GE(state->text.docs.fd, 0);
    EXPECT_GE(state->text.roots.fd, 0);
    check_docs(state);
    arc_state_destroy(state);
}

TEST(TextDoc, ReservedSlotZeroStaysFreeAndOffTheFreeList) {
    ArcState* state = fresh();
    EXPECT_EQ(state->text.doc_table.slots, 1u);
    EXPECT_EQ(state->text.root_table.slots, 1u);
    EXPECT_EQ(state->text.doc_table.free_head, text_doc_none_index());
    EXPECT_EQ(state->text.root_table.free_head, text_doc_none_index());
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    EXPECT_EQ(docs[0].gen, 0u);
    EXPECT_EQ(docs[0].live, 0u);
    EXPECT_EQ(text_doc_root_gen(&state->text.root_table, 0), 0u);
    EXPECT_FALSE(text_doc_root_live(&state->text.root_table, 0));
    EXPECT_EQ(text_doc_root_version(&state->text.root_table, 0), 0u);
    check_docs(state);
    arc_state_destroy(state);
}

TEST(TextDoc, AllocCreatesDocumentWithVersionOne) {
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_NE(id.v, 0u);
    EXPECT_EQ(id.gen, 1u);
    EXPECT_TRUE(text_doc_live(state, id));
    EXPECT_EQ(text_doc_gen(state, id), 1u);
    EXPECT_EQ(text_doc_versions(state, id), 1u);
    EXPECT_EQ(text_doc_version(state, id), 1u);
    EXPECT_EQ(text_doc_table_used(state), 1u);
    EXPECT_EQ(text_doc_root_table_used(state), 1u);
    check_docs(state);
    arc_state_destroy(state);
}

TEST(TextDoc, GenerationZeroIsInvalid) {
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(id));
    TextDocId bad = id;
    bad.gen = 0;
    EXPECT_TRUE(text_doc_is_none(bad));
    EXPECT_FALSE(text_doc_live(state, bad));
    EXPECT_EQ(text_doc_gen(state, bad), 0u);
    EXPECT_FALSE(text_doc_free(state, bad));
    EXPECT_TRUE(text_doc_live(state, id));
    check_docs(state);
    arc_state_destroy(state);
}

TEST(TextDoc, ReservedIndexZeroIsInvalid) {
    ArcState* state = fresh();
    TextDocId id{};
    id.v = 0;
    id.gen = 1;
    EXPECT_TRUE(text_doc_is_none(id));
    EXPECT_FALSE(text_doc_live(state, id));
    EXPECT_FALSE(text_doc_free(state, id));
    check_docs(state);
    arc_state_destroy(state);
}

TEST(TextDoc, FreeRejectsStaleGeneration) {
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_doc_free(state, id));
    EXPECT_FALSE(text_doc_live(state, id));
    EXPECT_FALSE(text_doc_free(state, id));
    TextDocId again = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(again));
    EXPECT_EQ(again.v, id.v);
    EXPECT_EQ(again.gen, id.gen + 1u);
    EXPECT_FALSE(text_doc_live(state, id));
    EXPECT_TRUE(text_doc_live(state, again));
    check_docs(state);
    arc_state_destroy(state);
}

TEST(TextDoc, FreeReturnsSlotToTheFreeList) {
    ArcState* state = fresh();
    TextDocId a = text_doc_alloc(state);
    TextDocId b = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(a));
    ASSERT_FALSE(text_doc_is_none(b));
    ASSERT_TRUE(text_doc_free(state, a));
    EXPECT_EQ(text_doc_table_used(state), 1u);
    EXPECT_EQ(text_doc_table_free(state), 1u);
    EXPECT_EQ(text_doc_root_table_used(state), 1u);
    EXPECT_EQ(text_doc_root_table_free(state), 1u);
    TextDocId c = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(c));
    EXPECT_EQ(c.v, a.v);
    EXPECT_EQ(text_doc_table_free(state), 0u);
    check_docs(state);
    arc_state_destroy(state);
}

TEST(TextDoc, AddVersionBuildsCircularPreviousList) {
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_doc_add_version(state, id));
    ASSERT_TRUE(text_doc_add_version(state, id));
    EXPECT_EQ(text_doc_versions(state, id), 3u);
    EXPECT_EQ(text_doc_version(state, id), 3u);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 current = docs[id.v].root;
    U32 prev = text_doc_root_prev(&state->text.root_table, current);
    U32 older = text_doc_root_prev(&state->text.root_table, prev);
    EXPECT_EQ(text_doc_root_version(&state->text.root_table, current), 3u);
    EXPECT_EQ(text_doc_root_version(&state->text.root_table, prev), 2u);
    EXPECT_EQ(text_doc_root_version(&state->text.root_table, older), 1u);
    EXPECT_EQ(text_doc_root_next(&state->text.root_table, older), prev);
    EXPECT_EQ(text_doc_root_next(&state->text.root_table, prev), current);
    EXPECT_EQ(text_doc_root_next(&state->text.root_table, current), older);
    EXPECT_EQ(text_doc_root_prev(&state->text.root_table, older), current);
    check_docs(state);
    arc_state_destroy(state);
}

TEST(TextDoc, VersionCountEqualsRootCountAndWalkReturns) {
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    ASSERT_TRUE(text_doc_add_version(state, id));
    EXPECT_EQ(text_doc_versions(state, id), 3u);
    EXPECT_EQ(text_doc_version(state, id), text_doc_versions(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 current = docs[id.v].root;
    EXPECT_EQ(text_doc_root_version(&state->text.root_table, current), text_doc_version(state, id));
    U32 cur = current;
    U32 seen = 0;
    do {
        seen += 1u;
        cur = text_doc_root_prev(&state->text.root_table, cur);
    } while (cur != current && seen < text_doc_versions(state, id));
    EXPECT_EQ(seen, 3u);
    EXPECT_EQ(cur, current);
    check_docs(state);
    arc_state_destroy(state);
}

TEST(TextDoc, FreeReleasesEveryVersionRoot) {
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_TRUE(text_doc_add_version(state, id));
    ASSERT_TRUE(text_doc_free(state, id));
    EXPECT_EQ(text_doc_table_used(state), 0u);
    EXPECT_EQ(text_doc_root_table_used(state), 0u);
    EXPECT_EQ(text_doc_root_table_free(state), 2u);
    check_docs(state);
    arc_state_destroy(state);
}

TEST(TextDoc, FreeRootIsTaggedByVersionZero) {
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 root = docs[id.v].root;
    ASSERT_TRUE(text_doc_free(state, id));
    EXPECT_FALSE(text_doc_root_live(&state->text.root_table, root));
    EXPECT_EQ(text_doc_root_version(&state->text.root_table, root), 0u);
    check_docs(state);
    arc_state_destroy(state);
}

TEST(TextDoc, CheckInvariantsAcceptHealthyTables) {
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_doc_add_version(state, id));
    check_docs(state);
    arc_state_destroy(state);
}

TEST(TextDoc, NoneAndNullAccessorsStayEmpty) {
    EXPECT_TRUE(text_doc_is_none(text_doc_none()));
    EXPECT_EQ(text_doc_alloc(nullptr).gen, 0u);
    EXPECT_FALSE(text_doc_free(nullptr, text_doc_none()));
    EXPECT_FALSE(text_doc_live(nullptr, text_doc_none()));
    EXPECT_EQ(text_doc_versions(nullptr, text_doc_none()), 0u);
    EXPECT_EQ(text_doc_version(nullptr, text_doc_none()), 0u);
    EXPECT_FALSE(text_doc_add_version(nullptr, text_doc_none()));
    EXPECT_EQ(text_doc_table_cap(nullptr), 0u);
    EXPECT_EQ(text_doc_table_used(nullptr), 0u);
    EXPECT_EQ(text_doc_table_free(nullptr), 0u);
    EXPECT_EQ(text_doc_root_table_cap(nullptr), 0u);
    EXPECT_EQ(text_doc_root_table_used(nullptr), 0u);
    EXPECT_EQ(text_doc_root_table_free(nullptr), 0u);
    char err[16];
    err[0] = 0;
    EXPECT_FALSE(text_doc_check_invariants(nullptr, err, 16));
}

TEST(TextDoc, DocTableGrowsBy4KExtent) {
    ArcState* state = fresh();
    U32 cap = text_doc_table_cap(state);
    while (state->text.doc_table.slots < cap) {
        TextDocId id = text_doc_alloc(state);
        ASSERT_FALSE(text_doc_is_none(id));
    }
    TextDocId extra = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(extra));
    EXPECT_EQ(state->text.docs.cap, 8192u);
    EXPECT_EQ(text_doc_table_cap(state), 8192u / sizeof(TextDocRootRec));
    check_docs(state);
    arc_state_destroy(state);
}

TEST(TextDoc, RootTableGrowsBy4KExtent) {
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(id));
    U32 cap = text_doc_root_table_cap(state);
    while (state->text.root_table.slots < cap) {
        ASSERT_TRUE(text_doc_add_version(state, id));
    }
    ASSERT_TRUE(text_doc_add_version(state, id));
    EXPECT_EQ(state->text.roots.cap, 8192u);
    EXPECT_EQ(text_doc_root_table_cap(state), 8192u / sizeof(TextDocRoot));
    check_docs(state);
    arc_state_destroy(state);
}

TEST(TextDoc, GenerationWrapRetiresDocumentSlot) {
    ArcState* state = fresh();
    TextDocId first = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(first));
    ASSERT_TRUE(text_doc_free(state, first));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    docs[first.v].gen = 0xffffffffu;
    TextDocId wrapped = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(wrapped));
    EXPECT_EQ(wrapped.v, first.v);
    EXPECT_EQ(wrapped.gen, 0xffffffffu);
    ASSERT_TRUE(text_doc_free(state, wrapped));
    EXPECT_EQ(docs[first.v].gen, 0u);
    EXPECT_EQ(docs[first.v].live, 0u);
    TextDocId next = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(next));
    EXPECT_NE(next.v, first.v);
    check_docs(state);
    arc_state_destroy(state);
}

TEST(TextDoc, GenerationWrapRetiresRootSlot) {
    ArcState* state = fresh();
    TextDocId id = text_doc_alloc(state);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 root = docs[id.v].root;
    TextDocRoot* roots = (TextDocRoot*)state->text.roots.ptr;
    roots[root].gen = 0xffffffffu;
    ASSERT_TRUE(text_doc_free(state, id));
    EXPECT_EQ(roots[root].gen, 0u);
    EXPECT_EQ(roots[root].version, 0u);
    TextDocId next = text_doc_alloc(state);
    ASSERT_FALSE(text_doc_is_none(next));
    EXPECT_NE(docs[next.v].root, root);
    check_docs(state);
    arc_state_destroy(state);
}
