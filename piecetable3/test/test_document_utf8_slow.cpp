#include "test_document_utf8.hpp"

static void fill_repeat(U8* out, U32* n, const U8* seq, U32 seq_n, U32 count) {
    for (U32 i = 0; i < count; i++) {
        memcpy(out + *n, seq, seq_n);
        *n += seq_n;
    }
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
