#include "textdoc/arena.hpp"
#include "textdoc/invariants.hpp"
#include "textdoc/state.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"

#include <gtest/gtest.h>
#include <string.h>

using namespace textdoc;

static ArcState* fresh_cap(U64 cap) {
    ArcState* state = arc_state_create_cap(cap);
    arc_state_prefault(state);
    return state;
}

static ArcState* fresh() { return fresh_cap(32ull * 1024ull * 1024ull); }

static void check_invariants(ArcState* state, TextDocId id) {
    char err[160];
    err[0] = 0;
    EXPECT_TRUE(store_check_invariants(state, id, err, 160)) << err;
    err[0] = 0;
    EXPECT_TRUE(store_check_tree_invariants(state, id, err, 160)) << err;
}

static U64 get_all(ArcState* state, TextDocId id, U8* out, U64 cap) {
    return store_get_text(state, id, out, cap);
}

static U64 scan_lines(const U8* text, U64 n) {
    U64 lines = 1;
    for (U64 i = 0; i < n; i++) {
        if (text[i] == '\n') lines++;
        else if (text[i] == '\r') {
            lines++;
            if (i + 1 < n && text[i + 1] == '\n') i++;
        }
    }
    return lines;
}

static U8* scratch(ArcState* state, U64 n) {
    return (U8*)arena_alloc(arc_state_arena(state), n, 1);
}

static void expect_text(ArcState* state, TextDocId id, const U8* expect, U64 n) {
    U8* out = scratch(state, n + 8);
    U64 got = get_all(state, id, out, n + 8);
    EXPECT_EQ(got, n);
    EXPECT_EQ(memcmp(out, expect, n < got ? n : got), 0);
}

TEST(ReviewBugs, TruncatedUtf8LeadKeepsFollowingByte) {
    const U8 in[] = {0xE0, 0x20};
    U8 out[8];
    U64 n = utf8_decode_replace(in, 2, out, 8);
    ASSERT_EQ(n, 4u);
    EXPECT_EQ(out[0], 0xEF);
    EXPECT_EQ(out[1], 0xBF);
    EXPECT_EQ(out[2], 0xBD);
    EXPECT_EQ(out[3], 0x20);
}

TEST(ReviewBugs, IllegalContinuationKeepsLaterAscii) {
    const U8 in[] = {0xE2, 0x82, 0x61};
    U8 out[8];
    U64 n = utf8_decode_replace(in, 3, out, 8);
    ASSERT_EQ(n, 4u);
    EXPECT_EQ(out[0], 0xEF);
    EXPECT_EQ(out[1], 0xBF);
    EXPECT_EQ(out[2], 0xBD);
    EXPECT_EQ(out[3], 0x61);
}

TEST(ReviewBugs, TruncatedUtf8CommandKeepsFollowingByte) {
    ArcState* state = fresh();
    const U8 in[] = {0xE0, 0x20};
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, in, 2, 2));
    EXPECT_EQ(store_units(state, TextDocId{1}), 2u);
    EXPECT_EQ(store_offset_at(state, TextDocId{1}, Position{0, 2}), 2);
    U8 out[8];
    U64 n = get_all(state, TextDocId{1}, out, 8);
    ASSERT_EQ(n, 4u);
    EXPECT_EQ(out[3], 0x20);
    check_invariants(state, TextDocId{1});
    arc_state_destroy(state);
}

TEST(ReviewBugs, PageMidSurrogateInsertKeepsHalves) {
    ArcState* state = fresh();
    const U8 text[] = {'a', 0xF0, 0x90, 0x90, 0x80, 'b'};
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, text, 6, 6));
    ASSERT_TRUE(store_change_range(state, TextDocId{1}, Version{1}, Range{{0, 2}, {0, 2}}, (const U8*)"x", 1));
    EXPECT_EQ(store_units(state, TextDocId{1}), 5u);
    U8 out[16];
    U64 n = get_all(state, TextDocId{1}, out, 16);
    ASSERT_EQ(n, 9u);
    EXPECT_EQ(out[0], 'a');
    EXPECT_EQ(out[1], 0xED);
    EXPECT_EQ(out[4], 'x');
    EXPECT_EQ(out[5], 0xED);
    EXPECT_EQ(out[8], 'b');
    check_invariants(state, TextDocId{1});
    arc_state_destroy(state);
}

TEST(ReviewBugs, TreeMidSurrogateInsertKeepsDocument) {
    ArcState* state = fresh();
    const char* line = "a\xF0\x90\x90\x80" "b";
    U64 line_n = 6;
    U64 lines = 1200;
    U64 bytes = lines * line_n + (lines - 1);
    U8* text = scratch(state, bytes);
    U64 o = 0;
    for (U64 i = 0; i < lines; i++) {
        memcpy(text + o, line, line_n);
        o += line_n;
        if (i + 1 < lines) text[o++] = '\n';
    }
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, text, bytes, bytes));
    EXPECT_EQ(store_form(state, TextDocId{1}), DocForm::Tree);
    U64 before = store_units(state, TextDocId{1});
    ASSERT_TRUE(store_change_range(state, TextDocId{1}, Version{1}, Range{{5, 2}, {5, 2}}, (const U8*)"x", 1));
    EXPECT_EQ(store_units(state, TextDocId{1}), before + 1);
    EXPECT_EQ(store_line_count(state, TextDocId{1}), lines);
    EXPECT_EQ(store_offset_at(state, TextDocId{1}, Position{5, 2}), 27);
    check_invariants(state, TextDocId{1});
    arc_state_destroy(state);
}

TEST(ReviewBugs, TreeMidSurrogateHighHalfDeleteKeepsLowHalf) {
    ArcState* state = fresh();
    U64 lines = 1100;
    U64 bytes = lines * 4;
    U8* text = scratch(state, bytes);
    for (U64 i = 0; i < lines; i++) memcpy(text + i * 4, "\xF0\x90\x90\x80", 4);
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, text, bytes, bytes));
    EXPECT_EQ(store_form(state, TextDocId{1}), DocForm::Tree);
    ASSERT_TRUE(store_change_range(state, TextDocId{1}, Version{1}, Range{{0, 0}, {0, 1}}, (const U8*)"", 0));
    EXPECT_EQ(store_units(state, TextDocId{1}), lines * 2 - 1);
    check_invariants(state, TextDocId{1});
    arc_state_destroy(state);
}

TEST(ReviewBugs, PieceTreeMultiLeafReplaceKeepsSuffix) {
    ArcState* state = fresh_cap(64ull * 1024ull * 1024ull);
    U8* doc = scratch(state, 5000);
    memset(doc, 'a', 4999);
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, doc, 4999, 4999));
    for (U32 i = 0; i < 48; i++) {
        ASSERT_TRUE(store_change_range(state, TextDocId{1}, Version{(I32)i + 1}, Range{{0, 10}, {0, 10}}, (const U8*)"0123456789", 10));
    }
    U64 before = store_bytes(state, TextDocId{1});
    U8* prior = scratch(state, before + 4);
    U64 prior_n = get_all(state, TextDocId{1}, prior, before + 4);
    ASSERT_EQ(prior_n, before);
    U8 suffix = prior[205];
    U8* insert = scratch(state, 16 * 65536);
    memset(insert, 'Z', 16 * 65536);
    ASSERT_TRUE(store_change_range(state, TextDocId{1}, Version{100}, Range{{0, 25}, {0, 205}}, insert, 16 * 65536));
    EXPECT_EQ(store_bytes(state, TextDocId{1}), before - 180 + 16 * 65536);
    U8* out = scratch(state, store_bytes(state, TextDocId{1}) + 4);
    U64 n = get_all(state, TextDocId{1}, out, store_bytes(state, TextDocId{1}) + 4);
    EXPECT_EQ(n, store_bytes(state, TextDocId{1}));
    EXPECT_EQ(out[25], 'Z');
    EXPECT_EQ(out[25 + 16 * 65536], suffix);
    check_invariants(state, TextDocId{1});
    arc_state_destroy(state);
}

TEST(ReviewBugs, PieceTreeLargeSameLeafInsertKeepsText) {
    ArcState* state = fresh_cap(32ull * 1024ull * 1024ull);
    U8 doc[6000];
    memset(doc, 'q', 5479);
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, doc, 5479, 5479));
    for (U32 i = 0; i < 20; i++) {
        ASSERT_TRUE(store_change_range(state, TextDocId{1}, Version{(I32)i + 1}, Range{{0, 8}, {0, 8}}, (const U8*)"xy", 2));
    }
    U64 insert_n = 80ull * 65536ull;
    U8* insert = scratch(state, insert_n);
    memset(insert, 'W', insert_n);
    ASSERT_TRUE(store_change_range(state, TextDocId{1}, Version{50}, Range{{0, 20}, {0, 20}}, insert, insert_n));
    EXPECT_EQ(store_bytes(state, TextDocId{1}), 5479 + 40 + insert_n);
    check_invariants(state, TextDocId{1});
    arc_state_destroy(state);
}

TEST(ReviewBugs, ShortRecordSliceBecomesInline) {
    ArcState* state = fresh();
    U8 doc[5000];
    memset(doc, 'm', 4999);
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, doc, 4999, 4999));
    ASSERT_TRUE(store_change_range(state, TextDocId{1}, Version{1}, Range{{0, 100}, {0, 4899}}, (const U8*)"", 0));
    PieceCursor cursor{};
    PieceView view{};
    ASSERT_TRUE(store_piece_first(state, TextDocId{1}, store_version(state, TextDocId{1}), &cursor, &view));
    do {
        if (view.len > 0 && view.len < 10) EXPECT_GT(view.piece.inline_size, 0);
    } while (store_piece_next(state, TextDocId{1}, store_version(state, TextDocId{1}), &cursor, &view));
    check_invariants(state, TextDocId{1});
    arc_state_destroy(state);
}

TEST(ReviewBugs, PagePieceSeekCoversRequestedUnit) {
    ArcState* state = fresh();
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)"Hello\nWorld", 11, 11));
    PieceCursor cursor{};
    PieceView view{};
    ASSERT_TRUE(store_piece_seek(state, TextDocId{1}, Version{0}, 6, &cursor, &view));
    EXPECT_LE(view.unit_offset, 6u);
    EXPECT_GT(view.unit_offset + view.piece.unit_len, 6u);
    arc_state_destroy(state);
}

TEST(ReviewBugs, LineTreeInsertManyNewlinesKeepsLineCount) {
    ArcState* state = fresh();
    U64 lines = 2501;
    U64 bytes = lines * 2 - 1;
    U8* text = scratch(state, bytes);
    for (U64 i = 0; i < lines; i++) {
        text[i * 2] = 'a';
        if (i + 1 < lines) text[i * 2 + 1] = '\n';
    }
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, text, bytes, bytes));
    EXPECT_EQ(store_form(state, TextDocId{1}), DocForm::Tree);
    U8 insert[66];
    memset(insert, '\n', 66);
    ASSERT_TRUE(store_change_range(state, TextDocId{1}, Version{1}, Range{{10, 0}, {10, 0}}, insert, 66));
    U8* out = scratch(state, bytes + 80);
    U64 n = get_all(state, TextDocId{1}, out, bytes + 80);
    EXPECT_EQ(store_line_count(state, TextDocId{1}), scan_lines(out, n));
    check_invariants(state, TextDocId{1});
    arc_state_destroy(state);
}

TEST(ReviewBugs, LineTreeCrossLeafReplaceKeepsLineCount) {
    ArcState* state = fresh();
    U64 lines = 2501;
    U64 bytes = lines * 2 - 1;
    U8* text = scratch(state, bytes);
    for (U64 i = 0; i < lines; i++) {
        text[i * 2] = 'b';
        if (i + 1 < lines) text[i * 2 + 1] = '\n';
    }
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, text, bytes, bytes));
    U8 insert[25];
    memset(insert, '\n', 25);
    ASSERT_TRUE(store_change_range(state, TextDocId{1}, Version{1}, Range{{10, 0}, {40, 0}}, insert, 25));
    U8* out = scratch(state, bytes + 8);
    U64 n = get_all(state, TextDocId{1}, out, bytes + 8);
    EXPECT_EQ(store_line_count(state, TextDocId{1}), scan_lines(out, n));
    Position end = store_position_at(state, TextDocId{1}, (I64)store_units(state, TextDocId{1}));
    EXPECT_EQ((U64)end.line + 1, store_line_count(state, TextDocId{1}));
    check_invariants(state, TextDocId{1});
    arc_state_destroy(state);
}

TEST(ReviewBugs, LineTreeDeleteAcrossThreeLeavesKeepsLineCount) {
    ArcState* state = fresh();
    U64 lines = 2501;
    U64 bytes = lines * 2 - 1;
    U8* text = scratch(state, bytes);
    for (U64 i = 0; i < lines; i++) {
        text[i * 2] = 'c';
        if (i + 1 < lines) text[i * 2 + 1] = '\n';
    }
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, text, bytes, bytes));
    ASSERT_TRUE(store_change_range(state, TextDocId{1}, Version{1}, Range{{20, 0}, {80, 0}}, (const U8*)"MID\n", 4));
    U8* out = scratch(state, bytes + 8);
    U64 n = get_all(state, TextDocId{1}, out, bytes + 8);
    EXPECT_EQ(store_line_count(state, TextDocId{1}), scan_lines(out, n));
    Position end = store_position_at(state, TextDocId{1}, (I64)store_units(state, TextDocId{1}));
    EXPECT_EQ((U64)end.line + 1, scan_lines(out, n));
    check_invariants(state, TextDocId{1});
    arc_state_destroy(state);
}

TEST(ReviewBugs, EolShortCapStillReportsFullEnding) {
    ArcState* state = fresh();
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)"ab\r\ncd", 6, 6));
    U8 out[2] = {0, 0};
    EXPECT_EQ(store_eol(state, TextDocId{1}, 0, out, 1), 2u);
    arc_state_destroy(state);
}

TEST(ReviewBugs, CollectKeepsLiveRecordRefs) {
    ArcState* state = fresh();
    U8 doc[5000];
    memset(doc, 'd', 4999);
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, doc, 4999, 4999));
    ASSERT_TRUE(store_change_range(state, TextDocId{1}, Version{1}, Range{{0, 4998}, {0, 4999}}, (const U8*)"Z", 1));
    store_collect_all(state, TextDocId{1});
    StoreStats stats{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_GT(stats.live_records, 0u);
    EXPECT_EQ(stats.bytes, 4999u);
    check_invariants(state, TextDocId{1});
    arc_state_destroy(state);
}

TEST(ReviewBugs, CollectThenLargeOpenKeepsNewText) {
    ArcState* state = fresh();
    U8 a[60000];
    U8 b[60000];
    U8 c[60000];
    memset(a, 'A', 60000);
    memset(b, 'B', 60000);
    memset(c, 'C', 60000);
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, a, 60000, 60000));
    ASSERT_TRUE(store_change_full(state, TextDocId{1}, Version{1}, b, 60000));
    store_collect_all(state, TextDocId{1});
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{2}, Encoding::Utf16, c, 60000, 60000));
    expect_text(state, TextDocId{1}, c, 60000);
    check_invariants(state, TextDocId{1});
    arc_state_destroy(state);
}

TEST(ReviewBugs, CloseReleasesRecords) {
    ArcState* state = fresh();
    U8 doc[5000];
    memset(doc, 'e', 4999);
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, doc, 4999, 4999));
    ASSERT_TRUE(store_change_range(state, TextDocId{1}, Version{1}, Range{{0, 0}, {0, 0}}, (const U8*)"x", 1));
    ASSERT_TRUE(store_close(state, TextDocId{1}));
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)"new", 3, 3));
    StoreStats stats{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_EQ(stats.live_records, 1u);
    EXPECT_LE(stats.record_count, 2u);
    arc_state_destroy(state);
}

TEST(ReviewBugs, ReopenReleasesPreviousStorage) {
    ArcState* state = fresh();
    U8 doc[5000];
    memset(doc, 'f', 4999);
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, doc, 4999, 4999));
    StoreStats before{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &before));
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{1}, Encoding::Utf16, (const U8*)"again", 5, 5));
    StoreStats after{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &after));
    EXPECT_EQ(after.live_records, 1u);
    EXPECT_LE(after.record_count, before.record_count + 1);
    EXPECT_EQ(after.record_count, before.record_count);
    expect_text(state, TextDocId{1}, (const U8*)"again", 5);
    arc_state_destroy(state);
}

TEST(ReviewBugs, RepeatedReplaceRecyclesRecords) {
    ArcState* state = fresh();
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)"abc", 3, 3));
    for (U32 i = 0; i < 40; i++) {
        ASSERT_TRUE(store_change_full(state, TextDocId{1}, Version{(I32)i + 1}, (const U8*)"xyz", 3));
        store_collect_all(state, TextDocId{1});
    }
    StoreStats stats{};
    ASSERT_TRUE(store_stats(state, TextDocId{1}, &stats));
    EXPECT_EQ(stats.live_records, 1u);
    EXPECT_LT(stats.record_count, 8u);
    arc_state_destroy(state);
}

TEST(ReviewBugs, NoOpEditSharesPageWithoutLosingText) {
    ArcState* state = fresh();
    ASSERT_TRUE(store_open(state, TextDocId{1}, Version{0}, Encoding::Utf16, (const U8*)"hello", 5, 5));
    ASSERT_TRUE(store_change_range(state, TextDocId{1}, Version{1}, Range{{0, 1}, {0, 1}}, (const U8*)"", 0));
    EXPECT_TRUE(store_version_text_eq(state, TextDocId{1}, Version{0}, (const U8*)"hello", 5));
    store_collect(state, TextDocId{1}, Version{0});
    expect_text(state, TextDocId{1}, (const U8*)"hello", 5);
    check_invariants(state, TextDocId{1});
    arc_state_destroy(state);
}

TEST(ReviewBugs, Utf16UnitsStopsAtSliceEnd) {
    U8 buf[2] = {0xF0, 0x90};
    EXPECT_EQ(utf16_units(buf, 1), 1u);
    EXPECT_EQ(utf16_to_byte(buf, 1, 1), 1u);
}

TEST(ReviewBugs, SimdutfScanKeepsUtf16Counts) {
    const U8 ascii[] = "hello";
    EXPECT_EQ(utf16_units(ascii, 5), 5u);
    EXPECT_EQ(utf16_to_byte(ascii, 5, 3), 3u);
    const U8 astral[] = {0xF0, 0x90, 0x90, 0x80};
    EXPECT_EQ(utf16_units(astral, 4), 2u);
    EXPECT_EQ(utf16_to_byte(astral, 4, 1), 0u);
    EXPECT_EQ(utf16_to_byte(astral, 4, 2), 4u);
    const U8 lone[] = {0x61, 0xED, 0xA0, 0x80, 0x62};
    EXPECT_EQ(utf16_units(lone, 5), 3u);
    EXPECT_EQ(utf16_to_byte(lone, 5, 2), 4u);
    U8 out[8];
    EXPECT_EQ(utf8_decode_replace(lone, 5, out, 8), 5u);
    EXPECT_EQ(memcmp(out, lone, 5), 0);
}
