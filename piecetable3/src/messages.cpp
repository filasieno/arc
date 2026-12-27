#include "piecetable3/messages.hpp"
#include "piecetable3/line_node.hpp"

#include "pe/mem.hpp"

namespace piecetable3 {

static U32 count_lines(const U8* text, U64 bytes) {
    U32 lines = 1;
    U64 i = 0;
    if (text == nullptr || bytes == 0) return 1;
    while (i < bytes) {
        if (text[i] == (U8)'\n') {
            lines += 1u;
            i += 1u;
        } else if (text[i] == (U8)'\r') {
            lines += 1u;
            i += 1u;
            if (i < bytes && text[i] == (U8)'\n') i += 1u;
        } else {
            i += 1u;
        }
    }
    return lines;
}

static U64 unit_to_byte(const U8* text, U64 bytes, I64 units) {
    if (units <= 0 || text == nullptr) return 0;
    U64 i = 0;
    I64 seen = 0;
    while (i < bytes && seen < units) {
        U32 need = 1;
        U8 c = text[i];
        if (c >= 0xF0u) need = 4;
        else if (c >= 0xE0u) need = 3;
        else if (c >= 0xC0u) need = 2;
        if (i + need > bytes) need = 1;
        U32 add = text_utf16_units(text + i, need);
        if (seen + (I64)add > units) break;
        seen += add;
        i += need;
    }
    return i;
}

static I64 offset_in_text(const U8* text, U64 bytes, TextPos pos) {
    if (text == nullptr) return 0;
    if (pos.line < 0) pos.line = 0;
    if (pos.character < 0) pos.character = 0;
    U64 i = 0;
    I64 line = 0;
    I64 units = 0;
    while (i < bytes && line < pos.line) {
        if (text[i] == (U8)'\n') {
            line += 1;
            i += 1u;
        } else if (text[i] == (U8)'\r') {
            line += 1;
            i += 1u;
            if (i < bytes && text[i] == (U8)'\n') i += 1u;
        } else {
            i += 1u;
        }
    }
    U64 line_start = i;
    while (i < bytes && text[i] != (U8)'\n' && text[i] != (U8)'\r') i += 1u;
    U64 line_bytes = i - line_start;
    I64 line_units = (I64)text_utf16_units(text + line_start, (U32)line_bytes);
    I64 take = pos.character < line_units ? pos.character : line_units;
    units = (I64)text_utf16_units(text, (U32)line_start) + take;
    return units;
}

static bool splice_range(const U8* cur, U64 cur_bytes, TextDocumentContentChangeEvent change, U8* out, U64 cap, U64* out_bytes) {
    I64 start_u = offset_in_text(cur, cur_bytes, TextPos{change.range.start_line, change.range.start_char});
    I64 end_u = offset_in_text(cur, cur_bytes, TextPos{change.range.end_line, change.range.end_char});
    if (start_u > end_u) {
        I64 tmp = start_u;
        start_u = end_u;
        end_u = tmp;
    }
    U64 start_b = unit_to_byte(cur, cur_bytes, start_u);
    U64 end_b = unit_to_byte(cur, cur_bytes, end_u);
    U64 ins = change.text == nullptr ? 0 : change.bytes;
    U64 next_bytes = start_b + ins + (cur_bytes - end_b);
    if (next_bytes > cap) return false;
    pe::mem_copy(out, cur, start_b);
    if (ins != 0) pe::mem_copy(out + start_b, change.text, ins);
    pe::mem_copy(out + start_b + ins, cur + end_b, cur_bytes - end_b);
    *out_bytes = next_bytes;
    return true;
}

I32 text_system_sync_kind(ArcState* state) {
    if (state == nullptr) return TextDocumentSyncNone;
    return TextDocumentSyncIncremental;
}

TextDocId text_system_did_open(ArcState* state, DidOpenTextDocumentParams params) {
    return text_system_open(state, params.text_document.text, params.text_document.bytes, params.text_document.version);
}

bool text_system_did_change(ArcState* state, DidChangeTextDocumentParams params) {
    TextDocId id = params.text_document.id;
    if (state == nullptr || !text_system_has(state, id)) return false;
    if (params.change_count == 0) return true;
    if (params.changes == nullptr) return false;
    U8 cur[8192];
    U8 next[8192];
    U64 cur_bytes = text_system_get_text(state, id, cur, sizeof(cur));
    if (cur_bytes > sizeof(cur)) return false;
    for (U32 i = 0; i < params.change_count; i++) {
        TextDocumentContentChangeEvent change = params.changes[i];
        if (change.has_range) {
            U64 next_bytes = 0;
            if (!splice_range(cur, cur_bytes, change, next, sizeof(next), &next_bytes)) return false;
            pe::mem_copy(cur, next, next_bytes);
            cur_bytes = next_bytes;
        } else {
            U64 ins = change.text == nullptr ? 0 : change.bytes;
            if (ins > sizeof(cur)) return false;
            if (ins != 0) pe::mem_copy(cur, change.text, ins);
            cur_bytes = ins;
        }
        if (count_lines(cur, cur_bytes) > text_system_max_lines(state)) return false;
    }
    return text_system_change_full(state, id, cur, cur_bytes, params.text_document.version);
}

bool text_system_did_close(ArcState* state, DidCloseTextDocumentParams params) {
    return text_system_close(state, params.text_document.id);
}

bool text_system_did_save(ArcState* state, DidSaveTextDocumentParams params) {
    (void)params.has_text;
    (void)params.text;
    (void)params.bytes;
    return text_system_has(state, params.text_document.id);
}

bool text_system_will_save(ArcState* state, WillSaveTextDocumentParams params) {
    (void)params.reason;
    return text_system_has(state, params.text_document.id);
}

U32 text_system_will_save_wait_until(ArcState* state, WillSaveTextDocumentParams params, TextEdit* edits, U32 cap) {
    (void)edits;
    (void)cap;
    (void)params.reason;
    if (!text_system_has(state, params.text_document.id)) return 0;
    return 0;
}

}
