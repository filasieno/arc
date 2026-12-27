#include "piece_sumtree/sum_internal.hpp"

#include <string.h>

namespace textdoc {

U64 copy_units(Store* store, DocVer* ver, U64 start_u, U64 end_u, U8* out, U64 cap) {
    if (!ver || ver->form == DocForm::Empty || end_u <= start_u) return 0;
    if (ver->form == DocForm::Page) {
        U64 bytes = 0;
        const U8* text = page_bytes(store, ver, &bytes);
        if (!text) return 0;
        U32 byte0 = (U32)utf16_to_byte(text, bytes, start_u);
        U32 byte1 = (U32)utf16_to_byte(text, bytes, end_u);
        U64 start_units = utf16_units(text, byte0);
        U64 end_units = utf16_units(text, byte1);
        if (start_units == start_u && end_units == end_u) {
            U64 n = byte1 > byte0 ? byte1 - byte0 : 0;
            if (n > cap) n = cap;
            if (n) memcpy(out, text + byte0, n);
            return n;
        }
        return utf16_encode_wtf8(text, bytes, start_u, end_u, out, cap);
    }
    U64 written = 0;
    PieceCursor cursor{};
    PieceView view{};
    if (!piece_iter_seek(store, ver->piece_root, start_u, &cursor, &view)) return 0;
    while (cursor.live) {
        U64 seen = view.unit_offset;
        U64 piece_end = seen + view.piece.unit_len;
        if (piece_end > start_u && seen < end_u) {
            U64 local_start = start_u > seen ? start_u - seen : 0;
            U64 local_end = end_u < piece_end ? end_u - seen : view.piece.unit_len;
            U32 byte0 = (U32)utf16_to_byte(view.bytes, view.len, local_start);
            U32 byte1 = (U32)utf16_to_byte(view.bytes, view.len, local_end);
            if (utf16_units(view.bytes, byte0) == local_start && utf16_units(view.bytes, byte1) == local_end) {
                U64 n = byte1 - byte0;
                if (written + n > cap) n = cap - written;
                memcpy(out + written, view.bytes + byte0, n);
                written += n;
            } else {
                written += utf16_encode_wtf8(view.bytes, view.len, local_start, local_end, out + written, cap - written);
            }
        }
        if (piece_end >= end_u) break;
        if (!piece_iter_next(store, &cursor, &view)) break;
    }
    return written;
}

U8 unit_byte_at(Store* store, DocVer* ver, U64 offset, U8* out) {
    if (!ver || ver->form == DocForm::Empty || offset >= ver->units) return 0;
    return (U8)copy_units(store, ver, offset, offset + 1, out, 4);
}

static I64 page_offset_at(Store* store, DocVer* ver, Position position) {
    U64 bytes = 0;
    const U8* text = page_bytes(store, ver, &bytes);
    if (!text) return 0;
    if (position.line < 0) return 0;
    U64 line = 0;
    U64 i = 0;
    U64 line_byte = 0;
    while (i < bytes && line < (U64)position.line) {
        if (text[i] == '\r' || text[i] == '\n') {
            if (text[i] == '\r' && i + 1 < bytes && text[i + 1] == '\n') i += 2;
            else i += 1;
            line++;
            line_byte = i;
        } else {
            i += utf8_is_wtf8_surrogate(text, i, bytes) ? 3 : utf8_seq_len(text[i]);
        }
    }
    if (line < (U64)position.line) return (I64)ver->units;
    U64 line_end = line_byte;
    while (line_end < bytes && text[line_end] != '\r' && text[line_end] != '\n') {
        line_end += utf8_is_wtf8_surrogate(text, line_end, bytes) ? 3 : utf8_seq_len(text[line_end]);
    }
    U64 line_units = utf16_units(text + line_byte, line_end - line_byte);
    U64 col = position.character < 0 ? 0 : (U64)position.character;
    if (col > line_units) col = line_units;
    return (I64)(utf16_units(text, line_byte) + col);
}

I64 clamp_offset_ver(Store* store, DocVer* ver, Position position) {
    if (!ver || ver->form == DocForm::Empty) return 0;
    if (ver->form == DocForm::Page) return page_offset_at(store, ver, position);
    if (position.line >= (I64)ver->line_count) return (I64)ver->units;
    if (position.line < 0) return 0;
    U64 start = 0;
    U64 content = 0;
    U8 eol_len = 0;
    U8 eol0 = 0;
    U8 eol1 = 0;
    line_at(store, ver->piece_root, (U64)position.line, &start, &content, &eol_len, &eol0, &eol1);
    if (position.character <= 0) return (I64)start;
    U64 offset = start + (U64)position.character;
    if (offset > start + content) offset = start + content;
    return (I64)offset;
}

static void scan_units_lines(const U8* text, U64 bytes, U64* units, U64* lines) {
    *units = 0;
    *lines = 1;
    U64 i = 0;
    while (i < bytes) {
        if (text[i] == '\r' || text[i] == '\n') {
            (*lines)++;
            if (text[i] == '\r' && i + 1 < bytes && text[i + 1] == '\n') {
                *units += 2;
                i += 2;
            } else {
                *units += 1;
                i += 1;
            }
        } else {
            U32 w = utf8_unit_width(text, i, bytes);
            U32 len = utf8_is_wtf8_surrogate(text, i, bytes) ? 3 : utf8_seq_len(text[i]);
            if (i + len > bytes) len = 1;
            *units += w;
            i += len;
        }
    }
}

bool publish_from_text(Store* store, Doc* doc, Version version, const U8* text, U64 bytes) {
    if (bytes > kMaxDocBytes) return false;
    store->write_version = version;
    store->last_version = version;
    store->write_gen++;
    if (doc->sentinel.next == nullptr) doc_init_roots(doc);
    DocVer* ver = current(doc);
    if (!ver || store->persist) ver = append_root(store, doc);
    memset(ver, 0, sizeof(DocVer));
    ver->version = version;
    ver->live = 1;
    ver->bytes = bytes;
    if (bytes == 0) {
        ver->form = DocForm::Empty;
        ver->line_count = 1;
        return true;
    }
    if (bytes <= 4096) {
        U64 units = 0;
        U64 lines = 0;
        scan_units_lines(text, bytes, &units, &lines);
        ver->units = units;
        ver->line_count = lines;
        ver->form = DocForm::Page;
        ver->page_cap = page_cap_for(bytes);
        ver->page = alloc_page(store, doc->id, version, text, bytes);
        retain_page(store, ver->page);
        return true;
    }
    U32 buf = buf_alloc(store, doc->id, text, bytes, version);
    SumPiece piece = make_buf_piece(store, buf, 0, (U32)bytes);
    ver->form = DocForm::Tree;
    ver->piece_root = build_tree_from_pieces(store, &piece, 1);
    ver->line_root = ver->piece_root;
    ver->units = piece_units_of(store, ver->piece_root);
    ver->bytes = piece_bytes_of(store, ver->piece_root);
    ver->line_count = piece_line_count_of(store, ver->piece_root);
    return true;
}

}
