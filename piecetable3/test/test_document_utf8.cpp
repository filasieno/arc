#include "piecetable3/document.hpp"
#include "line_node.hpp"
#include "segment_record.hpp"
#include "piecetable3/state.hpp"
#include "text_doc.hpp"
#include "text_document_system_store.hpp"

#include <gtest/gtest.h>
#include <string.h>

using namespace piecetable3;

static ArcState* fresh() {
    ArcState* state = arc_state_create();
    EXPECT_NE(state, nullptr);
    return state;
}

static void fill_repeat(U8* out, U32* n, const U8* seq, U32 seq_n, U32 count) {
    for (U32 i = 0; i < count; i++) {
        memcpy(out + *n, seq, seq_n);
        *n += seq_n;
    }
}

static void expect_bytes(ArcState* state, TextDocId id, const U8* want, U32 n) {
    U8 buf[160016];
    U64 got = text_system_get_text(state, id, buf, sizeof(buf));
    EXPECT_EQ(got, n);
    EXPECT_EQ(memcmp(buf, want, n), 0);
}

static void expect_invariants(ArcState* state, TextDocId id) {
    char err[80];
    EXPECT_TRUE(text_system_check_invariants(state, err, 80)) << err;
    EXPECT_TRUE(text_system_tree_check(state, id, err, 80)) << err;
}

static U32 utf8_need_at(const U8* text, U32 i, U32 n) {
    U8 c = text[i];
    if (c < 0x80u) return 1;
    U32 need = 1;
    if ((c & 0xE0u) == 0xC0u) need = 2;
    else if ((c & 0xF0u) == 0xE0u) need = 3;
    else if ((c & 0xF8u) == 0xF0u) need = 4;
    else return 1;
    if (i + need > n) return 1;
    for (U32 k = 1; k < need; k++) {
        if ((text[i + k] & 0xC0u) != 0x80u) return 1;
    }
    U32 units = text_utf16_units(text + i, need);
    if (need == 2 && units != 1) return 1;
    if (need == 3 && units != 1) return 1;
    if (need == 4 && units != 2) return 1;
    return need;
}

static bool slice_starts_on_boundary(const U8* text, U32 n, U32 off) {
    if (off == 0 || off == n) return true;
    U32 i = 0;
    while (i < n) {
        if (i == off) return true;
        if (i > off) return false;
        i += utf8_need_at(text, i, n);
    }
    return off == n;
}

static void expect_line_slices_on_utf8_boundaries(ArcState* state, TextDocId id, const U8* text, U32 n) {
    TextNodeHdl tree = text_system_tree(state, id);
    ASSERT_FALSE(text_node_hdl_is_none(tree));
    U8* raw = segment_record_body(&state->text, tree.v);
    ASSERT_NE(raw, nullptr);
    const LineLink* links = segment_line_vec_leaf_links_c(raw);
    U32 lines = segment_node_count(raw);
    U32 cursor = 0;
    for (U32 li = 0; li < lines; li++) {
        LineRopeId rope = line_link_rope(links[li]);
        U32 size = line_link_size(links[li]);
        if (rope.v != 0 && size != 0) {
            SliceLink slices[4096];
            U32 count = line_rope_collect(&state->text, rope, slices, 4096);
            EXPECT_LE(count, 4096u);
            for (U32 s = 0; s < count && s < 4096u; s++) {
                EXPECT_TRUE(slice_starts_on_boundary(text, n, slices[s].off)) << "slice " << s << " off " << slices[s].off;
                EXPECT_TRUE(slice_starts_on_boundary(text, n, slices[s].off + slices[s].size)) << "slice end " << s;
            }
        }
        cursor += size;
        U8 eol = line_link_eol(links[li]);
        if (eol == LineEolLf || eol == LineEolCr) cursor += 1u;
        if (eol == LineEolCrLf) cursor += 2u;
    }
    EXPECT_EQ(cursor, n);
}

static void expect_pos(ArcState* state, TextDocId id, I64 line, I64 character) {
    I64 off = text_system_offset_at(state, id, TextPos{line, character});
    EXPECT_EQ(off, text_system_offset_at(state, id, TextPos{line, 0}) + character);
    TextPos p = text_system_position_at(state, id, off);
    EXPECT_EQ(p.line, line);
    EXPECT_EQ(p.character, character);
}

TEST(DocumentUtf8, AsciiLineOf10000Chars) {
    ArcState* state = fresh();
    U8 text[10000];
    memset(text, 'a', sizeof(text));
    TextDocId id = text_system_open(state, text, sizeof(text), 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_line_count(state, id), 1u);
    EXPECT_EQ(text_system_units(state, id), 10000u);
    EXPECT_EQ(text_system_bytes(state, id), 10000u);
    expect_pos(state, id, 0, 0);
    expect_pos(state, id, 0, 1);
    expect_pos(state, id, 0, 15);
    expect_pos(state, id, 0, 16);
    expect_pos(state, id, 0, 5000);
    expect_pos(state, id, 0, 9999);
    expect_pos(state, id, 0, 10000);
    expect_line_slices_on_utf8_boundaries(state, id, text, sizeof(text));
    expect_invariants(state, id);
    expect_bytes(state, id, text, sizeof(text));
    arc_state_destroy(state);
}

TEST(DocumentUtf8, TwoByteLineOf10000Chars) {
    ArcState* state = fresh();
    const U8 seq[] = {0xC3u, 0xA9u};
    U8 text[20000];
    U32 n = 0;
    fill_repeat(text, &n, seq, 2, 10000);
    EXPECT_EQ(text_utf16_units(text, n), 10000u);
    TextDocId id = text_system_open(state, text, n, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 10000u);
    EXPECT_EQ(text_system_bytes(state, id), 20000u);
    expect_pos(state, id, 0, 0);
    expect_pos(state, id, 0, 1);
    expect_pos(state, id, 0, 8);
    expect_pos(state, id, 0, 5000);
    expect_pos(state, id, 0, 9999);
    expect_pos(state, id, 0, 10000);
    expect_line_slices_on_utf8_boundaries(state, id, text, n);
    expect_invariants(state, id);
    expect_bytes(state, id, text, n);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, ThreeByteLineOf10000Chars) {
    ArcState* state = fresh();
    const U8 seq[] = {0xE2u, 0x82u, 0xACu};
    U8 text[30000];
    U32 n = 0;
    fill_repeat(text, &n, seq, 3, 10000);
    EXPECT_EQ(text_utf16_units(text, n), 10000u);
    TextDocId id = text_system_open(state, text, n, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 10000u);
    EXPECT_EQ(text_system_bytes(state, id), 30000u);
    expect_pos(state, id, 0, 0);
    expect_pos(state, id, 0, 1);
    expect_pos(state, id, 0, 5);
    expect_pos(state, id, 0, 9999);
    expect_pos(state, id, 0, 10000);
    expect_line_slices_on_utf8_boundaries(state, id, text, n);
    expect_invariants(state, id);
    expect_bytes(state, id, text, n);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, FourByteLineOf10000Chars) {
    ArcState* state = fresh();
    const U8 seq[] = {0xF0u, 0x9Fu, 0x98u, 0x80u};
    U8 text[40000];
    U32 n = 0;
    fill_repeat(text, &n, seq, 4, 10000);
    EXPECT_EQ(text_utf16_units(text, n), 20000u);
    TextDocId id = text_system_open(state, text, n, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 20000u);
    EXPECT_EQ(text_system_bytes(state, id), 40000u);
    expect_pos(state, id, 0, 0);
    expect_pos(state, id, 0, 1);
    expect_pos(state, id, 0, 2);
    expect_pos(state, id, 0, 3);
    expect_pos(state, id, 0, 4);
    expect_pos(state, id, 0, 19999);
    expect_pos(state, id, 0, 20000);
    expect_line_slices_on_utf8_boundaries(state, id, text, n);
    expect_invariants(state, id);
    expect_bytes(state, id, text, n);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, MixedEncodingsOnOneLongLine) {
    ArcState* state = fresh();
    U8 text[10000];
    U32 n = 0;
    const U8 two[] = {0xC3u, 0xA9u};
    const U8 three[] = {0xE2u, 0x82u, 0xACu};
    const U8 four[] = {0xF0u, 0x9Fu, 0x98u, 0x80u};
    while (n + 10u <= 10000u) {
        text[n++] = (U8)'A';
        fill_repeat(text, &n, two, 2, 1);
        fill_repeat(text, &n, three, 3, 1);
        fill_repeat(text, &n, four, 4, 1);
    }
    while (n < 10000u) text[n++] = (U8)'Z';
    U32 units = text_utf16_units(text, n);
    TextDocId id = text_system_open(state, text, n, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), units);
    expect_pos(state, id, 0, 0);
    expect_pos(state, id, 0, 1);
    expect_pos(state, id, 0, 2);
    expect_pos(state, id, 0, 3);
    expect_pos(state, id, 0, 4);
    expect_pos(state, id, 0, 5);
    expect_pos(state, id, 0, (I64)units);
    expect_line_slices_on_utf8_boundaries(state, id, text, n);
    expect_invariants(state, id);
    expect_bytes(state, id, text, n);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, BoundaryCodePointsUtf16Positions) {
    ArcState* state = fresh();
    const U8 text[] = {
        0x7Fu,
        0xC2u, 0x80u,
        0xDFu, 0xBFu,
        0xE0u, 0xA0u, 0x80u,
        0xEDu, 0x9Fu, 0xBFu,
        0xEEu, 0x80u, 0x80u,
        0xEFu, 0xBFu, 0xBFu,
        0xF0u, 0x90u, 0x80u, 0x80u,
        0xF4u, 0x8Fu, 0xBFu, 0xBFu
    };
    EXPECT_EQ(text_utf16_units(text, sizeof(text)), 11u);
    TextDocId id = text_system_open(state, text, sizeof(text), 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 11u);
    for (I64 u = 0; u <= 11; u++) expect_pos(state, id, 0, u);
    expect_line_slices_on_utf8_boundaries(state, id, text, sizeof(text));
    expect_invariants(state, id);
    expect_bytes(state, id, text, sizeof(text));
    arc_state_destroy(state);
}

TEST(DocumentUtf8, PositionAtEveryUnitOnShortMixedLine) {
    ArcState* state = fresh();
    const U8 text[] = {
        (U8)'A',
        0xC3u, 0xA9u,
        0xE2u, 0x82u, 0xACu,
        0xF0u, 0x9Fu, 0x98u, 0x80u,
        (U8)'B'
    };
    EXPECT_EQ(text_utf16_units(text, sizeof(text)), 6u);
    TextDocId id = text_system_open(state, text, sizeof(text), 0);
    ASSERT_FALSE(text_doc_is_none(id));
    for (I64 u = 0; u <= 6; u++) expect_pos(state, id, 0, u);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, InsertAtTwoByteBoundary) {
    ArcState* state = fresh();
    const U8 text[] = {0xC3u, 0xA9u, 0xC3u, 0xA9u};
    TextDocId id = text_system_open(state, text, 4, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 1, 0, 1}, (const U8*)"X", 1, 1));
    const U8 want[] = {0xC3u, 0xA9u, (U8)'X', 0xC3u, 0xA9u};
    expect_bytes(state, id, want, 5);
    EXPECT_EQ(text_system_units(state, id), 3u);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, InsertAtThreeByteBoundary) {
    ArcState* state = fresh();
    const U8 text[] = {0xE2u, 0x82u, 0xACu, 0xE2u, 0x82u, 0xACu};
    TextDocId id = text_system_open(state, text, 6, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 1, 0, 1}, (const U8*)"Y", 1, 1));
    const U8 want[] = {0xE2u, 0x82u, 0xACu, (U8)'Y', 0xE2u, 0x82u, 0xACu};
    expect_bytes(state, id, want, 7);
    EXPECT_EQ(text_system_units(state, id), 3u);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, InsertAtFourByteBoundary) {
    ArcState* state = fresh();
    const U8 text[] = {0xF0u, 0x9Fu, 0x98u, 0x80u, 0xF0u, 0x9Fu, 0x98u, 0x80u};
    TextDocId id = text_system_open(state, text, 8, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 2, 0, 2}, (const U8*)"Z", 1, 1));
    const U8 want[] = {0xF0u, 0x9Fu, 0x98u, 0x80u, (U8)'Z', 0xF0u, 0x9Fu, 0x98u, 0x80u};
    expect_bytes(state, id, want, 9);
    EXPECT_EQ(text_system_units(state, id), 5u);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, InsertAtSurrogatePairInteriorSplitsWtf8) {
    ArcState* state = fresh();
    const U8 text[] = {0xF0u, 0x9Fu, 0x98u, 0x80u, (U8)'A'};
    TextDocId id = text_system_open(state, text, 5, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_offset_at(state, id, TextPos{0, 1}), 1);
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 1, 0, 1}, (const U8*)"Q", 1, 1));
    const U8 want[] = {0xEDu, 0xA0u, 0xBDu, (U8)'Q', 0xEDu, 0xB8u, 0x80u, (U8)'A'};
    expect_bytes(state, id, want, 8);
    EXPECT_EQ(text_system_units(state, id), 4u);
    expect_pos(state, id, 0, 1);
    expect_pos(state, id, 0, 2);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, DeleteLowSurrogateKeepsHighWtf8) {
    ArcState* state = fresh();
    const U8 text[] = {(U8)'A', 0xF0u, 0x9Fu, 0x98u, 0x80u, (U8)'B'};
    TextDocId id = text_system_open(state, text, 6, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 2, 0, 3}, (const U8*)"", 0, 1));
    const U8 want[] = {(U8)'A', 0xEDu, 0xA0u, 0xBDu, (U8)'B'};
    expect_bytes(state, id, want, 5);
    EXPECT_EQ(text_system_units(state, id), 3u);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, DeleteHighSurrogateKeepsLowWtf8) {
    ArcState* state = fresh();
    const U8 text[] = {(U8)'A', 0xF0u, 0x9Fu, 0x98u, 0x80u, (U8)'B'};
    TextDocId id = text_system_open(state, text, 6, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 1, 0, 2}, (const U8*)"", 0, 1));
    const U8 want[] = {(U8)'A', 0xEDu, 0xB8u, 0x80u, (U8)'B'};
    expect_bytes(state, id, want, 5);
    EXPECT_EQ(text_system_units(state, id), 3u);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, DeleteTwoByteCharacter) {
    ArcState* state = fresh();
    const U8 text[] = {(U8)'A', 0xC3u, 0xA9u, (U8)'B'};
    TextDocId id = text_system_open(state, text, 4, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 1, 0, 2}, (const U8*)"", 0, 1));
    expect_bytes(state, id, (const U8*)"AB", 2);
    EXPECT_EQ(text_system_units(state, id), 2u);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, DeleteThreeByteCharacter) {
    ArcState* state = fresh();
    const U8 text[] = {(U8)'A', 0xE2u, 0x82u, 0xACu, (U8)'B'};
    TextDocId id = text_system_open(state, text, 5, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 1, 0, 2}, (const U8*)"", 0, 1));
    expect_bytes(state, id, (const U8*)"AB", 2);
    EXPECT_EQ(text_system_units(state, id), 2u);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, DeleteFourByteCharacter) {
    ArcState* state = fresh();
    const U8 text[] = {(U8)'A', 0xF0u, 0x9Fu, 0x98u, 0x80u, (U8)'B'};
    TextDocId id = text_system_open(state, text, 6, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 1, 0, 3}, (const U8*)"", 0, 1));
    expect_bytes(state, id, (const U8*)"AB", 2);
    EXPECT_EQ(text_system_units(state, id), 2u);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, GetRangeReadsUtf8Span) {
    ArcState* state = fresh();
    const U8 text[] = {(U8)'A', 0xC3u, 0xA9u, 0xE2u, 0x82u, 0xACu, 0xF0u, 0x9Fu, 0x98u, 0x80u, (U8)'B'};
    TextDocId id = text_system_open(state, text, 11, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    U8 buf[16];
    EXPECT_EQ(text_system_get_range(state, id, TextRange{0, 1, 0, 5}, buf, sizeof(buf)), 9u);
    EXPECT_EQ(buf[0], 0xC3u);
    EXPECT_EQ(buf[2], 0xE2u);
    EXPECT_EQ(buf[5], 0xF0u);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, GetRangeAtSurrogateInteriorEmitsWtf8) {
    ArcState* state = fresh();
    const U8 text[] = {(U8)'A', 0xF0u, 0x9Fu, 0x98u, 0x80u, (U8)'B'};
    TextDocId id = text_system_open(state, text, 6, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    U8 buf[8];
    U64 n = text_system_get_range(state, id, TextRange{0, 2, 0, 3}, buf, sizeof(buf));
    EXPECT_EQ(n, 3u);
    EXPECT_EQ(buf[0], 0xEDu);
    EXPECT_EQ(buf[1], 0xB8u);
    EXPECT_EQ(buf[2], 0x80u);
    n = text_system_get_range(state, id, TextRange{0, 1, 0, 2}, buf, sizeof(buf));
    EXPECT_EQ(n, 3u);
    EXPECT_EQ(buf[0], 0xEDu);
    EXPECT_EQ(buf[1], 0xA0u);
    EXPECT_EQ(buf[2], 0xBDu);
    n = text_system_get_range(state, id, TextRange{0, 1, 0, 3}, buf, sizeof(buf));
    EXPECT_EQ(n, 4u);
    EXPECT_EQ(buf[0], 0xF0u);
    EXPECT_EQ(buf[3], 0x80u);
    n = text_system_get_range(state, id, TextRange{0, 2, 0, 4}, buf, sizeof(buf));
    EXPECT_EQ(n, 4u);
    EXPECT_EQ(buf[0], 0xEDu);
    EXPECT_EQ(buf[1], 0xB8u);
    EXPECT_EQ(buf[2], 0x80u);
    EXPECT_EQ(buf[3], (U8)'B');
    n = text_system_get_range(state, id, TextRange{0, 0, 0, 2}, buf, sizeof(buf));
    EXPECT_EQ(n, 4u);
    EXPECT_EQ(buf[0], (U8)'A');
    EXPECT_EQ(buf[1], 0xEDu);
    EXPECT_EQ(buf[2], 0xA0u);
    EXPECT_EQ(buf[3], 0xBDu);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, ReplaceHighSurrogateUnitWithAscii) {
    ArcState* state = fresh();
    const U8 text[] = {(U8)'A', 0xF0u, 0x9Fu, 0x98u, 0x80u, (U8)'B'};
    TextDocId id = text_system_open(state, text, 6, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 1, 0, 2}, (const U8*)"Q", 1, 1));
    const U8 want[] = {(U8)'A', (U8)'Q', 0xEDu, 0xB8u, 0x80u, (U8)'B'};
    expect_bytes(state, id, want, 6);
    EXPECT_EQ(text_system_units(state, id), 4u);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, InsertAtSurrogateInteriorOnSecondLine) {
    ArcState* state = fresh();
    const U8 text[] = {(U8)'A', (U8)'\n', 0xF0u, 0x9Fu, 0x98u, 0x80u, (U8)'B'};
    TextDocId id = text_system_open(state, text, 7, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_offset_at(state, id, TextPos{1, 1}), 3);
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{1, 1, 1, 1}, (const U8*)"Q", 1, 1));
    const U8 want[] = {(U8)'A', (U8)'\n', 0xEDu, 0xA0u, 0xBDu, (U8)'Q', 0xEDu, 0xB8u, 0x80u, (U8)'B'};
    expect_bytes(state, id, want, 10);
    EXPECT_EQ(text_system_units(state, id), 6u);
    expect_pos(state, id, 1, 1);
    expect_pos(state, id, 1, 2);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, GetRangeKeepsStoredWtf8AndInvalidBytes) {
    ArcState* state = fresh();
    const U8 text[] = {0xEDu, 0xA0u, 0xBDu, 0xC3u, (U8)'Z'};
    TextDocId id = text_system_open(state, text, 5, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 3u);
    U8 buf[8];
    EXPECT_EQ(text_system_get_range(state, id, TextRange{0, 0, 0, 1}, buf, sizeof(buf)), 3u);
    EXPECT_EQ(buf[0], 0xEDu);
    EXPECT_EQ(buf[1], 0xA0u);
    EXPECT_EQ(buf[2], 0xBDu);
    EXPECT_EQ(text_system_get_range(state, id, TextRange{0, 1, 0, 3}, buf, sizeof(buf)), 2u);
    EXPECT_EQ(buf[0], 0xC3u);
    EXPECT_EQ(buf[1], (U8)'Z');
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, GetRangeAcrossLinesUsesUtf16Units) {
    ArcState* state = fresh();
    const U8 text[] = {0xC3u, 0xA9u, (U8)'\n', 0xF0u, 0x9Fu, 0x98u, 0x80u};
    TextDocId id = text_system_open(state, text, 7, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    U8 buf[8];
    EXPECT_EQ(text_system_get_range(state, id, TextRange{0, 0, 1, 1}, buf, sizeof(buf)), 6u);
    EXPECT_EQ(buf[0], 0xC3u);
    EXPECT_EQ(buf[2], (U8)'\n');
    EXPECT_EQ(buf[3], 0xEDu);
    EXPECT_EQ(buf[4], 0xA0u);
    EXPECT_EQ(buf[5], 0xBDu);
    EXPECT_EQ(text_system_get_range(state, id, TextRange{1, 1, 1, 2}, buf, sizeof(buf)), 3u);
    EXPECT_EQ(buf[0], 0xEDu);
    EXPECT_EQ(buf[1], 0xB8u);
    EXPECT_EQ(buf[2], 0x80u);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, GetRangeOfInvalidUtf8KeepsOriginalBytes) {
    ArcState* state = fresh();
    const U8 text[] = {0x80u, 0xC0u, 0x80u, 0xE0u, 0x80u, 0x80u, 0xF0u, 0x80u, 0x80u, 0x80u, 0xFFu, 0xC3u};
    EXPECT_EQ(text_utf16_units(text, sizeof(text)), (U32)sizeof(text));
    TextDocId id = text_system_open(state, text, sizeof(text), 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), (U32)sizeof(text));
    U8 buf[16];
    EXPECT_EQ(text_system_get_range(state, id, TextRange{0, 0, 0, (I64)sizeof(text)}, buf, sizeof(buf)), sizeof(text));
    EXPECT_EQ(memcmp(buf, text, sizeof(text)), 0);
    for (I64 u = 0; u < (I64)sizeof(text); u++) {
        EXPECT_EQ(text_system_get_range(state, id, TextRange{0, u, 0, u + 1}, buf, sizeof(buf)), 1u);
        EXPECT_EQ(buf[0], text[u]);
        expect_pos(state, id, 0, u);
    }
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, GetRangeNullBufferReturnsUtf16SpanLength) {
    ArcState* state = fresh();
    const U8 text[] = {(U8)'A', 0xC3u, 0xA9u, 0xF0u, 0x9Fu, 0x98u, 0x80u};
    TextDocId id = text_system_open(state, text, sizeof(text), 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_get_range(state, id, TextRange{0, 0, 0, 4}, nullptr, 0), 7u);
    EXPECT_EQ(text_system_get_range(state, id, TextRange{0, 2, 0, 3}, nullptr, 0), 3u);
    EXPECT_EQ(text_system_get_range(state, id, TextRange{0, 1, 0, 1}, nullptr, 0), 0u);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, InsertAfterTruncatedLeadByte) {
    ArcState* state = fresh();
    const U8 text[] = {(U8)'A', 0xC3u};
    TextDocId id = text_system_open(state, text, 2, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 1, 0, 1}, (const U8*)"X", 1, 1));
    const U8 want[] = {(U8)'A', (U8)'X', 0xC3u};
    expect_bytes(state, id, want, 3);
    EXPECT_EQ(text_system_units(state, id), 3u);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, TruncatedTwoByteCountsLeadByte) {
    ArcState* state = fresh();
    const U8 text[] = {(U8)'A', 0xC3u};
    EXPECT_EQ(text_utf16_units(text, 2), 2u);
    TextDocId id = text_system_open(state, text, 2, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 2u);
    expect_pos(state, id, 0, 1);
    expect_pos(state, id, 0, 2);
    expect_invariants(state, id);
    expect_bytes(state, id, text, 2);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, TruncatedThreeByteCountsLeadByte) {
    ArcState* state = fresh();
    const U8 text[] = {0xE2u, 0x82u};
    EXPECT_EQ(text_utf16_units(text, 2), 2u);
    TextDocId id = text_system_open(state, text, 2, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 2u);
    expect_pos(state, id, 0, 1);
    expect_pos(state, id, 0, 2);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, TruncatedFourByteCountsLeadByte) {
    ArcState* state = fresh();
    const U8 text[] = {0xF0u, 0x9Fu, 0x98u};
    EXPECT_EQ(text_utf16_units(text, 3), 3u);
    TextDocId id = text_system_open(state, text, 3, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 3u);
    expect_pos(state, id, 0, 1);
    expect_pos(state, id, 0, 3);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, LoneContinuationByteIsOneUnit) {
    ArcState* state = fresh();
    const U8 text[] = {0x80u, (U8)'A'};
    EXPECT_EQ(text_utf16_units(text, 2), 2u);
    TextDocId id = text_system_open(state, text, 2, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 2u);
    expect_pos(state, id, 0, 1);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, OverlongTwoByteIsRejectedAsUnits) {
    ArcState* state = fresh();
    const U8 text[] = {0xC0u, 0x80u};
    EXPECT_EQ(text_utf16_units(text, 2), 2u);
    TextDocId id = text_system_open(state, text, 2, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 2u);
    expect_pos(state, id, 0, 1);
    expect_pos(state, id, 0, 2);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, OverlongThreeByteIsRejectedAsUnits) {
    ArcState* state = fresh();
    const U8 text[] = {0xE0u, 0x80u, 0x80u};
    EXPECT_EQ(text_utf16_units(text, 3), 3u);
    TextDocId id = text_system_open(state, text, 3, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 3u);
    expect_pos(state, id, 0, 2);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, OverlongFourByteIsRejectedAsUnits) {
    ArcState* state = fresh();
    const U8 text[] = {0xF0u, 0x80u, 0x80u, 0x80u};
    EXPECT_EQ(text_utf16_units(text, 4), 4u);
    TextDocId id = text_system_open(state, text, 4, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 4u);
    expect_pos(state, id, 0, 3);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, Cesu8SurrogateIsOneUnit) {
    ArcState* state = fresh();
    const U8 text[] = {0xEDu, 0xA0u, 0x80u};
    EXPECT_EQ(text_utf16_units(text, 3), 1u);
    TextDocId id = text_system_open(state, text, 3, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 1u);
    expect_pos(state, id, 0, 1);
    expect_invariants(state, id);
    expect_bytes(state, id, text, 3);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, Wtf8LowSurrogateIsOneUnit) {
    ArcState* state = fresh();
    const U8 text[] = {0xEDu, 0xB0u, 0x80u};
    EXPECT_EQ(text_utf16_units(text, 3), 1u);
    TextDocId id = text_system_open(state, text, 3, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 1u);
    expect_pos(state, id, 0, 1);
    expect_invariants(state, id);
    expect_bytes(state, id, text, 3);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, CodePointAboveMaxIsRejectedAsUnits) {
    ArcState* state = fresh();
    const U8 text[] = {0xF4u, 0x90u, 0x80u, 0x80u};
    EXPECT_EQ(text_utf16_units(text, 4), 4u);
    TextDocId id = text_system_open(state, text, 4, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 4u);
    expect_pos(state, id, 0, 4);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, InvalidLeadF5IsOneUnit) {
    ArcState* state = fresh();
    const U8 text[] = {0xF5u, (U8)'A'};
    EXPECT_EQ(text_utf16_units(text, 2), 2u);
    TextDocId id = text_system_open(state, text, 2, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 2u);
    expect_pos(state, id, 0, 1);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, InvalidLeadFfIsOneUnit) {
    ArcState* state = fresh();
    const U8 text[] = {0xFFu, 0x80u};
    EXPECT_EQ(text_utf16_units(text, 2), 2u);
    TextDocId id = text_system_open(state, text, 2, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 2u);
    expect_pos(state, id, 0, 1);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, InvalidContinuationInsideTwoByte) {
    ArcState* state = fresh();
    const U8 text[] = {0xC3u, 0x28u};
    EXPECT_EQ(text_utf16_units(text, 2), 2u);
    TextDocId id = text_system_open(state, text, 2, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 2u);
    expect_pos(state, id, 0, 1);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, InvalidContinuationInsideThreeByte) {
    ArcState* state = fresh();
    const U8 text[] = {0xE2u, 0x28u, 0xA1u};
    EXPECT_EQ(text_utf16_units(text, 3), 3u);
    TextDocId id = text_system_open(state, text, 3, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 3u);
    expect_pos(state, id, 0, 2);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, InvalidContinuationInsideFourByte) {
    ArcState* state = fresh();
    const U8 text[] = {0xF0u, 0x9Fu, 0x28u, 0x80u};
    EXPECT_EQ(text_utf16_units(text, 4), 4u);
    TextDocId id = text_system_open(state, text, 4, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 4u);
    expect_pos(state, id, 0, 2);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, CrLfAroundUtf8Line) {
    ArcState* state = fresh();
    const U8 text[] = {0xC3u, 0xA9u, (U8)'\r', (U8)'\n', 0xE2u, 0x82u, 0xACu};
    TextDocId id = text_system_open(state, text, 7, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_line_count(state, id), 2u);
    EXPECT_EQ(text_system_units(state, id), 4u);
    EXPECT_EQ(text_system_offset_at(state, id, TextPos{1, 0}), 3);
    EXPECT_EQ(text_system_offset_at(state, id, TextPos{1, 1}), 4);
    U8 eol[2];
    EXPECT_EQ(text_system_eol(state, id, 0, eol, 2), 2u);
    expect_pos(state, id, 0, 1);
    expect_pos(state, id, 1, 0);
    expect_pos(state, id, 1, 1);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, LfAroundUtf8Line) {
    ArcState* state = fresh();
    const U8 text[] = {0xF0u, 0x9Fu, 0x98u, 0x80u, (U8)'\n', 0xC3u, 0xA9u};
    TextDocId id = text_system_open(state, text, 7, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_line_count(state, id), 2u);
    EXPECT_EQ(text_system_units(state, id), 4u);
    expect_pos(state, id, 0, 1);
    expect_pos(state, id, 0, 2);
    EXPECT_EQ(text_system_offset_at(state, id, TextPos{1, 0}), 3);
    expect_pos(state, id, 1, 1);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, CrAroundUtf8Line) {
    ArcState* state = fresh();
    const U8 text[] = {0xE2u, 0x82u, 0xACu, (U8)'\r', 0xC3u, 0xA9u};
    TextDocId id = text_system_open(state, text, 6, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_line_count(state, id), 2u);
    EXPECT_EQ(text_system_units(state, id), 3u);
    expect_pos(state, id, 0, 1);
    EXPECT_EQ(text_system_offset_at(state, id, TextPos{1, 0}), 2);
    expect_pos(state, id, 1, 1);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, SixteenLongAsciiLines) {
    ArcState* state = fresh();
    U8 text[16 * 10000 + 15];
    U32 n = 0;
    for (U32 line = 0; line < 16u; line++) {
        memset(text + n, (U8)('a' + line), 10000);
        n += 10000;
        if (line + 1u < 16u) text[n++] = (U8)'\n';
    }
    TextDocId id = text_system_open(state, text, n, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_line_count(state, id), 16u);
    EXPECT_EQ(text_system_units(state, id), 160000u + 15u);
    EXPECT_EQ(text_system_offset_at(state, id, TextPos{15, 10000}), (I64)(160000u + 15u));
    TextPos p = text_system_position_at(state, id, 10001);
    EXPECT_EQ(p.line, 1);
    EXPECT_EQ(p.character, 0);
    expect_pos(state, id, 0, 16);
    expect_pos(state, id, 8, 5000);
    expect_line_slices_on_utf8_boundaries(state, id, text, n);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, ReplaceSpanOnLongUtf8Line) {
    ArcState* state = fresh();
    const U8 seq[] = {0xC3u, 0xA9u};
    U8 text[20000];
    U32 n = 0;
    fill_repeat(text, &n, seq, 2, 10000);
    TextDocId id = text_system_open(state, text, n, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 10, 0, 20}, (const U8*)"XYZ", 3, 1));
    EXPECT_EQ(text_system_units(state, id), 9993u);
    EXPECT_EQ(text_system_bytes(state, id), 19983u);
    U8 buf[8];
    EXPECT_EQ(text_system_get_range(state, id, TextRange{0, 10, 0, 13}, buf, sizeof(buf)), 3u);
    EXPECT_EQ(buf[0], (U8)'X');
    EXPECT_EQ(buf[2], (U8)'Z');
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, InsertIntoLongFourByteLine) {
    ArcState* state = fresh();
    const U8 seq[] = {0xF0u, 0x9Fu, 0x98u, 0x80u};
    U8 text[40000];
    U32 n = 0;
    fill_repeat(text, &n, seq, 4, 10000);
    TextDocId id = text_system_open(state, text, n, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 2, 0, 2}, (const U8*)"Q", 1, 1));
    EXPECT_EQ(text_system_units(state, id), 20001u);
    EXPECT_EQ(text_system_bytes(state, id), 40001u);
    U8 buf[8];
    EXPECT_EQ(text_system_get_range(state, id, TextRange{0, 2, 0, 3}, buf, sizeof(buf)), 1u);
    EXPECT_EQ(buf[0], (U8)'Q');
    expect_pos(state, id, 0, 2);
    expect_pos(state, id, 0, 3);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, InsertIntoLongFourByteLineAtSurrogateInterior) {
    ArcState* state = fresh();
    const U8 seq[] = {0xF0u, 0x9Fu, 0x98u, 0x80u};
    U8 text[40000];
    U32 n = 0;
    fill_repeat(text, &n, seq, 4, 10000);
    TextDocId id = text_system_open(state, text, n, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 1, 0, 1}, (const U8*)"Q", 1, 1));
    EXPECT_EQ(text_system_units(state, id), 20001u);
    EXPECT_EQ(text_system_bytes(state, id), 40003u);
    U8 got[8];
    EXPECT_EQ(text_system_get_range(state, id, TextRange{0, 0, 0, 3}, got, sizeof(got)), 7u);
    EXPECT_EQ(got[0], 0xEDu);
    EXPECT_EQ(got[3], (U8)'Q');
    EXPECT_EQ(got[4], 0xEDu);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, DeleteSpanOnLongThreeByteLine) {
    ArcState* state = fresh();
    const U8 seq[] = {0xE2u, 0x82u, 0xACu};
    U8 text[30000];
    U32 n = 0;
    fill_repeat(text, &n, seq, 3, 10000);
    TextDocId id = text_system_open(state, text, n, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 100, 0, 200}, (const U8*)"", 0, 1));
    EXPECT_EQ(text_system_units(state, id), 9900u);
    EXPECT_EQ(text_system_bytes(state, id), 29700u);
    expect_pos(state, id, 0, 100);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, SingleDocManyUtf8Edits) {
    ArcState* state = fresh();
    const U8 open[] = {(U8)'A', 0xC3u, 0xA9u, 0xE2u, 0x82u, 0xACu, 0xF0u, 0x9Fu, 0x98u, 0x80u, (U8)'Z'};
    TextDocId id = text_system_open(state, open, sizeof(open), 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 6u);
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 1, 0, 1}, (const U8*)"\xC2\xA0", 2, 1));
    EXPECT_EQ(text_system_units(state, id), 7u);
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 3, 0, 4}, (const U8*)"\xF0\x9F\x98\x81", 4, 2));
    EXPECT_EQ(text_system_units(state, id), 8u);
    ASSERT_TRUE(text_system_change_range(state, id, TextRange{0, 5, 0, 7}, (const U8*)"", 0, 3));
    EXPECT_EQ(text_system_units(state, id), 6u);
    const U8 want[] = {(U8)'A', 0xC2u, 0xA0u, 0xC3u, 0xA9u, 0xF0u, 0x9Fu, 0x98u, 0x81u, (U8)'Z'};
    expect_bytes(state, id, want, 10);
    for (I64 u = 0; u <= 6; u++) expect_pos(state, id, 0, u);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, PositionRoundTripOnMixedLongLine) {
    ArcState* state = fresh();
    U8 text[10000];
    U32 n = 0;
    const U8 four[] = {0xF0u, 0x9Fu, 0x98u, 0x80u};
    while (n + 5u <= 10000u) {
        text[n++] = (U8)'Q';
        fill_repeat(text, &n, four, 4, 1);
    }
    while (n < 10000u) text[n++] = (U8)'R';
    TextDocId id = text_system_open(state, text, n, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    U32 units = text_system_units(state, id);
    EXPECT_EQ(units, text_utf16_units(text, n));
    const U32 samples[] = {0, 1, 2, 3, 4, 5, 16, 17, 100, 101, units / 2u, units - 1u, units};
    for (U32 i = 0; i < sizeof(samples) / sizeof(samples[0]); i++) {
        if (samples[i] > units) continue;
        expect_pos(state, id, 0, (I64)samples[i]);
    }
    expect_line_slices_on_utf8_boundaries(state, id, text, n);
    expect_invariants(state, id);
    arc_state_destroy(state);
}

TEST(DocumentUtf8, InvalidBytesOnLongLineKeepOneUnitEach) {
    ArcState* state = fresh();
    U8 text[10000];
    for (U32 i = 0; i < 10000u; i++) text[i] = (U8)(0x80u + (i % 16u));
    EXPECT_EQ(text_utf16_units(text, 10000), 10000u);
    TextDocId id = text_system_open(state, text, 10000, 0);
    ASSERT_FALSE(text_doc_is_none(id));
    EXPECT_EQ(text_system_units(state, id), 10000u);
    expect_pos(state, id, 0, 0);
    expect_pos(state, id, 0, 1);
    expect_pos(state, id, 0, 16);
    expect_pos(state, id, 0, 9999);
    expect_pos(state, id, 0, 10000);
    expect_invariants(state, id);
    expect_bytes(state, id, text, 10000);
    arc_state_destroy(state);
}
