#include "piecetable3/document.hpp"
#include "piecetable3/line_node.hpp"
#include "piecetable3/messages.hpp"
#include "piecetable3/segment_pool.hpp"
#include "piecetable3/text_node_hdl_pool.hpp"
#include "piecetable3/text_document_system.hpp"
#include "text_document_system_store.hpp"
#include "text_doc_store.hpp"
#include "text_rec_store.hpp"

#include <gtest/gtest.h>
#include <string.h>

using namespace piecetable3;

static ArcState* fresh() {
    ArcState* state = arc_state_create();
    EXPECT_NE(state, nullptr);
    return state;
}

static void expect_text(ArcState* state, TextDocId id, const char* want) {
    U8 buf[4096];
    U64 n = text_doc_get_text(state, id, buf, sizeof(buf));
    EXPECT_EQ(n, strlen(want));
    EXPECT_EQ(memcmp(buf, want, n), 0);
}

TEST(Document, OpenStoresTreeHandleOnRoot) {
    ArcState* state = fresh();
    TextDocId id = text_doc_open(state, (const U8*)"ab\n", 3, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    TextNodeHdl tree = text_doc_tree(state, id);
    EXPECT_FALSE(text_node_hdl_is_none(tree));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* root = text_doc_root_ptr(&state->text.root_table, docs[id.v].root);
    EXPECT_EQ(root->tree, tree.v);
    EXPECT_EQ(root->tree_gen, tree.gen);
    EXPECT_EQ(text_doc_line_count(state, id), 2u);
    EXPECT_EQ(text_doc_lsp_version(state, id), 0u);
    char err[80];
    EXPECT_TRUE(text_doc_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, EmptyOpenIsOneEmptyLine) {
    ArcState* state = fresh();
    TextDocId id = text_doc_open(state, (const U8*)"", 0, 0);
    EXPECT_EQ(text_doc_line_count(state, id), 1u);
    EXPECT_EQ(text_doc_units(state, id), 0u);
    expect_text(state, id, "");
    arc_state_destroy(state);
}

TEST(Document, FourLineSetupHasEmptyLineAndRope) {
    ArcState* state = fresh();
    char rope[1001];
    memset(rope, 'x', 1000);
    rope[1000] = 0;
    char text[1200];
    memcpy(text, "ab\n\n", 4);
    memcpy(text + 4, rope, 1000);
    text[1004] = '\n';
    text[1005] = 'z';
    TextDocId id = text_doc_open(state, (const U8*)text, 1006, 1);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_doc_line_count(state, id), 4u);
    TextNodeHdl tree = text_doc_tree(state, id);
    U8* raw = segment_pool_at(state->text.segs, text_node_hdl_segment(state->text.hdls, tree), text_node_hdl_offset(state->text.hdls, tree));
    LineLink* links = (LineLink*)(raw + 32);
    EXPECT_EQ(links[1].kind, LineLinkEmpty);
    EXPECT_TRUE(links[2].kind == LineLinkNode2 || links[2].kind == LineLinkNode3);
    char err[80];
    EXPECT_TRUE(text_doc_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, RangeChangeInsertsAndDeletes) {
    ArcState* state = fresh();
    TextDocId id = text_doc_open(state, (const U8*)"abcd\nef", 7, 0);
    ASSERT_TRUE(text_doc_change_range(state, id, TextRange{0, 2, 0, 2}, (const U8*)"XY", 2, 1));
    expect_text(state, id, "abXYcd\nef");
    ASSERT_TRUE(text_doc_change_range(state, id, TextRange{0, 2, 0, 4}, (const U8*)"", 0, 2));
    expect_text(state, id, "abcd\nef");
    EXPECT_EQ(text_doc_lsp_version(state, id), 2u);
    arc_state_destroy(state);
}

TEST(Document, QueriesMatchFourLineFile) {
    ArcState* state = fresh();
    TextDocId id = text_doc_open(state, (const U8*)"ABCDE\nFGHIJ\nKLMNO\n", 18, 0);
    EXPECT_EQ(text_doc_line_count(state, id), 4u);
    EXPECT_EQ(text_doc_offset_at(state, id, TextPos{3, 0}), 18);
    TextPos p = text_doc_position_at(state, id, 18);
    EXPECT_EQ(p.line, 3);
    EXPECT_EQ(p.character, 0);
    U8 eol[2];
    EXPECT_EQ(text_doc_eol(state, id, 0, eol, 2), 1u);
    EXPECT_EQ(eol[0], (U8)'\n');
    arc_state_destroy(state);
}

TEST(Document, CommitMarksCurrentRoot) {
    ArcState* state = fresh();
    TextDocId id = text_doc_open(state, (const U8*)"a", 1, 3);
    EXPECT_TRUE(text_doc_commit(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* root = text_doc_root_ptr(&state->text.root_table, docs[id.v].root);
    EXPECT_EQ(root->committed, 1u);
    arc_state_destroy(state);
}

TEST(Document, ThreeChunkLineUsesNode3) {
    ArcState* state = fresh();
    char text[48];
    memset(text, 'n', 48);
    TextDocId id = text_doc_open(state, (const U8*)text, 48, 0);
    TextNodeHdl tree = text_doc_tree(state, id);
    U8* raw = segment_pool_at(state->text.segs, text_node_hdl_segment(state->text.hdls, tree), text_node_hdl_offset(state->text.hdls, tree));
    LineLink* links = (LineLink*)(raw + 32);
    EXPECT_EQ(links[0].kind, LineLinkNode3);
    char err[80];
    EXPECT_TRUE(text_doc_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, FourChunkLineUsesInternalRope) {
    ArcState* state = fresh();
    char text[64];
    memset(text, 'n', 64);
    TextDocId id = text_doc_open(state, (const U8*)text, 64, 0);
    TextNodeHdl tree = text_doc_tree(state, id);
    U8* raw = segment_pool_at(state->text.segs, text_node_hdl_segment(state->text.hdls, tree), text_node_hdl_offset(state->text.hdls, tree));
    LineLink* links = (LineLink*)(raw + 32);
    EXPECT_TRUE(links[0].kind == LineLinkNode2 || links[0].kind == LineLinkNode3);
    char err[80];
    EXPECT_TRUE(text_doc_tree_check(state, id, err, 80)) << err;
    U8 out[64];
    EXPECT_EQ(text_doc_get_text(state, id, out, 64), 64u);
    arc_state_destroy(state);
}

TEST(Document, CloseDropsDocument) {
    ArcState* state = fresh();
    TextDocId id = text_doc_open(state, (const U8*)"a", 1, 0);
    EXPECT_TRUE(text_doc_close(state, id));
    EXPECT_FALSE(text_doc_has(state, id));
    arc_state_destroy(state);
}

TEST(Messages, SyncNotificationsOpenChangeSaveClose) {
    ArcState* state = fresh();
    DidOpenTextDocumentParams open{};
    open.text_document.version = 0;
    open.text_document.text = (const U8*)"hi";
    open.text_document.bytes = 2;
    EXPECT_TRUE(did_open(state, open));
    TextDocId id{};
    id.v = 1;
    id.gen = 1;
    ASSERT_TRUE(text_doc_has(state, id));
    TextDocumentContentChangeEvent change{};
    change.has_range = 0;
    change.text = (const U8*)"yo";
    change.bytes = 2;
    DidChangeTextDocumentParams did{};
    did.id = id;
    did.version = 1;
    did.changes = &change;
    did.change_count = 1;
    EXPECT_TRUE(did_change(state, did));
    expect_text(state, id, "yo");
    WillSaveTextDocumentParams will{};
    will.id = id;
    EXPECT_TRUE(will_save(state, will));
    EXPECT_TRUE(will_save_wait_until(state, will));
    DidSaveTextDocumentParams save{};
    save.id = id;
    EXPECT_TRUE(did_save(state, save));
    DidCloseTextDocumentParams close{};
    close.id = id;
    EXPECT_TRUE(did_close(state, close));
    EXPECT_FALSE(text_doc_has(state, id));
    arc_state_destroy(state);
}

TEST(Document, NullAndMissingIdsAreRejected) {
    EXPECT_TRUE(text_doc_is_none(text_doc_open(nullptr, (const U8*)"a", 1, 0)));
    EXPECT_FALSE(text_doc_close(nullptr, text_doc_none()));
    EXPECT_FALSE(text_doc_change_full(nullptr, text_doc_none(), (const U8*)"a", 1, 1));
    EXPECT_FALSE(text_doc_commit(nullptr, text_doc_none()));
    EXPECT_FALSE(text_doc_has(nullptr, text_doc_none()));
    EXPECT_EQ(text_doc_line_count(nullptr, text_doc_none()), 0u);
    EXPECT_EQ(text_doc_get_text(nullptr, text_doc_none(), nullptr, 0), 0u);
    EXPECT_EQ(text_doc_lsp_version(nullptr, text_doc_none()), 0u);
}

TEST(Document, CrAndCrLfQueries) {
    ArcState* state = fresh();
    TextDocId id = text_doc_open(state, (const U8*)"a\r\nb\rc", 6, 0);
    EXPECT_EQ(text_doc_line_count(state, id), 3u);
    U8 eol[2];
    EXPECT_EQ(text_doc_eol(state, id, 0, eol, 2), 2u);
    EXPECT_EQ(eol[0], (U8)'\r');
    EXPECT_EQ(eol[1], (U8)'\n');
    EXPECT_EQ(text_doc_eol(state, id, 1, eol, 2), 1u);
    EXPECT_EQ(eol[0], (U8)'\r');
    TextRange r = text_doc_line_range(state, id, 0);
    EXPECT_EQ(r.end_char, 1);
    U8 buf[8];
    EXPECT_EQ(text_doc_get_range(state, id, TextRange{0, 0, 1, 1}, buf, 8), 4u);
    arc_state_destroy(state);
}

TEST(Document, MaxLinesIsZeroWhenStateIsNull) {
    EXPECT_EQ(text_doc_max_lines(nullptr), 0u);
}

TEST(Document, OpenRejectsMoreThanFourLines) {
    ArcState* state = fresh();
    EXPECT_EQ(text_doc_max_lines(state), 4u);
    EXPECT_TRUE(text_doc_is_none(text_doc_open(state, (const U8*)"a\nb\nc\nd\ne", 9, 0)));
    EXPECT_TRUE(text_doc_is_none(text_doc_open(state, (const U8*)"a\nb\nc\nd\n", 8, 0)));
    TextDocId id = text_doc_open(state, (const U8*)"a\nb\nc\nd", 7, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_doc_line_count(state, id), 4u);
    arc_state_destroy(state);
}

TEST(Document, ChangeRejectsMoreThanFourLines) {
    ArcState* state = fresh();
    TextDocId id = text_doc_open(state, (const U8*)"a\nb\nc\nd", 7, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_FALSE(text_doc_change_full(state, id, (const U8*)"a\nb\nc\nd\ne", 9, 1));
    expect_text(state, id, "a\nb\nc\nd");
    EXPECT_EQ(text_doc_line_count(state, id), 4u);
    EXPECT_FALSE(text_doc_change_range(state, id, TextRange{3, 1, 3, 1}, (const U8*)"\nx", 2, 2));
    expect_text(state, id, "a\nb\nc\nd");
    arc_state_destroy(state);
}

TEST(Document, ArcStateEmbedsTextDocumentSystem) {
    ArcState* state = fresh();
    EXPECT_NE(state->text.segs, nullptr);
    EXPECT_NE(state->text.hdls, nullptr);
    EXPECT_GT(state->text.table.slots, 0u);
    EXPECT_GT(state->text.doc_table.slots, 0u);
    EXPECT_GT(state->text.root_table.slots, 0u);
    TextDocId id = text_doc_open(state, (const U8*)"ab\ncd", 5, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_FALSE(text_rec_is_none(text_doc_record(state, id)));
    EXPECT_EQ(text_doc_versions(state, id), 1u);
    arc_state_destroy(state);
}

TEST(Document, UnchangedLineKeepsLinkAcrossVersions) {
    ArcState* state = fresh();
    TextDocId id = text_doc_open(state, (const U8*)"ab\ncd", 5, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    TextNodeHdl first = text_doc_tree(state, id);
    U8* raw = segment_pool_at(state->text.segs, text_node_hdl_segment(state->text.hdls, first), text_node_hdl_offset(state->text.hdls, first));
    ASSERT_NE(raw, nullptr);
    LineLink* links = (LineLink*)(raw + 32);
    U32 kept = links[0].target;
    U32 changed = links[1].target;
    ASSERT_TRUE(text_doc_change_full(state, id, (const U8*)"ab\nxy", 5, 1));
    TextNodeHdl second = text_doc_tree(state, id);
    EXPECT_NE(first.v, second.v);
    U8* next = segment_pool_at(state->text.segs, text_node_hdl_segment(state->text.hdls, second), text_node_hdl_offset(state->text.hdls, second));
    ASSERT_NE(next, nullptr);
    LineLink* now = (LineLink*)(next + 32);
    EXPECT_EQ(now[0].target, kept);
    EXPECT_NE(now[1].target, changed);
    expect_text(state, id, "ab\nxy");
    EXPECT_EQ(text_doc_versions(state, id), 2u);
    arc_state_destroy(state);
}

TEST(Messages, RangeDidChangeUsesUtf16Range) {
    ArcState* state = fresh();
    TextDocId id = text_doc_open(state, (const U8*)"abcd", 4, 0);
    TextDocumentContentChangeEvent change{};
    change.has_range = 1;
    change.range = TextRange{0, 1, 0, 3};
    change.text = (const U8*)"Z";
    change.bytes = 1;
    DidChangeTextDocumentParams did{};
    did.id = id;
    did.version = 2;
    did.changes = &change;
    did.change_count = 1;
    EXPECT_TRUE(did_change(state, did));
    expect_text(state, id, "aZd");
    arc_state_destroy(state);
}
