#include "textdoc/invariants.hpp"
#include "textdoc/messages.hpp"
#include "textdoc/state.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"

#include <fcntl.h>
#include <gtest/gtest.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

using namespace textdoc;

static constexpr U64 kTestArenaBytes = 10ull * 1024ull * 1024ull;

static ArcState* fresh() {
    ArcState* state = arc_state_create_cap(kTestArenaBytes);
    arc_state_prefault(state);
    return state;
}

static void open_text(ArcState* state, const char* text) {
    store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)text, strlen(text), strlen(text));
}

static void check_invariants(ArcState* state) {
    char err[160];
    err[0] = 0;
    EXPECT_TRUE(store_check_invariants(state, TextDocId{1}, err, 160)) << err;
    err[0] = 0;
    EXPECT_TRUE(store_check_tree_invariants(state, TextDocId{1}, err, 160)) << err;
}

TEST(TextDoc, EmptyContent) {
    ArcState* state = fresh();
    open_text(state, "");
    EXPECT_EQ(store_line_count(state, TextDocId{1}), 1u);
    EXPECT_EQ(store_offset_at(state, TextDocId{1}, Position{0, 0}), 0);
    Position p = store_position_at(state, TextDocId{1}, 0);
    EXPECT_EQ(p.line, 0);
    EXPECT_EQ(p.character, 0);
    EXPECT_EQ(store_form(state, TextDocId{1}), DocForm::Empty);
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, SingleLine) {
    ArcState* state = fresh();
    open_text(state, "Hello World");
    EXPECT_EQ(store_line_count(state, TextDocId{1}), 1u);
    EXPECT_EQ(store_offset_at(state, TextDocId{1}, Position{0, 5}), 5);
    Position p = store_position_at(state, TextDocId{1}, 5);
    EXPECT_EQ(p.character, 5);
    EXPECT_EQ(store_form(state, TextDocId{1}), DocForm::Page);
    arc_state_destroy(state);
}

TEST(TextDoc, MultipleLines) {
    ArcState* state = fresh();
    open_text(state, "ABCDE\nFGHIJ\nKLMNO\n");
    EXPECT_EQ(store_line_count(state, TextDocId{1}), 4u);
    EXPECT_EQ(store_offset_at(state, TextDocId{1}, Position{3, 0}), 18);
    arc_state_destroy(state);
}

TEST(TextDoc, StartsWithNewline) {
    ArcState* state = fresh();
    open_text(state, "\nABCDE");
    EXPECT_EQ(store_line_count(state, TextDocId{1}), 2u);
    Position p = store_position_at(state, TextDocId{1}, 1);
    EXPECT_EQ(p.line, 1);
    EXPECT_EQ(p.character, 0);
    arc_state_destroy(state);
}

TEST(TextDoc, NewlineCharactersCrlf) {
    ArcState* state = fresh();
    open_text(state, "ABCDE\r\nFGHIJ");
    EXPECT_EQ(store_offset_at(state, TextDocId{1}, Position{1, 0}), 7);
    arc_state_destroy(state);
}

TEST(TextDoc, NewlineCharactersCr) {
    ArcState* state = fresh();
    open_text(state, "ABCDE\rFGHIJ");
    EXPECT_EQ(store_offset_at(state, TextDocId{1}, Position{1, 0}), 6);
    arc_state_destroy(state);
}

TEST(TextDoc, GetTextRange) {
    ArcState* state = fresh();
    open_text(state, "12345\n12345\n12345");
    U8 out[16];
    U64 n = store_get_text_range(state, TextDocId{1}, Range{{0, 4}, {1, 1}}, out, 16);
    ASSERT_EQ(n, 3u);
    EXPECT_EQ(memcmp(out, "5\n1", 3), 0);
    arc_state_destroy(state);
}

TEST(TextDoc, InvalidInputsAtEndOfLine) {
    ArcState* state = fresh();
    open_text(state, "A\nB\rC\r\nD");
    EXPECT_EQ(store_offset_at(state, TextDocId{1}, Position{2, 2}), 5);
    Position p = store_position_at(state, TextDocId{1}, 6);
    EXPECT_EQ(p.line, 2);
    EXPECT_EQ(p.character, 1);
    arc_state_destroy(state);
}

TEST(TextDoc, TrailingNewlineProducesEmptyLastLine) {
    ArcState* state = fresh();
    open_text(state, "ABCDE\nFGHIJ\n");
    EXPECT_EQ(store_line_count(state, TextDocId{1}), 3u);
    Range r = store_line_range(state, TextDocId{1}, 2);
    EXPECT_EQ(r.start.line, 2);
    EXPECT_EQ(r.end.character, 0);
    arc_state_destroy(state);
}

TEST(TextDoc, GetEolCharactersMixed) {
    ArcState* state = fresh();
    open_text(state, "ABCDE\nFGHIJ\r\nKLMNO\rPQRST");
    U8 eol[2];
    EXPECT_EQ(store_eol(state, TextDocId{1}, 0, eol, 2), 1u);
    EXPECT_EQ(eol[0], '\n');
    EXPECT_EQ(store_eol(state, TextDocId{1}, 1, eol, 2), 2u);
    EXPECT_EQ(eol[0], '\r');
    EXPECT_EQ(eol[1], '\n');
    EXPECT_EQ(store_eol(state, TextDocId{1}, 2, eol, 2), 1u);
    EXPECT_EQ(eol[0], '\r');
    arc_state_destroy(state);
}

TEST(TextDoc, OneFullUpdate) {
    ArcState* state = fresh();
    open_text(state, "abc123");
    store_change_full(state, TextDocId{1}, Version{1}, (const U8*)"efg456", 6);
    EXPECT_EQ(store_version(state, TextDocId{1}).v, 1);
    U8 out[16];
    U64 n = store_get_text(state, TextDocId{1}, out, 16);
    ASSERT_EQ(n, 6u);
    EXPECT_EQ(memcmp(out, "efg456", 6), 0);
    arc_state_destroy(state);
}

TEST(TextDoc, SeveralFullContentUpdates) {
    ArcState* state = fresh();
    open_text(state, "abc123");
    store_change_full(state, TextDocId{1}, Version{2}, (const U8*)"hello", 5);
    store_change_full(state, TextDocId{1}, Version{2}, (const U8*)"world", 5);
    U8 out[16];
    U64 n = store_get_text(state, TextDocId{1}, out, 16);
    ASSERT_EQ(n, 5u);
    EXPECT_EQ(memcmp(out, "world", 5), 0);
    arc_state_destroy(state);
}

TEST(TextDoc, CrlfJoinInsertLf) {
    ArcState* state = fresh();
    open_text(state, "a\rb");
    store_change_range(state, TextDocId{1}, Version{1}, Range{{1, 0}, {1, 0}}, (const U8*)"\n", 1);
    U8 out[16];
    U64 n = store_get_text(state, TextDocId{1}, out, 16);
    ASSERT_EQ(n, 4u);
    EXPECT_EQ(memcmp(out, "a\r\nb", 4), 0);
    EXPECT_EQ(store_line_count(state, TextDocId{1}), 2u);
    arc_state_destroy(state);
}

TEST(TextDoc, CrlfJoinInsertCr) {
    ArcState* state = fresh();
    open_text(state, "a\nb");
    store_change_range(state, TextDocId{1}, Version{1}, Range{{0, 1}, {0, 1}}, (const U8*)"\r", 1);
    U8 out[16];
    U64 n = store_get_text(state, TextDocId{1}, out, 16);
    ASSERT_EQ(n, 4u);
    EXPECT_EQ(memcmp(out, "a\r\nb", 4), 0);
    EXPECT_EQ(store_line_count(state, TextDocId{1}), 2u);
    arc_state_destroy(state);
}

TEST(TextDoc, IncrementalRemove) {
    ArcState* state = fresh();
    open_text(state, "function abc() {\n  console.log(\"hello, world!\");\n}");
    store_change_range(state, TextDocId{1}, Version{1}, Range{{1, 15}, {1, 28}}, (const U8*)"", 0);
    U8 out[64];
    U64 n = store_get_text(state, TextDocId{1}, out, 64);
    const char* expect = "function abc() {\n  console.log(\"\");\n}";
    ASSERT_EQ(n, strlen(expect));
    EXPECT_EQ(memcmp(out, expect, n), 0);
    arc_state_destroy(state);
}

TEST(TextDoc, InvalidUpdateRangePastEnd) {
    ArcState* state = fresh();
    open_text(state, "foo\nbar");
    store_change_range(state, TextDocId{1}, Version{2}, Range{{3, 0}, {6, 10}}, (const U8*)"abc123", 6);
    U8 out[32];
    U64 n = store_get_text(state, TextDocId{1}, out, 32);
    ASSERT_EQ(n, 13u);
    EXPECT_EQ(memcmp(out, "foo\nbarabc123", 13), 0);
    arc_state_destroy(state);
}

TEST(TextDoc, Line10000Characters) {
    ArcState* state = fresh();
    char text[10001];
    memset(text, 'x', 10000);
    text[10000] = 0;
    open_text(state, text);
    EXPECT_EQ(store_line_count(state, TextDocId{1}), 1u);
    EXPECT_EQ(store_offset_at(state, TextDocId{1}, Position{0, 10000}), 10000);
    EXPECT_EQ(store_form(state, TextDocId{1}), DocForm::Tree);
    arc_state_destroy(state);
}

TEST(TextDoc, Lines10000Newlines) {
    ArcState* state = fresh();
    char text[10001];
    memset(text, '\n', 10000);
    text[10000] = 0;
    open_text(state, text);
    EXPECT_EQ(store_line_count(state, TextDocId{1}), 10001u);
    EXPECT_EQ(store_offset_at(state, TextDocId{1}, Position{10000, 0}), 10000);
    EXPECT_EQ(store_form(state, TextDocId{1}), DocForm::Tree);
    arc_state_destroy(state);
}

TEST(TextDoc, RejectDeclaredSizeAbove4GiB) {
    ArcState* state = fresh();
    EXPECT_FALSE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)"", 0, kMaxDocBytes + 1));
    arc_state_destroy(state);
}

TEST(TextDoc, InvalidUtf8BecomesReplacement) {
    ArcState* state = fresh();
    const U8 text[] = {'a', 0xff, 'b'};
    store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, text, 3, 3);
    U8 out[16];
    U64 n = store_get_text(state, TextDocId{1}, out, 16);
    const U8 expect[] = {'a', 0xef, 0xbf, 0xbd, 'b'};
    ASSERT_EQ(n, 5u);
    EXPECT_EQ(memcmp(out, expect, 5), 0);
    EXPECT_EQ(store_units(state, TextDocId{1}), 3u);
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, EmbeddedNulIsPreserved) {
    ArcState* state = fresh();
    const U8 text[] = {'a', 0x00, 'b'};
    store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, text, 3, 3);
    U8 out[8];
    U64 n = store_get_text(state, TextDocId{1}, out, 8);
    ASSERT_EQ(n, 3u);
    EXPECT_EQ(out[0], 'a');
    EXPECT_EQ(out[1], 0);
    EXPECT_EQ(out[2], 'b');
    arc_state_destroy(state);
}

TEST(TextDoc, Utf16SupplementaryCounting) {
    ArcState* state = fresh();
    const U8 text[] = {'a', 0xF0, 0x90, 0x90, 0x80, 'b'};
    store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, text, 6, 6);
    EXPECT_EQ(store_units(state, TextDocId{1}), 4u);
    EXPECT_EQ(store_offset_at(state, TextDocId{1}, Position{0, 3}), 3);
    Position p = store_position_at(state, TextDocId{1}, 3);
    EXPECT_EQ(p.character, 3);
    Position mid = store_position_at(state, TextDocId{1}, 2);
    EXPECT_EQ(mid.character, 2);
    arc_state_destroy(state);
}

TEST(TextDoc, Wtf8LoneSurrogateIsOneUtf16Unit) {
    ArcState* state = fresh();
    const U8 text[] = {'a', 0xED, 0xA0, 0x80, 'b'};
    store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, text, 5, 5);
    EXPECT_EQ(store_units(state, TextDocId{1}), 3u);
    EXPECT_EQ(store_offset_at(state, TextDocId{1}, Position{0, 1}), 1);
    EXPECT_EQ(store_offset_at(state, TextDocId{1}, Position{0, 2}), 2);
    Position p = store_position_at(state, TextDocId{1}, 2);
    EXPECT_EQ(p.line, 0);
    EXPECT_EQ(p.character, 2);
    U8 out[8];
    U64 n = store_get_text(state, TextDocId{1}, out, 8);
    ASSERT_EQ(n, 5u);
    EXPECT_EQ(memcmp(out, text, 5), 0);
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, Utf8EncodingUnimplemented) {
    EXPECT_DEATH({ utf8_units((const U8*)"a", 1); }, "");
}

TEST(TextDoc, Utf32EncodingUnimplemented) {
    EXPECT_DEATH({ utf32_units((const U8*)"a", 1); }, "");
}

TEST(TextDoc, PersistenceKeepsPreviousVersion) {
    ArcState* state = fresh();
    open_text(state, "abc");
    store_change_full(state, TextDocId{1}, Version{1}, (const U8*)"xyz", 3);
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{0}, (const U8*)"abc", 3));
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{1}, (const U8*)"xyz", 3));
    arc_state_destroy(state);
}

TEST(TextDoc, EachRootIsVersioned) {
    ArcState* state = fresh();
    open_text(state, "abc");
    PageId first = store_page_id(state, TextDocId{1}, Version{0});
    store_change_full(state, TextDocId{1}, Version{1}, (const U8*)"xyz", 3);
    PageId second = store_page_id(state, TextDocId{1}, Version{1});
    EXPECT_NE(first.v, second.v);
    EXPECT_EQ(store_page_id(state, TextDocId{1}, Version{0}).v, first.v);
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{0}, (const U8*)"abc", 3));
    arc_state_destroy(state);
}

TEST(TextDoc, TreeRootsArePartiallyPersistent) {
    ArcState* state = fresh();
    char text[5000];
    memset(text, 'a', 4999);
    text[4999] = 0;
    open_text(state, text);
    TextRootId piece0 = store_piece_root(state, TextDocId{1}, Version{0});
    TextRootId line0 = store_line_root(state, TextDocId{1}, Version{0});
    text[0] = 'b';
    store_change_full(state, TextDocId{1}, Version{1}, (const U8*)text, 4999);
    TextRootId piece1 = store_piece_root(state, TextDocId{1}, Version{1});
    TextRootId line1 = store_line_root(state, TextDocId{1}, Version{1});
    EXPECT_NE(piece0.v, piece1.v);
    EXPECT_NE(line0.v, line1.v);
    EXPECT_EQ(store_piece_root(state, TextDocId{1}, Version{0}).v, piece0.v);
    EXPECT_EQ(store_line_root(state, TextDocId{1}, Version{0}).v, line0.v);
    char old[5000];
    memset(old, 'a', 4999);
    old[4999] = 0;
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{0}, (const U8*)old, 4999));
    arc_state_destroy(state);
}

TEST(TextDoc, CollectKeepsCurrentVersion) {
    ArcState* state = fresh();
    open_text(state, "abc");
    store_change_full(state, TextDocId{1}, Version{1}, (const U8*)"xyz", 3);
    store_collect_all(state, TextDocId{1});
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{1}, (const U8*)"xyz", 3));
    EXPECT_EQ(store_version(state, TextDocId{1}).v, 1);
    arc_state_destroy(state);
}

TEST(TextDoc, IncrementalMarkSweepCollectsTreeNodes) {
    ArcState* state = fresh();
    char text[5000];
    memset(text, 'a', 4999);
    text[4999] = 0;
    open_text(state, text);
    text[0] = 'b';
    store_change_full(state, TextDocId{1}, Version{1}, (const U8*)text, 4999);
    EXPECT_FALSE(store_current_nodes_mutable(state, TextDocId{1}));
    store_collect_all(state, TextDocId{1});
    EXPECT_FALSE(store_gc_pending(state));
    EXPECT_TRUE(store_current_nodes_mutable(state, TextDocId{1}));
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{1}, (const U8*)text, 4999));
    StoreStats stats{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_GT(stats.mutable_nodes, 0u);
    EXPECT_GT(stats.collectible_records, 0u);
    arc_state_destroy(state);
}

TEST(TextDoc, GcStepAdvancesThreeColorMark) {
    ArcState* state = fresh();
    char text[5000];
    memset(text, 'c', 4999);
    text[4999] = 0;
    open_text(state, text);
    store_change_full(state, TextDocId{1}, Version{1}, (const U8*)text, 4999);
    store_collect(state, TextDocId{1}, Version{0});
    store_gc_begin(state);
    EXPECT_TRUE(store_gc_pending(state));
    U32 steps = 0;
    while (store_gc_pending(state) && steps < 10000) {
        store_gc_step(state, 1);
        steps++;
    }
    EXPECT_GT(steps, 1u);
    EXPECT_FALSE(store_gc_pending(state));
    EXPECT_TRUE(store_current_nodes_mutable(state, TextDocId{1}));
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{1}, (const U8*)text, 4999));
    arc_state_destroy(state);
}

TEST(TextDoc, CollectUpToVersionKeepsNewerPreviousVersion) {
    ArcState* state = fresh();
    open_text(state, "one");
    store_change_full(state, TextDocId{1}, Version{1}, (const U8*)"two", 3);
    store_change_full(state, TextDocId{1}, Version{2}, (const U8*)"three", 5);
    store_collect(state, TextDocId{1}, Version{0});
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{1}, (const U8*)"two", 3));
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{2}, (const U8*)"three", 5));
    EXPECT_FALSE(store_current_nodes_mutable(state, TextDocId{1}));
    arc_state_destroy(state);
}

TEST(TextDoc, CollectCurrentOrGreaterKeepsOnlyCurrent) {
    ArcState* state = fresh();
    open_text(state, "one");
    store_change_full(state, TextDocId{1}, Version{1}, (const U8*)"two", 3);
    store_change_full(state, TextDocId{1}, Version{2}, (const U8*)"three", 5);
    store_collect(state, TextDocId{1}, Version{2});
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{2}, (const U8*)"three", 5));
    EXPECT_EQ(store_version(state, TextDocId{1}).v, 2);
    StoreStats stats{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_EQ(stats.live_versions, 1u);
    arc_state_destroy(state);
}

TEST(TextDoc, CollectDoesNotChangeOracleQueries) {
    ArcState* state = fresh();
    open_text(state, "ABCDE\nFGHIJ\n");
    store_change_range(state, TextDocId{1}, Version{1}, Range{{1, 0}, {1, 2}}, (const U8*)"XY", 2);
    U64 lines = store_line_count(state, TextDocId{1});
    I64 offset = store_offset_at(state, TextDocId{1}, Position{1, 1});
    store_collect_all(state, TextDocId{1});
    EXPECT_EQ(store_line_count(state, TextDocId{1}), lines);
    EXPECT_EQ(store_offset_at(state, TextDocId{1}, Position{1, 1}), offset);
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{1}, (const U8*)"ABCDE\nXYHIJ\n", 12));
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, CollectReclaimsOldTreeRecords) {
    ArcState* state = fresh();
    open_text(state, "page-one-record");
    PageId first = store_page_id(state, TextDocId{1}, Version{0});
    store_change_full(state, TextDocId{1}, Version{1}, (const U8*)"page-two-record", 15);
    PageId second = store_page_id(state, TextDocId{1}, Version{1});
    EXPECT_NE(first.v, second.v);
    store_collect_all(state, TextDocId{1});
    EXPECT_EQ(store_page_id(state, TextDocId{1}, Version{1}).v, second.v);
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{1}, (const U8*)"page-two-record", 15));
    StoreStats stats{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_GT(stats.collectible_records, 0u);
    arc_state_destroy(state);
}

TEST(TextDoc, CollectOneDocumentLeavesTheOtherIntact) {
    ArcState* state = fresh();
    store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)"doc-a", 5, 5);
    store_open(state, TextDocId{2}, Version{0}, Encoding::Utf16, (const U8*)"doc-b", 5, 5);
    store_change_full(state, TextDocId{1}, Version{1}, (const U8*)"doc-a2", 6);
    store_change_full(state, TextDocId{2}, Version{1}, (const U8*)"doc-b2", 6);
    store_collect_all(state, TextDocId{1});
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{1}, (const U8*)"doc-a2", 6));
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{2}, Version{0}, (const U8*)"doc-b", 5));
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{2}, Version{1}, (const U8*)"doc-b2", 6));
    arc_state_destroy(state);
}

TEST(TextDoc, IncrementalGcPreservesCurrentTree) {
    ArcState* state = fresh();
    char text[5000];
    memset(text, 'd', 4999);
    text[4999] = 0;
    open_text(state, text);
    text[10] = 'e';
    store_change_full(state, TextDocId{1}, Version{1}, (const U8*)text, 4999);
    store_collect(state, TextDocId{1}, Version{0});
    store_gc_begin(state);
    store_gc_step(state, 1);
    EXPECT_TRUE(store_gc_pending(state));
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{1}, (const U8*)text, 4999));
    while (store_gc_pending(state)) store_gc_step(state, 3);
    EXPECT_TRUE(store_current_nodes_mutable(state, TextDocId{1}));
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, RecordsBelongToOneDocument) {
    ArcState* state = fresh();
    const char* text = "shared text";
    store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)text, strlen(text), strlen(text));
    store_open(state, TextDocId{2}, Version{0}, Encoding::Utf16, (const U8*)text, strlen(text), strlen(text));
    Chunk a{};
    Chunk b{};
    PieceId ca{};
    PieceId cb{};
    ASSERT_TRUE(store_snapshot_first(state, TextDocId{1}, Version{0}, &a, &ca));
    ASSERT_TRUE(store_snapshot_first(state, TextDocId{2}, Version{0}, &b, &cb));
    EXPECT_NE(a.record.v, b.record.v);
    EXPECT_EQ(store_record_doc(state, a.record).v, 1u);
    EXPECT_EQ(store_record_doc(state, b.record).v, 2u);
    arc_state_destroy(state);
}

TEST(TextDoc, SnapshotChunkIteration) {
    ArcState* state = fresh();
    char text[5000];
    memset(text, 'a', 4999);
    text[4999] = 0;
    open_text(state, text);
    Chunk chunk{};
    PieceId cursor{};
    U64 total = 0;
    ASSERT_TRUE(store_snapshot_first(state, TextDocId{1}, Version{0}, &chunk, &cursor));
    total += chunk.len;
    while (store_snapshot_next(state, TextDocId{1}, Version{0}, &chunk, &cursor)) total += chunk.len;
    EXPECT_EQ(total, 4999u);
    arc_state_destroy(state);
}

TEST(TextDoc, EditReportAfterChange) {
    ArcState* state = fresh();
    open_text(state, "abc");
    store_change_range(state, TextDocId{1}, Version{1}, Range{{0, 1}, {0, 2}}, (const U8*)"Z", 1);
    EXPECT_GE(store_edit_report_count(state), 1u);
    EditReport report = store_edit_report(state, 0);
    EXPECT_EQ(report.old_units, 1u);
    EXPECT_EQ(report.new_units, 1u);
    arc_state_destroy(state);
}

TEST(TextDoc, DidSaveDoesNotReplaceContent) {
    ArcState* state = fresh();
    open_text(state, "keep");
    DidSaveTextDocumentParams params{};
    params.text_document.id = TextDocId{1};
    params.has_text = 1;
    params.text = (const U8*)"replace";
    params.bytes = 7;
    EXPECT_TRUE(did_save(state, params));
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{0}, (const U8*)"keep", 4));
    arc_state_destroy(state);
}

TEST(TextDoc, AdaptivePageGrowsThenPromotes) {
    ArcState* state = fresh();
    char small[100];
    memset(small, 'a', 99);
    small[99] = 0;
    open_text(state, small);
    EXPECT_EQ(store_form(state, TextDocId{1}), DocForm::Page);
    char big[5000];
    memset(big, 'b', 4999);
    big[4999] = 0;
    store_change_full(state, TextDocId{1}, Version{1}, (const U8*)big, 4999);
    EXPECT_EQ(store_form(state, TextDocId{1}), DocForm::Tree);
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, AdaptiveNodeDoublesBelow512) {
    ArcState* state = fresh();
    char text[128];
    memset(text, 'a', 128);
    store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)text, 128, 128);
    StoreStats stats{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_EQ(stats.form, DocForm::Page);
    EXPECT_EQ(stats.page_cap, 128u);
    store_change_range(state, TextDocId{1}, Version{1}, Range{{0, 128}, {0, 128}}, (const U8*)"b", 1);
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_EQ(stats.bytes, 129u);
    EXPECT_EQ(stats.form, DocForm::Page);
    EXPECT_EQ(stats.page_cap, 256u);
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, AdaptiveNodeShrinksBelow512) {
    ArcState* state = fresh();
    char text[200];
    memset(text, 'a', 200);
    store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)text, 200, 200);
    StoreStats stats{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_EQ(stats.form, DocForm::Page);
    EXPECT_EQ(stats.page_cap, 256u);
    store_change_range(state, TextDocId{1}, Version{1}, Range{{0, 50}, {0, 150}}, (const U8*)"", 0);
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_EQ(stats.bytes, 100u);
    EXPECT_EQ(stats.form, DocForm::Page);
    store_change_range(state, TextDocId{1}, Version{2}, Range{{0, 0}, {0, 68}}, (const U8*)"", 0);
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_EQ(stats.bytes, 32u);
    EXPECT_EQ(stats.form, DocForm::Page);
    EXPECT_EQ(stats.page_cap, 128u);
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, AdaptiveNodeKeepsOldPageCapacity) {
    ArcState* state = fresh();
    char text[128];
    memset(text, 'a', 128);
    store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)text, 128, 128);
    store_change_range(state, TextDocId{1}, Version{1}, Range{{0, 128}, {0, 128}}, (const U8*)"b", 1);
    StoreStats stats{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_EQ(stats.form, DocForm::Page);
    EXPECT_EQ(stats.page_cap, 256u);
    StoreStats old{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &old));
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{0}, (const U8*)text, 128));
    EXPECT_EQ(store_page_version(state, TextDocId{1}, Version{0}).v, 0);
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, MiddleDeleteSplitsOneRecordIntoTwoPieces) {
    ArcState* state = fresh();
    char text[5000];
    memset(text, 'a', 4999);
    text[4999] = 0;
    open_text(state, text);
    StoreStats stats{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_EQ(stats.piece_count, 1u);
    store_change_range(state, TextDocId{1}, Version{1}, Range{{0, 100}, {0, 200}}, (const U8*)"", 0);
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_EQ(stats.bytes, 4899u);
    EXPECT_EQ(stats.piece_count, 2u);
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, PieceTreeSplitsWhenGrowing) {
    ArcState* state = fresh();
    char seed[5000];
    memset(seed, 's', 4999);
    seed[4999] = 0;
    open_text(state, seed);
    for (I32 i = 1; i <= 20; i++) {
        store_change_range(state, TextDocId{1}, Version{i}, Range{{0, 0}, {0, 0}}, (const U8*)"0123456789", 10);
    }
    StoreStats stats{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_GT(stats.piece_count, 15u);
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, PieceTreeMergesWhenShrinking) {
    ArcState* state = fresh();
    char seed[5000];
    memset(seed, 's', 4999);
    seed[4999] = 0;
    open_text(state, seed);
    for (I32 i = 1; i <= 20; i++) {
        store_change_range(state, TextDocId{1}, Version{i}, Range{{0, 0}, {0, 0}}, (const U8*)"0123456789", 10);
    }
    for (I32 i = 21; i <= 36; i++) {
        store_change_range(state, TextDocId{1}, Version{i}, Range{{0, 0}, {0, 10}}, (const U8*)"", 0);
    }
    StoreStats stats{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_LT(stats.piece_count, 16u);
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, LineTreeSplitsAndMerges) {
    ArcState* state = fresh();
    open_text(state, "a");
    for (I32 i = 1; i <= 40; i++) {
        store_change_range(state, TextDocId{1}, Version{i}, Range{{0, 0}, {0, 0}}, (const U8*)"\n", 1);
    }
    EXPECT_EQ(store_line_count(state, TextDocId{1}), 41u);
    check_invariants(state);
    store_change_range(state, TextDocId{1}, Version{41}, Range{{0, 0}, {20, 0}}, (const U8*)"", 0);
    EXPECT_EQ(store_line_count(state, TextDocId{1}), 21u);
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, CommitSucceedsAfterPersistence) {
    ArcState* state = fresh();
    open_text(state, "abc");
    EXPECT_EQ(store_commit(state, TextDocId{1}), Status::Ok);
    store_change_range(state, TextDocId{1}, Version{1}, Range{{0, 1}, {0, 2}}, (const U8*)"Z", 1);
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{0}, (const U8*)"abc", 3));
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{1}, (const U8*)"aZc", 3));
    EXPECT_EQ(store_commit(state, TextDocId{1}), Status::Ok);
    arc_state_destroy(state);
}

TEST(TextDoc, MultiLeafDeleteKeepsSuffix) {
    ArcState* state = fresh();
    open_text(state, "a");
    for (I32 i = 1; i <= 40; i++) {
        store_change_range(state, TextDocId{1}, Version{i}, Range{{0, 0}, {0, 0}}, (const U8*)"\n", 1);
    }
    store_change_range(state, TextDocId{1}, Version{41}, Range{{0, 0}, {20, 0}}, (const U8*)"", 0);
    EXPECT_EQ(store_line_count(state, TextDocId{1}), 21u);
    EXPECT_EQ(store_bytes(state, TextDocId{1}), 21u);
    U8 out[32];
    U64 n = store_get_text(state, TextDocId{1}, out, 32);
    ASSERT_EQ(n, 21u);
    EXPECT_EQ(out[20], 'a');
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, MultiLeafUpdateReplacesSpanWithSmallPiece) {
    ArcState* state = fresh();
    open_text(state, "a");
    for (I32 i = 1; i <= 40; i++) {
        store_change_range(state, TextDocId{1}, Version{i}, Range{{0, 0}, {0, 0}}, (const U8*)"\n", 1);
    }
    store_change_range(state, TextDocId{1}, Version{41}, Range{{0, 0}, {20, 0}}, (const U8*)"Z", 1);
    U8 out[32];
    U64 n = store_get_text(state, TextDocId{1}, out, 32);
    ASSERT_EQ(n, 22u);
    EXPECT_EQ(out[0], 'Z');
    EXPECT_EQ(out[21], 'a');
    EXPECT_EQ(store_line_count(state, TextDocId{1}), 21u);
    check_invariants(state);
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{40}, (const U8*)"\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\na", 41));
    arc_state_destroy(state);
}

TEST(TextDoc, MultiNodeInsertSplitsAndStaysBalanced) {
    ArcState* state = fresh();
    char seed[5000];
    memset(seed, 's', 4999);
    seed[4999] = 0;
    open_text(state, seed);
    for (I32 i = 1; i <= 48; i++) {
        store_change_range(state, TextDocId{1}, Version{i}, Range{{0, 0}, {0, 0}}, (const U8*)"0123456789", 10);
        check_invariants(state);
    }
    StoreStats stats{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_GT(stats.piece_count, 40u);
    arc_state_destroy(state);
}

TEST(TextDoc, MultiNodeDeleteRebalancesAndKeepsSuffix) {
    ArcState* state = fresh();
    open_text(state, "tail");
    for (I32 i = 1; i <= 48; i++) {
        store_change_range(state, TextDocId{1}, Version{i}, Range{{0, 0}, {0, 0}}, (const U8*)"\n", 1);
    }
    check_invariants(state);
    store_change_range(state, TextDocId{1}, Version{49}, Range{{0, 0}, {30, 0}}, (const U8*)"", 0);
    EXPECT_EQ(store_line_count(state, TextDocId{1}), 19u);
    U8 out[32];
    U64 n = store_get_text(state, TextDocId{1}, out, 32);
    ASSERT_EQ(n, 22u);
    EXPECT_EQ(memcmp(out + 18, "tail", 4), 0);
    check_invariants(state);
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{48}, (const U8*)"\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\ntail", 52));
    arc_state_destroy(state);
}

TEST(TextDoc, MultiNodeUpdateRebalancesToSmallPiece) {
    ArcState* state = fresh();
    open_text(state, "tail");
    for (I32 i = 1; i <= 48; i++) {
        store_change_range(state, TextDocId{1}, Version{i}, Range{{0, 0}, {0, 0}}, (const U8*)"\n", 1);
    }
    store_change_range(state, TextDocId{1}, Version{49}, Range{{0, 0}, {30, 0}}, (const U8*)"Z", 1);
    U8 out[32];
    U64 n = store_get_text(state, TextDocId{1}, out, 32);
    ASSERT_EQ(n, 23u);
    EXPECT_EQ(out[0], 'Z');
    EXPECT_EQ(memcmp(out + 19, "tail", 4), 0);
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, RootListKeepsHeadAndTail) {
    ArcState* state = fresh();
    open_text(state, "one");
    store_change_full(state, TextDocId{1}, Version{1}, (const U8*)"two", 3);
    store_change_full(state, TextDocId{1}, Version{2}, (const U8*)"three", 5);
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{0}, (const U8*)"one", 3));
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{2}, (const U8*)"three", 5));
    check_invariants(state);
    store_collect(state, TextDocId{1}, Version{0});
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{1}, (const U8*)"two", 3));
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{2}, (const U8*)"three", 5));
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, SmallInsertsEmbedAndMerge) {
    ArcState* state = fresh();
    open_text(state, "Z");
    StoreStats before{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &before));
    store_change_range(state, TextDocId{1}, Version{1}, Range{{0, 1}, {0, 1}}, (const U8*)"ab", 2);
    store_change_range(state, TextDocId{1}, Version{2}, Range{{0, 3}, {0, 3}}, (const U8*)"cd", 2);
    U8 out[16];
    U64 n = store_get_text(state, TextDocId{1}, out, 16);
    ASSERT_EQ(n, 5u);
    EXPECT_EQ(memcmp(out, "Zabcd", 5), 0);
    StoreStats after{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &after));
    EXPECT_EQ(after.form, DocForm::Page);
    check_invariants(state);
    store_change_range(state, TextDocId{1}, Version{3}, Range{{0, 5}, {0, 5}}, (const U8*)"efghij", 6);
    n = store_get_text(state, TextDocId{1}, out, 16);
    ASSERT_EQ(n, 11u);
    EXPECT_EQ(memcmp(out, "Zabcdefghij", 11), 0);
    StoreStats promoted{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &promoted));
    EXPECT_EQ(promoted.form, DocForm::Page);
    EXPECT_GT(promoted.record_count, after.record_count);
    Chunk chunk{};
    PieceId cursor{};
    U32 embedded = 0;
    U32 records = 0;
    if (store_snapshot_first(state, TextDocId{1}, store_version(state, TextDocId{1}), &chunk, &cursor)) {
        do {
            if (chunk.record.v == 0xFFFFFFFFu) embedded++;
            else records++;
        } while (store_snapshot_next(state, TextDocId{1}, store_version(state, TextDocId{1}), &chunk, &cursor));
    }
    EXPECT_EQ(embedded, 0u);
    EXPECT_EQ(records, 1u);
    check_invariants(state);
    arc_state_destroy(state);
}

static void expect_piece_walk(ArcState* state, TextDocId id, Version version, const U8* expect, U64 expect_n) {
    PieceCursor cursor{};
    PieceView view{};
    U8 out[8192];
    U64 n = 0;
    U64 units = 0;
    U32 pieces = 0;
    if (store_piece_first(state, id, version, &cursor, &view)) {
        do {
            EXPECT_EQ(view.unit_offset, units);
            ASSERT_LE(n + view.len, sizeof(out));
            if (view.len) memcpy(out + n, view.bytes, view.len);
            n += view.len;
            units += view.piece.unit_len;
            pieces++;
            if (pieces > 100000) break;
        } while (store_piece_next(state, id, version, &cursor, &view));
    }
    EXPECT_EQ(n, expect_n);
    if (n == expect_n) EXPECT_EQ(memcmp(out, expect, n), 0);
}

static void expect_line_walk(ArcState* state, TextDocId id, Version version) {
    LineCursor cursor{};
    LineView view{};
    U64 units = 0;
    U32 lines = 0;
    ASSERT_TRUE(store_line_first(state, id, version, &cursor, &view));
    do {
        EXPECT_EQ(view.unit_offset, units);
        EXPECT_EQ(store_offset_at(state, id, Position{(I64)lines, 0}), (I64)units);
        units += view.content + view.eol_len;
        lines++;
        if (lines > 100000) break;
    } while (store_line_next(state, id, version, &cursor, &view));
    EXPECT_EQ(lines, store_line_count(state, id));
    EXPECT_EQ(units, store_units(state, id));
}

TEST(TextDoc, PieceIteratorWalksEmptyPageAndTree) {
    ArcState* state = fresh();
    open_text(state, "");
    PieceCursor cursor{};
    PieceView view{};
    EXPECT_FALSE(store_piece_first(state, TextDocId{1}, Version{0}, &cursor, &view));
    expect_line_walk(state, TextDocId{1}, Version{0});
    check_invariants(state);

    open_text(state, "Hello\nWorld");
    expect_piece_walk(state, TextDocId{1}, Version{0}, (const U8*)"Hello\nWorld", 11);
    expect_line_walk(state, TextDocId{1}, Version{0});
    ASSERT_TRUE(store_piece_seek(state, TextDocId{1}, Version{0}, 6, &cursor, &view));
    EXPECT_LE(view.unit_offset, 6u);
    EXPECT_GT(view.unit_offset + view.piece.unit_len, 6u);
    LineCursor line_cursor{};
    LineView line_view{};
    ASSERT_TRUE(store_line_seek(state, TextDocId{1}, Version{0}, 1, &line_cursor, &line_view));
    EXPECT_EQ(line_view.content, 5u);
    EXPECT_EQ(line_cursor.line, 1u);
    check_invariants(state);

    char big[5000];
    memset(big, 'q', 4999);
    big[4999] = 0;
    store_change_full(state, TextDocId{1}, Version{1}, (const U8*)big, 4999);
    EXPECT_EQ(store_form(state, TextDocId{1}), DocForm::Tree);
    expect_piece_walk(state, TextDocId{1}, Version{1}, (const U8*)big, 4999);
    expect_line_walk(state, TextDocId{1}, Version{1});
    store_change_range(state, TextDocId{1}, Version{2}, Range{{0, 100}, {0, 200}}, (const U8*)"XYZ", 3);
    check_invariants(state);
    expect_line_walk(state, TextDocId{1}, Version{2});
    ASSERT_TRUE(store_piece_first(state, TextDocId{1}, Version{2}, &cursor, &view));
    U32 seen = 0;
    do {
        seen++;
    } while (store_piece_next(state, TextDocId{1}, Version{2}, &cursor, &view));
    StoreStats stats{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_EQ(seen, stats.piece_count);
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{1}, (const U8*)big, 4999));
    expect_piece_walk(state, TextDocId{1}, Version{1}, (const U8*)big, 4999);
    arc_state_destroy(state);
}

TEST(TextDoc, IteratorsSurviveEditsAndPreviousVersions) {
    ArcState* state = fresh();
    open_text(state, "abc\ndef\n");
    store_change_range(state, TextDocId{1}, Version{1}, Range{{1, 0}, {1, 3}}, (const U8*)"XYZ", 3);
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{0}, (const U8*)"abc\ndef\n", 8));
    expect_piece_walk(state, TextDocId{1}, Version{0}, (const U8*)"abc\ndef\n", 8);
    expect_piece_walk(state, TextDocId{1}, Version{1}, (const U8*)"abc\nXYZ\n", 8);
    expect_line_walk(state, TextDocId{1}, Version{0});
    expect_line_walk(state, TextDocId{1}, Version{1});
    PieceCursor cursor{};
    PieceView view{};
    EXPECT_FALSE(store_piece_seek(state, TextDocId{1}, Version{1}, 99, &cursor, &view));
    LineCursor line_cursor{};
    LineView line_view{};
    EXPECT_FALSE(store_line_seek(state, TextDocId{1}, Version{1}, 99, &line_cursor, &line_view));
    EXPECT_FALSE(store_piece_next(state, TextDocId{1}, Version{1}, &cursor, &view));
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, IteratorsCoverMultilineTreeAndSurrogates) {
    ArcState* state = fresh();
    char text[6000];
    U32 n = 0;
    for (U32 line = 0; line < 80; line++) {
        for (U32 c = 0; c < 60; c++) text[n++] = (char)('a' + (c % 26));
        text[n++] = '\n';
    }
    store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)text, n, n);
    EXPECT_EQ(store_form(state, TextDocId{1}), DocForm::Tree);
    expect_piece_walk(state, TextDocId{1}, Version{0}, (const U8*)text, n);
    expect_line_walk(state, TextDocId{1}, Version{0});
    for (U32 line = 0; line < 80; line += 7) {
        LineCursor cursor{};
        LineView view{};
        ASSERT_TRUE(store_line_seek(state, TextDocId{1}, Version{0}, line, &cursor, &view));
        EXPECT_EQ(view.content, 60u);
        EXPECT_EQ(view.eol_len, 1u);
    }
    const U8 uni[] = {'a', 0xF0, 0x90, 0x90, 0x80, 'b', '\n', 'c'};
    store_change_full(state, TextDocId{1}, Version{1}, uni, sizeof(uni));
    expect_piece_walk(state, TextDocId{1}, Version{1}, uni, sizeof(uni));
    expect_line_walk(state, TextDocId{1}, Version{1});
    PieceCursor cursor{};
    PieceView view{};
    ASSERT_TRUE(store_piece_seek(state, TextDocId{1}, Version{1}, 2, &cursor, &view));
    EXPECT_LE(view.unit_offset, 2u);
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, CoverageExercisesTreeDemotionCloseAndInlineMerge) {
    ArcState* state = fresh();
    char big[5000];
    memset(big, 'm', 4999);
    big[4999] = 0;
    open_text(state, big);
    StoreStats stats{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_EQ(stats.form, DocForm::Tree);
    EXPECT_GT(stats.line_nodes, 0u);
    store_change_range(state, TextDocId{1}, Version{1}, Range{{0, 200}, {0, 100}}, (const U8*)"", 0);
    store_change_range(state, TextDocId{1}, Version{2}, Range{{0, 10}, {0, 10}}, (const U8*)"", 0);
    store_change_range(state, TextDocId{1}, Version{3}, Range{{0, 20}, {0, 20}}, (const U8*)"ab", 2);
    store_change_range(state, TextDocId{1}, Version{4}, Range{{0, 22}, {0, 22}}, (const U8*)"cd", 2);
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_EQ(stats.bytes, 4903u);
    U8 range[8];
    U64 got = store_get_text_range(state, TextDocId{1}, Range{{0, 20}, {0, 24}}, range, 8);
    ASSERT_EQ(got, 4u);
    EXPECT_EQ(memcmp(range, "abcd", 4), 0);
    store_change_range(state, TextDocId{1}, Version{5}, Range{{0, 0}, {0, 2000}}, (const U8*)"", 0);
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_EQ(stats.form, DocForm::Page);
    EXPECT_EQ(stats.bytes, 2903u);
    check_invariants(state);
    EXPECT_TRUE(store_close(state, TextDocId{1}));
    EXPECT_FALSE(store_has(state, TextDocId{1}));
    arc_state_destroy(state);
}

TEST(TextDoc, CoverageRejectsBadOpenAndMissingQueries) {
    ArcState* state = fresh();
    EXPECT_FALSE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)"a", 1, kMaxDocBytes + 1));
    EXPECT_FALSE(store_has(state, TextDocId{9}));
    EXPECT_EQ(store_line_count(state, TextDocId{9}), 0u);
    EXPECT_FALSE(store_piece_first(state, TextDocId{9}, Version{0}, nullptr, nullptr));
    EXPECT_FALSE(store_line_seek(state, TextDocId{1}, Version{0}, 0, nullptr, nullptr));
    open_text(state, "xy");
    EXPECT_FALSE(store_change_full(state, TextDocId{9}, Version{1}, (const U8*)"z", 1));
    EXPECT_FALSE(store_change_range(state, TextDocId{9}, Version{1}, Range{{0, 0}, {0, 0}}, (const U8*)"z", 1));
    PieceCursor cursor{};
    PieceView view{};
    EXPECT_FALSE(store_piece_seek(state, TextDocId{1}, Version{0}, 9, &cursor, &view));
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, MiddleInsertsOnLongLinesStayInPlace) {
    ArcState* state = fresh();
    char text[30 * 201 + 1];
    U32 n = 0;
    for (U32 line = 0; line < 30; line++) {
        memset(text + n, 'a', 200);
        n += 200;
        if (line + 1 < 30) text[n++] = '\n';
    }
    text[n] = 0;
    store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)text, n, n);
    EXPECT_EQ(store_form(state, TextDocId{1}), DocForm::Tree);
    store_change_range(state, TextDocId{1}, Version{1}, Range{{1, 100}, {1, 100}}, (const U8*)"x", 1);
    store_change_range(state, TextDocId{1}, Version{2}, Range{{20, 100}, {20, 100}}, (const U8*)"y", 1);
    store_change_range(state, TextDocId{1}, Version{3}, Range{{8, 100}, {8, 100}}, (const U8*)"z", 1);
    U8 range[8];
    U64 got = store_get_text_range(state, TextDocId{1}, Range{{8, 99}, {8, 102}}, range, 8);
    ASSERT_EQ(got, 3u);
    EXPECT_EQ(memcmp(range, "aza", 3), 0);
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, PieceAllocReplaceLoadsFilledBuffer) {
    ArcState* state = fresh();
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)"", 0, 0));
    const char* text = "alpha\nbeta\n";
    U64 n = strlen(text);
    PieceId piece = store_piece_alloc(state, TextDocId{1}, n);
    U64 cap = 0;
    U8* data = store_piece_data(state, piece, &cap);
    ASSERT_NE(data, nullptr);
    ASSERT_EQ(cap, n);
    memcpy(data, text, n);
    ASSERT_TRUE(store_change_piece(state, TextDocId{1}, Version{1}, Range{{0, 0}, {0, 0}}, piece));
    EXPECT_EQ(store_bytes(state, TextDocId{1}), n);
    EXPECT_EQ(store_line_count(state, TextDocId{1}), 3u);
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{1}, (const U8*)text, n));
    check_invariants(state);
    arc_state_destroy(state);
}

TEST(TextDoc, LoadFileReadsIntoAllocatedPiece) {
    const char* path = "/tmp/textdoc-piece-load.txt";
    unlink(path);
    FILE* out = fopen(path, "wb");
    ASSERT_NE(out, nullptr);
    const char* text = "one\ntwo\n";
    ASSERT_EQ(fwrite(text, 1, strlen(text), out), strlen(text));
    ASSERT_EQ(fclose(out), 0);
    ArcState* state = fresh();
    ASSERT_TRUE(store_load_file(state, TextDocId{1}, Version{0}, Encoding::Utf16, path));
    EXPECT_EQ(store_bytes(state, TextDocId{1}), strlen(text));
    EXPECT_EQ(store_line_count(state, TextDocId{1}), 3u);
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{0}, (const U8*)text, strlen(text)));
    check_invariants(state);
    arc_state_destroy(state);
    unlink(path);
}

TEST(TextDoc, OpenFortyMegabyteRandomLines) {
    const char* path = "/tmp/textdoc-open-40mb.txt";
    unlink(path);
    const U64 target = 40ull * 1024ull * 1024ull;
    const U32 line_chars = 80;
    FILE* out = fopen(path, "wb");
    ASSERT_NE(out, nullptr);
    U64 n = 0;
    U32 rng = 20261227u;
    U8 line[81];
    while (n + line_chars + 1 <= target) {
        for (U32 i = 0; i < line_chars; i++) {
            rng = rng * 1664525u + 1013904223u;
            line[i] = (U8)('a' + (rng % 26u));
        }
        line[line_chars] = '\n';
        ASSERT_EQ(fwrite(line, 1, line_chars + 1, out), line_chars + 1);
        n += line_chars + 1;
    }
    ASSERT_EQ(fclose(out), 0);

    ArcState* state = arc_state_create_cap(kTestArenaBytes);
    timespec start{};
    timespec end{};
    clock_gettime(CLOCK_MONOTONIC, &start);
    ASSERT_TRUE(store_load_file(state, TextDocId{1}, Version{0}, Encoding::Utf16, path));
    clock_gettime(CLOCK_MONOTONIC, &end);
    U64 open_ns = (U64)(end.tv_sec - start.tv_sec) * 1000000000ull + (U64)(end.tv_nsec - start.tv_nsec);
    printf("open_40mb_ns=%llu bytes=%llu lines=%llu\n", (unsigned long long)open_ns, (unsigned long long)store_bytes(state, TextDocId{1}), (unsigned long long)store_line_count(state, TextDocId{1}));
    fflush(stdout);
    EXPECT_EQ(store_bytes(state, TextDocId{1}), n);
    EXPECT_EQ(store_form(state, TextDocId{1}), DocForm::Tree);
    EXPECT_EQ(store_line_count(state, TextDocId{1}), n / (line_chars + 1) + 1);
    EXPECT_EQ(store_offset_at(state, TextDocId{1}, Position{0, 0}), 0);
    EXPECT_EQ(store_offset_at(state, TextDocId{1}, Position{1, 0}), 81);
    int verify_fd = open(path, O_RDONLY);
    ASSERT_GE(verify_fd, 0);
    void* verify = mmap(nullptr, n, PROT_READ, MAP_PRIVATE, verify_fd, 0);
    close(verify_fd);
    ASSERT_NE(verify, MAP_FAILED);
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{0}, (const U8*)verify, n));
    munmap(verify, n);
    arc_state_destroy(state);
    unlink(path);
}

TEST(TextDoc, InvariantsHoldForDataDrivenInputs) {
    const char* inputs[] = {
        "",
        "Hello World",
        "ABCDE\nFGHIJ\nKLMNO\n",
        "\nABCDE",
        "ABCDE\rFGHIJ",
        "ABCDE\nFGHIJ",
        "ABCDE\r\nFGHIJ",
        "ABCDE\n\nFGHIJ",
        "ABCDE\r\rFGHIJ",
        "ABCDE\n\rFGHIJ",
        "A\nB\rC\r\nD",
        ("a\xF0\x90\x90\x80" "b"),
    };
    for (U32 i = 0; i < sizeof(inputs) / sizeof(inputs[0]); i++) {
        ArcState* state = fresh();
        open_text(state, inputs[i]);
        check_invariants(state);
        store_change_full(state, TextDocId{1}, Version{1}, (const U8*)"next", 4);
        check_invariants(state);
        arc_state_destroy(state);
    }
}
