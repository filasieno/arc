#include "textdoc/invariants.hpp"
#include "textdoc/utf8.hpp"

#include <stdio.h>
#include <string.h>

namespace textdoc {

static bool fail(char* err, U64 err_cap, const char* msg) {
    if (err && err_cap) {
        U64 n = strlen(msg);
        if (n >= err_cap) n = err_cap - 1;
        memcpy(err, msg, n);
        err[n] = 0;
    }
    return false;
}

static void scan_text(const U8* text, U64 n, U64* units, U64* lines, U64* lf, U64* cr, U64* crlf, U64* max_line) {
    *units = 0;
    *lines = 1;
    *lf = 0;
    *cr = 0;
    *crlf = 0;
    *max_line = 0;
    U64 content = 0;
    U64 i = 0;
    while (i < n) {
        if (text[i] == '\r' || text[i] == '\n') {
            if (content > *max_line) *max_line = content;
            content = 0;
            (*lines)++;
            if (text[i] == '\r' && i + 1 < n && text[i + 1] == '\n') {
                (*crlf)++;
                *units += 2;
                i += 2;
            } else if (text[i] == '\r') {
                (*cr)++;
                *units += 1;
                i += 1;
            } else {
                (*lf)++;
                *units += 1;
                i += 1;
            }
        } else {
            U32 w = utf8_unit_width(text, i, n);
            U32 len = utf8_is_wtf8_surrogate(text, i, n) ? 3 : utf8_seq_len(text[i]);
            if (i + len > n) len = 1;
            content += w;
            *units += w;
            i += len;
        }
    }
    if (content > *max_line) *max_line = content;
}

bool store_check_invariants(ArcState* state, TextDocId id, char* err, U64 err_cap) {
    if (!store_has(state, id)) return fail(err, err_cap, "missing document");
    StoreStats stats{};
    if (!store_stats(state, id, &stats)) return fail(err, err_cap, "stats unavailable");
    U64 cap = stats.bytes + 1;
    U8* text = (U8*)arena_alloc(arc_state_scratch(state), cap, 1);
    U64 n = store_get_text(state, id, text, cap);
    if (n != stats.bytes) return fail(err, err_cap, "getText length disagrees with stats.bytes");
    U64 units = 0, lines = 0, lf = 0, cr = 0, crlf = 0, max_line = 0;
    scan_text(text, n, &units, &lines, &lf, &cr, &crlf, &max_line);
    if (units != stats.units) return fail(err, err_cap, "unit_count disagrees with UTF-16 scan");
    if (store_units(state, id) != units) return fail(err, err_cap, "store_units disagrees with UTF-16 scan");
    if (lines != stats.line_count) return fail(err, err_cap, "line_count disagrees with scan");
    if (store_line_count(state, id) != lines) return fail(err, err_cap, "store_line_count disagrees with scan");
    if (lf != stats.lf_lf || cr != stats.lf_cr || crlf != stats.lf_crlf) return fail(err, err_cap, "EOL counts disagree with scan");
    if (max_line != stats.max_line_units) return fail(err, err_cap, "max_line_units disagrees with scan");
    if (stats.bytes == 0 && stats.form != DocForm::Empty) return fail(err, err_cap, "empty document is not Empty form");
    if (stats.bytes > 0 && stats.bytes <= 4096 && stats.form != DocForm::Page) return fail(err, err_cap, "small document is not Page form");
    if (stats.bytes > 4096 && stats.form != DocForm::Tree) return fail(err, err_cap, "large document is not Tree form");
    if (stats.form == DocForm::Page) {
        U32 expect_cap = 0;
        const U32 caps[] = {128, 256, 512, 1024, 2048, 4096};
        for (U32 i = 0; i < 6; i++) {
            if (stats.bytes <= caps[i]) {
                expect_cap = caps[i];
                break;
            }
        }
        if (stats.page_cap != expect_cap) return fail(err, err_cap, "page capacity is not the adaptive tier for its bytes");
        if (store_page_id(state, id, stats.version).v == 0xFFFFFFFFu) return fail(err, err_cap, "page form has no page id");
    }
    PieceCursor piece_cursor{};
    PieceView piece_view{};
    U64 piece_bytes = 0;
    U64 piece_units = 0;
    U32 piece_walk = 0;
    if (store_piece_first(state, id, stats.version, &piece_cursor, &piece_view)) {
        do {
            if (piece_view.unit_offset != piece_units) return fail(err, err_cap, "piece iterator unit offset disagrees with the walk");
            if (!piece_view.bytes && piece_view.len) return fail(err, err_cap, "piece iterator returned bytes without storage");
            piece_units += piece_view.piece.unit_len;
            piece_bytes += piece_view.len;
            piece_walk++;
        } while (store_piece_next(state, id, stats.version, &piece_cursor, &piece_view));
    }
    if (stats.bytes == 0) {
        if (piece_walk != 0) return fail(err, err_cap, "empty document piece iterator is not empty");
    } else if (piece_bytes != stats.bytes || piece_units != stats.units) {
        return fail(err, err_cap, "piece iterator does not cover the document");
    }
    if (stats.form == DocForm::Tree && piece_walk != stats.piece_count) return fail(err, err_cap, "piece iterator count disagrees with stats");
    LineCursor line_cursor{};
    LineView line_view{};
    U64 line_units = 0;
    U32 line_walk = 0;
    if (!store_line_first(state, id, stats.version, &line_cursor, &line_view)) return fail(err, err_cap, "line iterator is empty");
    do {
        if (line_view.unit_offset != line_units) return fail(err, err_cap, "line iterator unit offset disagrees with the walk");
        line_units += line_view.content + line_view.eol_len;
        line_walk++;
    } while (store_line_next(state, id, stats.version, &line_cursor, &line_view));
    if (line_walk != stats.line_count || line_units != stats.units) return fail(err, err_cap, "line iterator does not cover the document");
    if (units > 0) {
        PieceCursor seek_cursor{};
        PieceView seek_view{};
        if (!store_piece_seek(state, id, stats.version, 0, &seek_cursor, &seek_view)) return fail(err, err_cap, "piece seek to the document start failed");
        if (seek_view.unit_offset != 0) return fail(err, err_cap, "piece seek to the document start missed the first piece");
    }
    if (stats.form == DocForm::Tree) {
        if (stats.piece_units != stats.units) return fail(err, err_cap, "piece root units disagree with document units");
        if (stats.line_units != stats.units) return fail(err, err_cap, "line root units disagree with document units");
        if (stats.line_nodes != stats.line_count) return fail(err, err_cap, "line root line count disagrees with document");
        if (stats.piece_count == 0) return fail(err, err_cap, "tree form has no pieces");
    }
    if (stats.bytes > kMaxDocBytes) return fail(err, err_cap, "document exceeds 4 GiB");
    if (store_line_count(state, id) < 1) return fail(err, err_cap, "lineCount is less than 1");

    I64 offsets[] = {-1, 0, (I64)units, (I64)units + 1};
    for (U32 i = 0; i < 4; i++) {
        Position p = store_position_at(state, id, offsets[i]);
        if (p.line < 0 || p.character < 0) return fail(err, err_cap, "positionAt returned a negative coordinate");
        if ((U64)p.line >= lines) return fail(err, err_cap, "positionAt line is outside the document");
    }
    Position start = store_position_at(state, id, 0);
    if (start.line != 0 || start.character != 0) return fail(err, err_cap, "positionAt(0) is not the document start");

    U64 step = units > 256 ? units / 64 : 1;
    if (step == 0) step = 1;
    for (U64 off = 0; off <= units; off += step) {
        Position p = store_position_at(state, id, (I64)off);
        I64 back = store_offset_at(state, id, p);
        Position again = store_position_at(state, id, back);
        if (again.line != p.line || again.character != p.character) return fail(err, err_cap, "positionAt/offsetAt round trip failed");
        Range line = store_line_range(state, id, p.line);
        if (line.start.line != p.line || line.start.character != 0) return fail(err, err_cap, "getLineRange start is not the line start");
        if (p.character > line.end.character) return fail(err, err_cap, "position character exceeds line range");
    }

    I64 line_ids[] = {-1, 0, (I64)lines - 1, (I64)lines, (I64)lines + 2};
    for (U32 i = 0; i < 5; i++) {
        Range r = store_line_range(state, id, line_ids[i]);
        U8 eol[2];
        U64 en = store_eol(state, id, line_ids[i], eol, 2);
        if (line_ids[i] < 0 || (U64)line_ids[i] >= lines) {
            if (line_ids[i] < 0 && (r.start.character != 0 || r.end.character != 0)) return fail(err, err_cap, "negative line range is not empty");
            if (line_ids[i] >= (I64)lines && en != 0) return fail(err, err_cap, "EOL past the last line is not empty");
        } else {
            if (r.end.character < r.start.character) return fail(err, err_cap, "line range end precedes start");
            I64 line_start = store_offset_at(state, id, Position{line_ids[i], 0});
            I64 line_end = store_offset_at(state, id, r.end);
            if (line_end < line_start) return fail(err, err_cap, "line content offsets are reversed");
            if (en > 2) return fail(err, err_cap, "EOL longer than 2");
        }
    }

    Chunk chunk{};
    PieceId cursor{};
    U64 walked = 0;
    Version version = store_version(state, id);
    if (store_snapshot_first(state, id, version, &chunk, &cursor)) {
        U8 prev_embedded = 0;
        if (chunk.record.v == 0xFFFFFFFFu) {
            if (!chunk.bytes || chunk.len == 0 || chunk.len >= 10) return fail(err, err_cap, "embedded snapshot chunk size is outside 1..9");
            prev_embedded = 1;
        } else if (store_record_doc(state, chunk.record).v != id.v) {
            return fail(err, err_cap, "piece record belongs to another document");
        }
        walked += chunk.len;
        while (store_snapshot_next(state, id, version, &chunk, &cursor)) {
            if (chunk.record.v == 0xFFFFFFFFu) {
                if (!chunk.bytes || chunk.len == 0 || chunk.len >= 10) return fail(err, err_cap, "embedded snapshot chunk size is outside 1..9");
                if (prev_embedded) return fail(err, err_cap, "adjacent embedded snapshot chunks were not merged");
                prev_embedded = 1;
            } else {
                if (store_record_doc(state, chunk.record).v != id.v) return fail(err, err_cap, "piece record belongs to another document");
                prev_embedded = 0;
            }
            walked += chunk.len;
        }
    }
    if (walked != stats.bytes) return fail(err, err_cap, "snapshot chunks do not cover the document bytes");
    if (stats.live_versions == 0) return fail(err, err_cap, "no live version");
    if (!store_check_tree_invariants(state, id, err, err_cap)) return false;
    return true;
}

}
