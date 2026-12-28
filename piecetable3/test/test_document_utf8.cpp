#include "test_document_utf8.hpp"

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
