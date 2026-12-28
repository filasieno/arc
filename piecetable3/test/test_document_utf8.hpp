#pragma once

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
