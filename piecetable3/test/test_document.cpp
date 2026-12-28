#include "piecetable3/document.hpp"
#include "line_node.hpp"
#include "piecetable3/messages.hpp"
#include "segment_pool.hpp"
#include "segment_record.hpp"
#include "text_node_hdl_pool.hpp"
#include "piecetable3/text_document_system.hpp"
#include "text_document_system_store.hpp"
#include "text_doc.hpp"
#include "text_doc_store.hpp"
#include "text_rec.hpp"
#include "text_rec_store.hpp"
#include "text_document_system_store.hpp"
#include "text_rope_store.hpp"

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
    U64 n = text_system_get_text(state, id, buf, sizeof(buf));
    EXPECT_EQ(n, strlen(want));
    EXPECT_EQ(memcmp(buf, want, n), 0);
}

TEST(Document, NonEmptyRootPointsAtLineVec) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"ab\n", 3, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    TextNodeHdl tree = text_system_tree(state, id);
    ASSERT_FALSE(text_node_hdl_is_none(tree));
    U8* raw = segment_record_body(&state->text, tree.v);
    ASSERT_NE(raw, nullptr);
    SegmentRecord kind = segment_record_kind(raw);
    EXPECT_TRUE(kind >= SegmentRecordLineVecLeaf2 && kind <= SegmentRecordLineVecInner16);
    EXPECT_NE(segment_node_version(raw), 0u);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, OpenStoresRootSizeAndCodePointSize) {
    ArcState* state = fresh();
    const U8 text[] = {'a', 0xF0, 0x90, 0x90, 0x80, 'b'};
    TextDocId id = text_system_open(state, text, 6, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_bytes(state, id), 6u);
    EXPECT_EQ(text_system_units(state, id), 4u);
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* root = text_doc_root_ptr(&state->text.root_table, docs[id.v].root);
    EXPECT_EQ(root->size, 6u);
    EXPECT_EQ(root->code_point_size, 4u);
    TextNodeHdl tree = text_system_tree(state, id);
    LineVecId vec{};
    vec.v = tree.v;
    LineLink link{};
    ASSERT_TRUE(line_vec_line_at(&state->text, vec, 0, &link, nullptr));
    EXPECT_EQ(line_link_size(link), 6u);
    EXPECT_EQ(line_link_code_point_size(link), 4u);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, OpenStoresTreeHandleOnRoot) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"ab\n", 3, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    TextNodeHdl tree = text_system_tree(state, id);
    EXPECT_FALSE(text_node_hdl_is_none(tree));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* root = text_doc_root_ptr(&state->text.root_table, docs[id.v].root);
    EXPECT_EQ(root->tree, tree.v);
    EXPECT_EQ(root->tree_gen, tree.gen);
    EXPECT_EQ(text_system_line_count(state, id), 2u);
    EXPECT_EQ(text_system_lsp_version(state, id), 0u);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, EmptyOpenIsOneEmptyLine) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"", 0, 0);
    EXPECT_EQ(text_system_line_count(state, id), 1u);
    EXPECT_EQ(text_system_units(state, id), 0u);
    EXPECT_TRUE(text_node_hdl_is_none(text_system_tree(state, id)));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* root = text_doc_root_ptr(&state->text.root_table, docs[id.v].root);
    EXPECT_EQ(root->tree, 0u);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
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
    TextDocId id = text_system_open(state, (const U8*)text, 1006, 1);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_line_count(state, id), 4u);
    TextNodeHdl tree = text_system_tree(state, id);
    U8* raw = segment_record_body(&state->text, tree.v);
    const LineLink* links = segment_line_vec_leaf_links_c(raw);
    EXPECT_EQ(line_link_rope(links[1]).v, 0u);
    LineRopeId line_rope = line_link_rope(links[2]);
    EXPECT_NE(line_rope.v, 0u);
    EXPECT_EQ(segment_record_kind(segment_record_body(&state->text, line_rope.v)), SegmentRecordSealedLine);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, CrlfJoinInsertLf) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"a\rb", 3, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_line_count(state, id), 2u);
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{1, 0, 1, 0}, (const U8*)"\n", 1, 1));
    expect_text(state, id, "a\r\nb");
    EXPECT_EQ(text_system_line_count(state, id), 2u);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, CrlfJoinInsertCr) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"a\nb", 3, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 1, 0, 1}, (const U8*)"\r", 1, 1));
    expect_text(state, id, "a\r\nb");
    EXPECT_EQ(text_system_line_count(state, id), 2u);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, CrlfJoinDeleteMiddle) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"a\rX\nb", 5, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_line_count(state, id), 3u);
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{1, 0, 1, 1}, (const U8*)"", 0, 1));
    expect_text(state, id, "a\r\nb");
    EXPECT_EQ(text_system_line_count(state, id), 2u);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, CrlfJoinInsertLfAfterEmptyCrLine) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"\rb", 2, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{1, 0, 1, 0}, (const U8*)"\n", 1, 1));
    expect_text(state, id, "\r\nb");
    EXPECT_EQ(text_system_line_count(state, id), 2u);
    arc_state_destroy(state);
}

TEST(Document, InsertAfterCrLineKeepsSeparateBreaks) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"a\rb", 3, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{1, 1, 1, 1}, (const U8*)"\n", 1, 1));
    expect_text(state, id, "a\rb\n");
    EXPECT_EQ(text_system_line_count(state, id), 3u);
    arc_state_destroy(state);
}

TEST(Document, DeleteLastLineContentKeepsBreak) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"ab\ncd", 5, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{1, 0, 1, 2}, (const U8*)"", 0, 1));
    expect_text(state, id, "ab\n");
    EXPECT_EQ(text_system_line_count(state, id), 2u);
    arc_state_destroy(state);
}

TEST(Document, SameLineInsertKeepsUnchangedSlice) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"abcdefghijklmnopqrstuvwxyz012345", 32, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 16, 0, 16}, (const U8*)"ZZ", 2, 1));
    TextNodeHdl tree = text_system_tree(state, id);
    LineVecId vec{};
    vec.v = tree.v;
    LineLink before{};
    ASSERT_TRUE(line_vec_line_at(&state->text, vec, 0, &before, nullptr));
    SliceLink old_slices[8];
    U32 old_n = line_rope_collect(&state->text, line_link_rope(before), old_slices, 8);
    ASSERT_GE(old_n, 2u);
    SliceLink kept = old_slices[old_n - 1u];
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 2, 0, 2}, (const U8*)"XY", 2, 2));
    expect_text(state, id, "abXYcdefghijklmnopZZqrstuvwxyz012345");
    tree = text_system_tree(state, id);
    vec.v = tree.v;
    LineLink after{};
    ASSERT_TRUE(line_vec_line_at(&state->text, vec, 0, &after, nullptr));
    SliceLink new_slices[8];
    U32 new_n = line_rope_collect(&state->text, line_link_rope(after), new_slices, 8);
    ASSERT_GE(new_n, 2u);
    SliceLink last = new_slices[new_n - 1u];
    EXPECT_EQ(last.rec.v, kept.rec.v);
    EXPECT_EQ(last.rec.gen, kept.rec.gen);
    EXPECT_EQ(last.off, kept.off);
    EXPECT_EQ(last.size, kept.size);
    EXPECT_EQ(last.code_point_size, kept.code_point_size);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, SameLineEditKeepsUnchangedSlice) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"abcdefghijklmnopqrstuvwxyz012345", 32, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 16, 0, 16}, (const U8*)"ZZ", 2, 1));
    TextNodeHdl tree = text_system_tree(state, id);
    LineVecId vec{};
    vec.v = tree.v;
    LineLink before{};
    ASSERT_TRUE(line_vec_line_at(&state->text, vec, 0, &before, nullptr));
    SliceLink old_slices[8];
    U32 old_n = line_rope_collect(&state->text, line_link_rope(before), old_slices, 8);
    ASSERT_GE(old_n, 2u);
    SliceLink kept = old_slices[old_n - 1u];
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 2, 0, 4}, (const U8*)"XY", 2, 2));
    expect_text(state, id, "abXYefghijklmnopZZqrstuvwxyz012345");
    tree = text_system_tree(state, id);
    vec.v = tree.v;
    LineLink after{};
    ASSERT_TRUE(line_vec_line_at(&state->text, vec, 0, &after, nullptr));
    SliceLink new_slices[8];
    U32 new_n = line_rope_collect(&state->text, line_link_rope(after), new_slices, 8);
    ASSERT_GE(new_n, 2u);
    SliceLink last = new_slices[new_n - 1u];
    EXPECT_EQ(last.rec.v, kept.rec.v);
    EXPECT_EQ(last.rec.gen, kept.rec.gen);
    EXPECT_EQ(last.off, kept.off);
    EXPECT_EQ(last.size, kept.size);
    EXPECT_EQ(last.code_point_size, kept.code_point_size);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, RangeChangeInsertsAndDeletes) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"abcd\nef", 7, 0);
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 2, 0, 2}, (const U8*)"XY", 2, 1));
    expect_text(state, id, "abXYcd\nef");
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 2, 0, 4}, (const U8*)"", 0, 2));
    expect_text(state, id, "abcd\nef");
    EXPECT_EQ(text_system_lsp_version(state, id), 2u);
    arc_state_destroy(state);
}

TEST(Document, QueriesMatchFourLineFile) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"ABCDE\nFGHIJ\nKLMNO\n", 18, 0);
    EXPECT_EQ(text_system_line_count(state, id), 4u);
    EXPECT_EQ(text_system_offset_at(state, id, TextPos{3, 0}), 18);
    TextPos p = text_system_position_at(state, id, 18);
    EXPECT_EQ(p.line, 3);
    EXPECT_EQ(p.character, 0);
    U8 eol[2];
    EXPECT_EQ(text_system_eol(state, id, 0, eol, 2), 1u);
    EXPECT_EQ(eol[0], (U8)'\n');
    arc_state_destroy(state);
}

TEST(Document, CommitMarksCurrentRoot) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"a", 1, 3);
    EXPECT_TRUE(text_system_commit(state, id));
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    TextDocRoot* root = text_doc_root_ptr(&state->text.root_table, docs[id.v].root);
    EXPECT_EQ(root->committed, 1u);
    arc_state_destroy(state);
}

TEST(Document, ThreeChunkLineUsesLeaf3) {
    ArcState* state = fresh();
    char text[48];
    memset(text, 'n', 48);
    TextDocId id = text_system_open(state, (const U8*)text, 48, 0);
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 16, 0, 16}, (const U8*)"ZZ", 2, 1));
    TextNodeHdl tree = text_system_tree(state, id);
    U8* raw = segment_record_body(&state->text, tree.v);
    const LineLink* links = segment_line_vec_leaf_links_c(raw);
    LineRopeId rope = line_link_rope(links[0]);
    EXPECT_EQ(segment_record_kind(segment_record_body(&state->text, rope.v)), SegmentRecordLineRopeLeaf3);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, FourChunkLineUsesInternalRope) {
    ArcState* state = fresh();
    char text[64];
    memset(text, 'n', 64);
    TextDocId id = text_system_open(state, (const U8*)text, 64, 0);
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 16, 0, 16}, (const U8*)"ZZ", 2, 1));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 34, 0, 34}, (const U8*)"YY", 2, 2));
    TextNodeHdl tree = text_system_tree(state, id);
    U8* raw = segment_record_body(&state->text, tree.v);
    const LineLink* links = segment_line_vec_leaf_links_c(raw);
    LineRopeId rope = line_link_rope(links[0]);
    SegmentRecord kind = segment_record_kind(segment_record_body(&state->text, rope.v));
    EXPECT_TRUE(kind == SegmentRecordLineRopeInner2 || kind == SegmentRecordLineRopeInner3);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    U8 out[68];
    EXPECT_EQ(text_system_get_text(state, id, out, 68), 68u);
    arc_state_destroy(state);
}

TEST(Document, CloseDropsDocument) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"a", 1, 0);
    EXPECT_TRUE(text_system_close(state, id));
    EXPECT_FALSE(text_system_has(state, id));
    arc_state_destroy(state);
}

TEST(Messages, DidOpenCreatesDocument) {
    ArcState* state = fresh();
    DidOpenTextDocumentParams open{};
    open.text_document.version = 0;
    open.text_document.text = (const U8*)"hi";
    open.text_document.bytes = 2;
    TextDocId id = text_system_did_open(state, open);
    ASSERT_FALSE(text_doc_is_none(id));
    expect_text(state, id, "hi");
    arc_state_destroy(state);
}

TEST(Messages, EmptyDidChangeSetsVersion) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"keep", 4, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    DidChangeTextDocumentParams did{};
    did.text_document.id = id;
    did.text_document.version = 4;
    did.change_count = 0;
    EXPECT_TRUE(text_system_did_change(state, did));
    EXPECT_EQ(text_system_lsp_version(state, id), 4u);
    expect_text(state, id, "keep");
    arc_state_destroy(state);
}

TEST(Document, DeleteSoleLineContentLeavesEmptyDocument) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"hello", 5, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 0, 0, 5}, (const U8*)"", 0, 1));
    expect_text(state, id, "");
    EXPECT_EQ(text_system_line_count(state, id), 1u);
    EXPECT_EQ(text_system_bytes(state, id), 0u);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80));
    arc_state_destroy(state);
}

TEST(Document, LineRangeNegativeLineIsEmptyRange) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"ab\ncd", 5, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    TextRange r = text_system_line_range(state, id, -1);
    EXPECT_EQ(r.start_line, 0);
    EXPECT_EQ(r.start_char, 0);
    EXPECT_EQ(r.end_line, 0);
    EXPECT_EQ(r.end_char, 0);
    arc_state_destroy(state);
}

TEST(Messages, DidChangeAppliesFullReplacement) {
    ArcState* state = fresh();
    DidOpenTextDocumentParams open{};
    open.text_document.text = (const U8*)"hi";
    open.text_document.bytes = 2;
    TextDocId id = text_system_did_open(state, open);
    TextDocumentContentChangeEvent change{};
    change.text = (const U8*)"yo";
    change.bytes = 2;
    DidChangeTextDocumentParams did{};
    did.text_document.id = id;
    did.text_document.version = 1;
    did.changes = &change;
    did.change_count = 1;
    EXPECT_TRUE(text_system_did_change(state, did));
    expect_text(state, id, "yo");
    arc_state_destroy(state);
}

TEST(Messages, WillSaveAcceptsOpenDocument) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"hi", 2, 0);
    WillSaveTextDocumentParams will{};
    will.text_document.id = id;
    will.reason = TextDocumentSaveManual;
    EXPECT_TRUE(text_system_will_save(state, will));
    arc_state_destroy(state);
}

TEST(Messages, WillSaveWaitUntilReturnsNoEdits) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"hi", 2, 0);
    WillSaveTextDocumentParams will{};
    will.text_document.id = id;
    TextEdit edits[1];
    EXPECT_EQ(text_system_will_save_wait_until(state, will, edits, 1), 0u);
    arc_state_destroy(state);
}

TEST(Messages, DidSaveKeepsContentWhenTextIsPresent) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"keep", 4, 0);
    DidSaveTextDocumentParams save{};
    save.text_document.id = id;
    save.has_text = 1;
    save.text = (const U8*)"replace";
    save.bytes = 7;
    EXPECT_TRUE(text_system_did_save(state, save));
    expect_text(state, id, "keep");
    arc_state_destroy(state);
}

TEST(Messages, DidCloseDropsDocument) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"hi", 2, 0);
    DidCloseTextDocumentParams close{};
    close.text_document.id = id;
    EXPECT_TRUE(text_system_did_close(state, close));
    EXPECT_FALSE(text_system_has(state, id));
    arc_state_destroy(state);
}

TEST(Messages, SyncKindIsIncremental) {
    ArcState* state = fresh();
    EXPECT_EQ(text_system_sync_kind(state), TextDocumentSyncIncremental);
    arc_state_destroy(state);
}

TEST(Document, NullAndMissingIdsAreRejected) {
    EXPECT_TRUE(text_doc_is_none(text_system_open(nullptr, (const U8*)"a", 1, 0)));
    EXPECT_FALSE(text_system_close(nullptr, text_doc_none()));
    EXPECT_FALSE(text_system_change_full(nullptr, text_doc_none(), (const U8*)"a", 1, 1));
    EXPECT_FALSE(text_system_commit(nullptr, text_doc_none()));
    EXPECT_FALSE(text_system_has(nullptr, text_doc_none()));
    EXPECT_EQ(text_system_line_count(nullptr, text_doc_none()), 0u);
    EXPECT_EQ(text_system_get_text(nullptr, text_doc_none(), nullptr, 0), 0u);
    EXPECT_EQ(text_system_lsp_version(nullptr, text_doc_none()), 0u);
}

TEST(Document, CrAndCrLfQueries) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"a\r\nb\rc", 6, 0);
    EXPECT_EQ(text_system_line_count(state, id), 3u);
    U8 eol[2];
    EXPECT_EQ(text_system_eol(state, id, 0, eol, 2), 2u);
    EXPECT_EQ(eol[0], (U8)'\r');
    EXPECT_EQ(eol[1], (U8)'\n');
    EXPECT_EQ(text_system_eol(state, id, 1, eol, 2), 1u);
    EXPECT_EQ(eol[0], (U8)'\r');
    TextRange r = text_system_line_range(state, id, 0);
    EXPECT_EQ(r.end_char, 1);
    U8 buf[8];
    EXPECT_EQ(text_system_get_range(state, id, TextRange{0, 0, 1, 1}, buf, 8), 4u);
    arc_state_destroy(state);
}

TEST(Document, MaxLinesIsZeroWhenStateIsNull) {
    EXPECT_EQ(text_system_max_lines(nullptr), 0u);
}

TEST(Document, OpenAcceptsMoreThanFourLines) {
    ArcState* state = fresh();
    EXPECT_EQ(text_system_max_lines(state), 0xffffffffu);
    TextDocId id = text_system_open(state, (const U8*)"a\nb\nc\nd\ne", 9, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_line_count(state, id), 5u);
    expect_text(state, id, "a\nb\nc\nd\ne");
    arc_state_destroy(state);
}

TEST(Document, OpenAcceptsSeventeenLines) {
    ArcState* state = fresh();
    char text[64];
    U32 n = 0;
    for (U32 i = 0; i < 16u; i++) {
        text[n++] = (char)('a' + (i % 26u));
        text[n++] = '\n';
    }
    text[n] = 0;
    TextDocId id = text_system_open(state, (const U8*)text, n, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_line_count(state, id), 17u);
    expect_text(state, id, text);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, OpenBuildsInnerFromTwoFullLeaves) {
    ArcState* state = fresh();
    char text[80];
    U32 n = 0;
    for (U32 i = 0; i < 31u; i++) {
        text[n++] = (char)('a' + (i % 26u));
        text[n++] = '\n';
    }
    TextDocId id = text_system_open(state, (const U8*)text, n, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_line_count(state, id), 32u);
    TextNodeHdl tree = text_system_tree(state, id);
    U8* raw = segment_record_body(&state->text, tree.v);
    ASSERT_NE(raw, nullptr);
    SegmentRecord kind = segment_record_kind(raw);
    EXPECT_TRUE(kind >= SegmentRecordLineVecInner2 && kind <= SegmentRecordLineVecInner16);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, OpenAcceptsTwentyThousandLines) {
    ArcState* state = fresh();
    U8 text[40000];
    U32 n = 0;
    for (U32 i = 0; i < 20000u; i++) {
        text[n++] = (U8)'x';
        text[n++] = (U8)'\n';
    }
    TextDocId id = text_system_open(state, text, n, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_line_count(state, id), 20001u);
    EXPECT_EQ(text_system_bytes(state, id), n);
    EXPECT_EQ(text_system_offset_at(state, id, TextPos{19999, 0}), 39998);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, OpenAcceptsHundredThousandByteLine) {
    ArcState* state = fresh();
    U8 text[100000];
    for (U32 i = 0; i < 100000u; i++) text[i] = (U8)'a';
    TextDocId id = text_system_open(state, text, 100000, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_line_count(state, id), 1u);
    EXPECT_EQ(text_system_bytes(state, id), 100000u);
    EXPECT_EQ(text_system_units(state, id), 100000u);
    U8 got[100000];
    EXPECT_EQ(text_system_get_text(state, id, got, 100000), 100000u);
    EXPECT_EQ(memcmp(got, text, 100000), 0);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, EditInsideHundredThousandByteLine) {
    ArcState* state = fresh();
    U8 text[100000];
    for (U32 i = 0; i < 100000u; i++) text[i] = (U8)'a';
    TextDocId id = text_system_open(state, text, 100000, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 50000, 0, 50002}, (const U8*)"XY", 2, 1));
    EXPECT_EQ(text_system_bytes(state, id), 100000u);
    U8 mid[4];
    EXPECT_EQ(text_system_get_range(state, id, TextRange{0, 49999, 0, 50003}, mid, 4), 4u);
    EXPECT_EQ(mid[0], (U8)'a');
    EXPECT_EQ(mid[1], (U8)'X');
    EXPECT_EQ(mid[2], (U8)'Y');
    EXPECT_EQ(mid[3], (U8)'a');
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, OpenBuildsSecondInnerLevel) {
    ArcState* state = fresh();
    char text[600];
    U32 n = 0;
    for (U32 i = 0; i < 256u; i++) {
        text[n++] = 'x';
        text[n++] = '\n';
    }
    TextDocId id = text_system_open(state, (const U8*)text, n, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_line_count(state, id), 257u);
    EXPECT_EQ(text_system_offset_at(state, id, TextPos{256, 0}), 512);
    TextNodeHdl tree = text_system_tree(state, id);
    U8* raw = segment_record_body(&state->text, tree.v);
    ASSERT_NE(raw, nullptr);
    SegmentRecord kind = segment_record_kind(raw);
    EXPECT_TRUE(kind >= SegmentRecordLineVecInner2 && kind <= SegmentRecordLineVecInner16);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, QueriesWalkEightLineLeaf) {
    ArcState* state = fresh();
    char text[32];
    U32 n = 0;
    for (U32 i = 0; i < 7u; i++) {
        text[n++] = 'x';
        text[n++] = '\n';
    }
    TextDocId id = text_system_open(state, (const U8*)text, n, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_line_count(state, id), 8u);
    EXPECT_EQ(text_system_offset_at(state, id, TextPos{7, 0}), 14);
    TextPos p = text_system_position_at(state, id, 14);
    EXPECT_EQ(p.line, 7);
    EXPECT_EQ(p.character, 0);
    TextRange r = text_system_line_range(state, id, 6);
    EXPECT_EQ(r.end_char, 1);
    U8 eol[2];
    EXPECT_EQ(text_system_eol(state, id, 6, eol, 2), 1u);
    EXPECT_EQ(eol[0], (U8)'\n');
    TextNodeHdl tree = text_system_tree(state, id);
    U8* raw = segment_record_body(&state->text, tree.v);
    ASSERT_NE(raw, nullptr);
    SegmentRecord kind = segment_record_kind(raw);
    EXPECT_TRUE(kind >= SegmentRecordLineVecLeaf2 && kind <= SegmentRecordLineVecLeaf16);
    arc_state_destroy(state);
}

TEST(Document, ChangeRangeEditsAcrossEightLines) {
    ArcState* state = fresh();
    char text[32];
    U32 n = 0;
    for (U32 i = 0; i < 7u; i++) {
        text[n++] = 'a';
        text[n++] = '\n';
    }
    TextDocId id = text_system_open(state, (const U8*)text, n, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{3, 0, 4, 1}, (const U8*)"Z\n", 2, 1));
    EXPECT_EQ(text_system_line_count(state, id), 8u);
    U8 buf[8];
    EXPECT_EQ(text_system_get_range(state, id, TextRange{3, 0, 3, 1}, buf, 8), 1u);
    EXPECT_EQ(buf[0], (U8)'Z');
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, EmptyInsertGrowsToHalfLineVecLeaf) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"", 0, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_line_count(state, id), 1u);
    EXPECT_TRUE(text_node_hdl_is_none(text_system_tree(state, id)));
    for (U32 i = 0; i < 7u; i++) {
        char piece[4];
        piece[0] = (char)('a' + i);
        piece[1] = '\n';
        piece[2] = 0;
        U32 line = text_system_line_count(state, id) - 1u;
        ASSERT_TRUE(text_system_change_range(state, id, TextRange{line, 0, line, 0}, (const U8*)piece, 2, i + 1u));
        EXPECT_EQ(text_system_line_count(state, id), i + 2u);
        TextNodeHdl tree = text_system_tree(state, id);
        ASSERT_FALSE(text_node_hdl_is_none(tree));
        U8* raw = segment_record_body(&state->text, tree.v);
        ASSERT_NE(raw, nullptr);
        SegmentRecord kind = segment_record_kind(raw);
        EXPECT_TRUE(kind >= SegmentRecordLineVecLeaf2 && kind <= SegmentRecordLineVecLeaf16);
        char err[80];
        EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
        const LineLink* links = segment_line_vec_leaf_links_c(raw);
        U32 lines = segment_node_count(raw);
        for (U32 li = 0; li < lines; li++) {
            EXPECT_TRUE(line_link_check(&state->text, links[li], err, 80)) << err;
            LineRopeId rope = line_link_rope(links[li]);
            EXPECT_TRUE(line_rope_check(&state->text, rope, err, 80)) << err;
        }
    }
    EXPECT_EQ(text_system_line_count(state, id), 8u);
    expect_text(state, id, "a\nb\nc\nd\ne\nf\ng\n");
    TextNodeHdl tree = text_system_tree(state, id);
    U8* raw = segment_record_body(&state->text, tree.v);
    EXPECT_EQ(segment_record_kind(raw), SegmentRecordLineVecLeaf8);
    arc_state_destroy(state);
}

TEST(Document, ChangeRangeGrowsPastSixteenLines) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"a\nb\nc\nd\ne\nf\ng\nh\ni\nj\nk\nl\nm\nn\no\np", 31, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_line_count(state, id), 16u);
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{15, 1, 15, 1}, (const U8*)"\nq", 2, 1));
    expect_text(state, id, "a\nb\nc\nd\ne\nf\ng\nh\ni\nj\nk\nl\nm\nn\no\np\nq");
    EXPECT_EQ(text_system_line_count(state, id), 17u);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, ChangeRangeInsertsFifthLine) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"a\nb\nc\nd", 7, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_TRUE(text_system_change_full(state, id, (const U8*)"a\nb\nc\nd\ne", 9, 1));
    expect_text(state, id, "a\nb\nc\nd\ne");
    EXPECT_EQ(text_system_line_count(state, id), 5u);
    EXPECT_TRUE(text_system_change_range(state, id, TextRange{4, 1, 4, 1}, (const U8*)"\nx", 2, 2));
    expect_text(state, id, "a\nb\nc\nd\ne\nx");
    EXPECT_EQ(text_system_line_count(state, id), 6u);
    arc_state_destroy(state);
}

TEST(Document, ArcStateEmbedsTextDocumentSystem) {
    ArcState* state = fresh();
    EXPECT_NE(state->text.segs, nullptr);
    EXPECT_NE(state->text.hdls, nullptr);
    EXPECT_GT(state->text.table.slots, 0u);
    EXPECT_GT(state->text.doc_table.slots, 0u);
    EXPECT_GT(state->text.root_table.slots, 0u);
    TextDocId id = text_system_open(state, (const U8*)"ab\ncd", 5, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_FALSE(text_rec_is_none(text_system_record(state, id)));
    EXPECT_EQ(text_doc_versions(state, id), 1u);
    arc_state_destroy(state);
}

TEST(Document, UnchangedLineKeepsLinkAcrossVersions) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"ab\ncd", 5, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    TextNodeHdl first = text_system_tree(state, id);
    U8* raw = segment_record_body(&state->text, first.v);
    ASSERT_NE(raw, nullptr);
    const LineLink* links = segment_line_vec_leaf_links_c(raw);
    U32 kept = line_link_rope(links[0]).v;
    U32 changed = line_link_rope(links[1]).v;
    ASSERT_TRUE(text_system_change_full(state, id, (const U8*)"ab\nxy", 5, 1));
    TextNodeHdl second = text_system_tree(state, id);
    EXPECT_NE(first.v, second.v);
    U8* next = segment_record_body(&state->text, second.v);
    ASSERT_NE(next, nullptr);
    const LineLink* now = segment_line_vec_leaf_links_c(next);
    EXPECT_EQ(line_link_rope(now[0]).v, kept);
    EXPECT_NE(line_link_rope(now[1]).v, changed);
    expect_text(state, id, "ab\nxy");
    EXPECT_EQ(text_doc_versions(state, id), 2u);
    arc_state_destroy(state);
}

TEST(Messages, RangeDidChangeUsesUtf16Range) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"abcd", 4, 0);
    TextDocumentContentChangeEvent change{};
    change.has_range = 1;
    change.range = TextRange{0, 1, 0, 3};
    change.text = (const U8*)"Z";
    change.bytes = 1;
    DidChangeTextDocumentParams did{};
    did.text_document.id = id;
    did.text_document.version = 2;
    did.changes = &change;
    did.change_count = 1;
    EXPECT_TRUE(text_system_did_change(state, did));
    expect_text(state, id, "aZd");
    arc_state_destroy(state);
}

TEST(Messages, IncrementalInsertOnSecondLine) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"ab\ncd", 5, 0);
    TextDocumentContentChangeEvent change{};
    change.has_range = 1;
    change.range = TextRange{1, 1, 1, 1};
    change.text = (const U8*)"X";
    change.bytes = 1;
    DidChangeTextDocumentParams did{};
    did.text_document.id = id;
    did.text_document.version = 1;
    did.changes = &change;
    did.change_count = 1;
    EXPECT_TRUE(text_system_did_change(state, did));
    expect_text(state, id, "ab\ncXd");
    arc_state_destroy(state);
}

TEST(Messages, IncrementalDeleteJoinsLines) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"a\nb\nc\nd", 7, 0);
    TextDocumentContentChangeEvent change{};
    change.has_range = 1;
    change.range = TextRange{1, 0, 2, 0};
    change.text = (const U8*)"";
    change.bytes = 0;
    DidChangeTextDocumentParams did{};
    did.text_document.id = id;
    did.text_document.version = 1;
    did.changes = &change;
    did.change_count = 1;
    EXPECT_TRUE(text_system_did_change(state, did));
    expect_text(state, id, "a\nc\nd");
    EXPECT_EQ(text_system_line_count(state, id), 3u);
    arc_state_destroy(state);
}

TEST(Messages, IncrementalChangeInsertsFifthLine) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"a\nb\nc\nd", 7, 0);
    TextDocumentContentChangeEvent change{};
    change.has_range = 1;
    change.range = TextRange{3, 1, 3, 1};
    change.text = (const U8*)"\ne";
    change.bytes = 2;
    DidChangeTextDocumentParams did{};
    did.text_document.id = id;
    did.text_document.version = 1;
    did.changes = &change;
    did.change_count = 1;
    EXPECT_TRUE(text_system_did_change(state, did));
    expect_text(state, id, "a\nb\nc\nd\ne");
    EXPECT_EQ(text_system_line_count(state, id), 5u);
    arc_state_destroy(state);
}

TEST(Messages, BatchedIncrementalChangesApplyInOrder) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"abcd", 4, 0);
    TextDocumentContentChangeEvent changes[2]{};
    changes[0].has_range = 1;
    changes[0].range = TextRange{0, 1, 0, 2};
    changes[0].text = (const U8*)"X";
    changes[0].bytes = 1;
    changes[1].has_range = 1;
    changes[1].range = TextRange{0, 2, 0, 3};
    changes[1].text = (const U8*)"Y";
    changes[1].bytes = 1;
    DidChangeTextDocumentParams did{};
    did.text_document.id = id;
    did.text_document.version = 1;
    did.changes = changes;
    did.change_count = 2;
    EXPECT_TRUE(text_system_did_change(state, did));
    expect_text(state, id, "aXYd");
    arc_state_destroy(state);
}

TEST(Document, CombinedCheckPassesAfterOpenAndRangeEdit) {
    ArcState* state = fresh();
    char err[80];
    EXPECT_TRUE(text_system_check_invariants(state, err, 80)) << err;
    TextDocId id = text_system_open(state, (const U8*)"ab\ncd", 5, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_TRUE(text_system_check_invariants(state, err, 80)) << err;
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 1, 0, 1}, (const U8*)"X", 1, 1));
    EXPECT_TRUE(text_system_check_invariants(state, err, 80)) << err;
    expect_text(state, id, "aXb\ncd");
    arc_state_destroy(state);
}

TEST(Document, CombinedCheckRejectsNullState) {
    char err[80];
    EXPECT_FALSE(text_system_check_invariants(nullptr, err, 80));
}

TEST(Document, CombinedCheckCoversRopePools) {
    ArcState* state = fresh();
    char err[80];
    EXPECT_TRUE(text_rope_table_check_invariants(state, err, 80)) << err;
    EXPECT_TRUE(text_rope_ver_table_check_invariants(state, err, 80)) << err;
    EXPECT_TRUE(text_system_check_invariants(state, err, 80)) << err;
    TextDocId id = text_system_open(state, (const U8*)"ab\ncd", 5, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_TRUE(text_system_check_invariants(state, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, RopeTableCheckRejectsReservedSlot) {
    ArcState* state = fresh();
    TextRopeRec* rec = (TextRopeRec*)state->text.ropes.ptr;
    rec[0].gen = 1;
    char err[80];
    EXPECT_FALSE(text_rope_table_check_invariants(state, err, 80));
    EXPECT_STREQ(err, "rope reserved");
    rec[0].gen = 0;
    EXPECT_TRUE(text_system_check_invariants(state, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, CombinedCheckRejectsBrokenRopeReserved) {
    ArcState* state = fresh();
    TextRopeRec* rec = (TextRopeRec*)state->text.ropes.ptr;
    rec[0].gen = 1;
    char err[80];
    EXPECT_FALSE(text_system_check_invariants(state, err, 80));
    EXPECT_STREQ(err, "rope reserved");
    rec[0].gen = 0;
    EXPECT_TRUE(text_system_check_invariants(state, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, RopeVerTableCheckRejectsReservedSlot) {
    ArcState* state = fresh();
    TextRopeVer* rec = (TextRopeVer*)state->text.rope_vers.ptr;
    rec[0].gen = 1;
    char err[80];
    EXPECT_FALSE(text_rope_ver_table_check_invariants(state, err, 80));
    EXPECT_STREQ(err, "rope ver reserved");
    rec[0].gen = 0;
    EXPECT_TRUE(text_system_check_invariants(state, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, CombinedCheckRejectsBrokenRopeVerReserved) {
    ArcState* state = fresh();
    TextRopeVer* rec = (TextRopeVer*)state->text.rope_vers.ptr;
    rec[0].gen = 1;
    char err[80];
    EXPECT_FALSE(text_system_check_invariants(state, err, 80));
    EXPECT_STREQ(err, "rope ver reserved");
    rec[0].gen = 0;
    EXPECT_TRUE(text_system_check_invariants(state, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, RopeTableCheckRejectsNullState) {
    char err[80];
    EXPECT_FALSE(text_rope_table_check_invariants(nullptr, err, 80));
    EXPECT_STREQ(err, "null");
}

TEST(Document, RopeVerTableCheckRejectsNullState) {
    char err[80];
    EXPECT_FALSE(text_rope_ver_table_check_invariants(nullptr, err, 80));
    EXPECT_STREQ(err, "null");
}

TEST(Document, CombinedCheckRejectsBrokenLineUnits) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"ab\n", 3, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    TextNodeHdl tree = text_system_tree(state, id);
    U8* raw = segment_record_body(&state->text, tree.v);
    ASSERT_NE(raw, nullptr);
    LineLink* links = segment_line_vec_leaf_links(raw);
    U32 units = links[0].code_point_size;
    links[0].code_point_size = 99;
    char err[80];
    EXPECT_FALSE(text_system_check_invariants(state, err, 80));
    links[0].code_point_size = units;
    EXPECT_TRUE(text_system_check_invariants(state, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, DebugSlowTrapsOnBrokenLineVec) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"ab\n", 3, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    TextNodeHdl tree = text_system_tree(state, id);
    U8* raw = segment_record_body(&state->text, tree.v);
    ASSERT_NE(raw, nullptr);
    LineLink* links = segment_line_vec_leaf_links(raw);
    links[0].code_point_size = 99;
    EXPECT_DEATH(text_system_line_count(state, id), "TEXTDOC_DEBUG_SLOW");
}

TEST(TextSystem, InitRejectsNullState) {
    EXPECT_FALSE(text_system_init(nullptr));
}

TEST(TextSystem, InitRejectsAlreadyReadyState) {
    ArcState* state = fresh();
    EXPECT_FALSE(text_system_init(state));
    arc_state_destroy(state);
}

TEST(TextSystem, FiniThenInitAllowsOpen) {
    ArcState* state = fresh();
    text_system_fini(state);
    ASSERT_TRUE(text_system_init(state));
    TextDocId id = text_system_open(state, (const U8*)"ab\ncd", 5, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    expect_text(state, id, "ab\ncd");
    EXPECT_EQ(text_system_line_count(state, id), 2u);
    arc_state_destroy(state);
}

TEST(TextSystem, OpenRejectsStateAfterFini) {
    ArcState* state = fresh();
    text_system_fini(state);
    EXPECT_TRUE(text_doc_is_none(text_system_open(state, (const U8*)"a", 1, 0)));
    ASSERT_TRUE(text_system_init(state));
    arc_state_destroy(state);
}

TEST(Document, CloseFreesOpenTextRecord) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"hello", 5, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    TextRecId rec = text_system_record(state, id);
    ASSERT_FALSE(text_rec_is_none(rec));
    EXPECT_EQ(text_rec_refcount(state, rec), 1u);
    EXPECT_TRUE(text_system_close(state, id));
    EXPECT_EQ(text_rec_refcount(state, rec), 0u);
    arc_state_destroy(state);
}

TEST(Document, DropOldVersionsKeepsCurrentTreeRecords) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"abcd", 4, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    TextRecId first = text_system_record(state, id);
    ASSERT_TRUE(text_system_change_full(state, id, (const U8*)"wxyz", 4, 1));
    TextRecId second = text_system_record(state, id);
    ASSERT_FALSE(text_rec_is_none(first));
    ASSERT_FALSE(text_rec_is_none(second));
    EXPECT_NE(first.v, second.v);
    EXPECT_EQ(text_rec_refcount(state, first), 1u);
    EXPECT_EQ(text_rec_refcount(state, second), 1u);
    EXPECT_TRUE(text_system_drop_old_versions(state, id));
    EXPECT_EQ(text_rec_refcount(state, first), 0u);
    EXPECT_EQ(text_rec_refcount(state, second), 1u);
    expect_text(state, id, "wxyz");
    arc_state_destroy(state);
}

TEST(Document, SharedRecordStaysLiveUntilLastVersionDrops) {
    ArcState* state = fresh();
    TextDocId id = text_system_open(state, (const U8*)"ab\ncd", 5, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    TextRecId open_rec = text_system_record(state, id);
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 0, 0, 1}, (const U8*)"Z", 1, 1));
    EXPECT_EQ(text_rec_refcount(state, open_rec), 2u);
    EXPECT_TRUE(text_system_drop_old_versions(state, id));
    EXPECT_EQ(text_rec_refcount(state, open_rec), 1u);
    expect_text(state, id, "Zb\ncd");
    arc_state_destroy(state);
}

TEST(Document, AllocFreeCompactUseByteSizeWhenUnitsDiffer) {
    ArcState* state = fresh();
    const U8 text[] = {'a', 0xF0, 0x90, 0x90, 0x80, 'b'};
    TextDocId id = text_system_open(state, text, 6, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_bytes(state, id), 6u);
    EXPECT_EQ(text_system_units(state, id), 4u);
    TextRecId extra = text_rec_alloc(state, 6);
    ASSERT_FALSE(text_rec_is_none(extra));
    EXPECT_EQ(text_rec_size(state, extra), 6u);
    ASSERT_EQ(text_rec_write(state, extra, 0, text, 6), 6u);
    EXPECT_EQ(text_rec_code_point_size(state, extra), 4u);
    ASSERT_TRUE(text_rec_free(state, extra));
    EXPECT_EQ(text_rec_size(state, extra), 6u);
    EXPECT_EQ(text_rec_refcount(state, extra), 0u);
    ASSERT_TRUE(text_rec_compact(state));
    EXPECT_EQ(text_system_bytes(state, id), 6u);
    EXPECT_EQ(text_system_units(state, id), 4u);
    char err[80];
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
    arc_state_destroy(state);
}

TEST(Document, CompactAfterCloseShrinksStorePage) {
    ArcState* state = fresh();
    U8 text[5000];
    for (U32 i = 0; i < 5000u; i++) text[i] = (U8)'a';
    TextDocId id = text_system_open(state, text, 5000, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_GT(textdoc_doc_store_size(state), 4096u);
    EXPECT_TRUE(text_system_close(state, id));
    EXPECT_TRUE(text_rec_compact(state));
    EXPECT_TRUE(textdoc_doc_store_truncate(state, 4096));
    EXPECT_EQ(textdoc_doc_store_size(state), 4096u);
    arc_state_destroy(state);
}

static TextDocId open_twenty_thousand_lines(ArcState* state) {
    U8 text[40000];
    U32 n = 0;
    for (U32 i = 0; i < 20000u; i++) {
        text[n++] = (U8)'x';
        text[n++] = (U8)'\n';
    }
    return text_system_open(state, text, n, 0);
}

TEST(Document, PositionAtFirstUnitOfTwentyThousandLines) {
    ArcState* state = fresh();
    TextDocId id = open_twenty_thousand_lines(state);
    ASSERT_FALSE(text_doc_is_none(id));
    TextPos p = text_system_position_at(state, id, 0);
    EXPECT_EQ(p.line, 0);
    EXPECT_EQ(p.character, 0);
    arc_state_destroy(state);
}

TEST(Document, PositionAtMiddleUnitOfTwentyThousandLines) {
    ArcState* state = fresh();
    TextDocId id = open_twenty_thousand_lines(state);
    ASSERT_FALSE(text_doc_is_none(id));
    TextPos p = text_system_position_at(state, id, 20000);
    EXPECT_EQ(p.line, 10000);
    EXPECT_EQ(p.character, 0);
    arc_state_destroy(state);
}

TEST(Document, PositionAtLastUnitOfTwentyThousandLines) {
    ArcState* state = fresh();
    TextDocId id = open_twenty_thousand_lines(state);
    ASSERT_FALSE(text_doc_is_none(id));
    TextPos p = text_system_position_at(state, id, 39999);
    EXPECT_EQ(p.line, 19999);
    EXPECT_EQ(p.character, 1);
    arc_state_destroy(state);
}

TEST(Document, GetRangeShortSpanNearEndOfTwentyThousandLines) {
    ArcState* state = fresh();
    TextDocId id = open_twenty_thousand_lines(state);
    ASSERT_FALSE(text_doc_is_none(id));
    U8 buf[4];
    EXPECT_EQ(text_system_get_range(state, id, TextRange{19999, 0, 19999, 1}, buf, 4), 1u);
    EXPECT_EQ(buf[0], (U8)'x');
    arc_state_destroy(state);
}
