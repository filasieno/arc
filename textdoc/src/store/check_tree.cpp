#include "store/check_tree.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>
#include "textdoc/invariants.hpp"

namespace textdoc {

static bool tree_fail(char* err, U64 err_cap, const char* msg) {
    if (err && err_cap) {
        U64 n = strlen(msg);
        if (n >= err_cap) n = err_cap - 1;
        memcpy(err, msg, n);
        err[n] = 0;
    }
    return false;
}

static U32 ceil_log(U32 value, U32 fan) {
    U32 height = 0;
    U32 cover = 1;
    if (value <= 1) return 0;
    while (cover < value && height < 32) {
        cover *= fan;
        height++;
    }
    return height;
}

static bool check_piece_node(Store* store, NodeId id, U8 is_root, U32 depth, U32* leaf_depth, U32* pieces, U64* units, U8* prev_inline, char* err, U64 err_cap) {
    if (id.v >= store->node_count) return tree_fail(err, err_cap, "piece node id is outside the pool");
    U8* n = node_bytes(store, id);
    if (n[0] == 1) {
        if (*leaf_depth == 0xFFFFFFFFu) *leaf_depth = depth;
        if (*leaf_depth != depth) return tree_fail(err, err_cap, "piece leaves are not on one level");
        if (!is_root && (n[1] < kPieceLeafMin || n[1] > kPieceLeafCap)) return tree_fail(err, err_cap, "piece leaf occupancy is outside the balanced range");
        if (is_root && n[1] > kPieceLeafCap) return tree_fail(err, err_cap, "piece root leaf exceeds capacity");
        U64 sum = 0;
        for (U32 i = 0; i < n[1]; i++) {
            U8* slot = n + 16 + i * 32;
            Piece p = read_piece(slot);
            if (p.unit_len == 0 && n[1] > 1) return tree_fail(err, err_cap, "piece tree contains a zero-length piece");
            if (slot[0] == 0x80) {
                if (slot[1] == 0 || slot[1] >= 10) return tree_fail(err, err_cap, "embedded piece size is outside 1..9");
                if (p.inline_size != slot[1]) return tree_fail(err, err_cap, "embedded piece size disagrees with its slot");
                if (p.end.byte - p.start.byte != p.inline_size) return tree_fail(err, err_cap, "embedded piece byte span disagrees with its size");
                if (p.unit_len != utf16_units(slot + 2, slot[1])) return tree_fail(err, err_cap, "embedded piece units disagree with its text");
                if (*prev_inline) return tree_fail(err, err_cap, "adjacent embedded pieces were not merged");
                *prev_inline = 1;
            } else {
                if (p.record.v >= store->record_count) return tree_fail(err, err_cap, "piece record is outside the record table");
                if (p.end.byte < p.start.byte) return tree_fail(err, err_cap, "piece byte span is reversed");
                *prev_inline = 0;
            }
            sum += p.unit_len;
            (*pieces)++;
        }
        if (sum != get_u64(n + 8)) return tree_fail(err, err_cap, "piece leaf unit sum disagrees with its pieces");
        if (get_u32(n + 4) != n[1]) return tree_fail(err, err_cap, "piece leaf count disagrees with its header");
        U64 bytes = 0;
        for (U32 i = 0; i < n[1]; i++) {
            U8* slot = n + 16 + i * 32;
            if (slot[0] == 0x80) bytes += slot[1];
            else {
                U32 start = get_u32(slot + 5);
                U32 end = get_u32(slot + 9);
                if (end >= start) bytes += end - start;
            }
        }
        if (bytes != get_u64(n + 496)) return tree_fail(err, err_cap, "piece leaf byte sum disagrees with its pieces");
        *units += sum;
        return true;
    }
    if (n[0] != 2) return tree_fail(err, err_cap, "piece tree node has the wrong kind");
    if (!is_root && (n[1] < kPieceFanMin || n[1] > kPieceFan)) return tree_fail(err, err_cap, "piece internal occupancy is outside the balanced range");
    if (is_root && (n[1] < 2 || n[1] > kPieceFan)) return tree_fail(err, err_cap, "piece root internal occupancy is invalid");
    U64 sum = 0;
    U64 bytes = 0;
    U32 child_pieces = 0;
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{get_u32(n + 16 + i * 12)};
        U64 child_units = 0;
        U32 before = *pieces;
        if (!check_piece_node(store, child, 0, depth + 1, leaf_depth, pieces, &child_units, prev_inline, err, err_cap)) return false;
        if (child_units != get_u64(n + 16 + i * 12 + 4)) return tree_fail(err, err_cap, "piece child unit sum disagrees with the child");
        if (*pieces < before) return tree_fail(err, err_cap, "piece count walk failed");
        sum += child_units;
        bytes += get_u64(node_bytes(store, child) + 496);
        child_pieces += *pieces - before;
    }
    if (sum != get_u64(n + 8)) return tree_fail(err, err_cap, "piece internal unit sum disagrees with its children");
    if (child_pieces != get_u32(n + 4)) return tree_fail(err, err_cap, "piece internal count disagrees with its children");
    if (bytes != get_u64(n + 496)) return tree_fail(err, err_cap, "piece internal byte sum disagrees with its children");
    *units += sum;
    return true;
}

static bool check_line_node(Store* store, NodeId id, U8 is_root, U32 depth, U32* leaf_depth, U32* lines, U64* units, char* err, U64 err_cap) {
    if (id.v >= store->node_count) return tree_fail(err, err_cap, "line node id is outside the pool");
    U8* n = node_bytes(store, id);
    if (n[0] == 3) {
        if (*leaf_depth == 0xFFFFFFFFu) *leaf_depth = depth;
        if (*leaf_depth != depth) return tree_fail(err, err_cap, "line leaves are not on one level");
        if (!is_root && (n[1] < kLineLeafMin || n[1] > kLineLeafCap)) return tree_fail(err, err_cap, "line leaf occupancy is outside the balanced range");
        if (is_root && (n[1] < 1 || n[1] > kLineLeafCap)) return tree_fail(err, err_cap, "line root leaf occupancy is invalid");
        U64 sum = 0;
        for (U32 i = 0; i < n[1]; i++) {
            U8* e = n + 16 + i * 16;
            U8 eol = e[8];
            if (eol > 2) return tree_fail(err, err_cap, "line ending is longer than 2");
            sum += get_u64(e) + eol;
            (*lines)++;
        }
        if (sum != get_u64(n + 8)) return tree_fail(err, err_cap, "line leaf unit sum disagrees with its lines");
        if (get_u32(n + 4) != n[1]) return tree_fail(err, err_cap, "line leaf count disagrees with its header");
        *units += sum;
        return true;
    }
    if (n[0] != 4) return tree_fail(err, err_cap, "line tree node has the wrong kind");
    if (!is_root && (n[1] < kLineFanMin || n[1] > kLineFan)) return tree_fail(err, err_cap, "line internal occupancy is outside the balanced range");
    if (is_root && (n[1] < 2 || n[1] > kLineFan)) return tree_fail(err, err_cap, "line root internal occupancy is invalid");
    U64 sum = 0;
    U32 line_sum = 0;
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{get_u32(n + 16 + i * 16)};
        U64 child_units = 0;
        U32 child_lines = 0;
        if (!check_line_node(store, child, 0, depth + 1, leaf_depth, &child_lines, &child_units, err, err_cap)) return false;
        if (child_units != get_u64(n + 16 + i * 16 + 8)) return tree_fail(err, err_cap, "line child unit sum disagrees with the child");
        if (child_lines != get_u32(n + 16 + i * 16 + 4)) return tree_fail(err, err_cap, "line child line sum disagrees with the child");
        sum += child_units;
        line_sum += child_lines;
        *lines += child_lines;
    }
    if (sum != get_u64(n + 8)) return tree_fail(err, err_cap, "line internal unit sum disagrees with its children");
    if (line_sum != get_u32(n + 4)) return tree_fail(err, err_cap, "line internal line sum disagrees with its children");
    *units += sum;
    return true;
}

static bool check_root_list(Doc* doc, char* err, U64 err_cap) {
    if (doc->sentinel.next == nullptr || doc->sentinel.prev == nullptr) return tree_fail(err, err_cap, "document root sentinel is not initialized");
    if (doc->sentinel.next->prev != &doc->sentinel) return tree_fail(err, err_cap, "root list head does not point back to the sentinel");
    if (doc->sentinel.prev->next != &doc->sentinel) return tree_fail(err, err_cap, "root list tail does not point back to the sentinel");
    U32 count = 0;
    for (Root* r = doc->sentinel.next; r != &doc->sentinel; r = r->next) {
        if (!r || r->prev == nullptr || r->next == nullptr) return tree_fail(err, err_cap, "root list node is broken");
        if (r->prev->next != r || r->next->prev != r) return tree_fail(err, err_cap, "root list links are inconsistent");
        count++;
        if (count > 100000) return tree_fail(err, err_cap, "root list does not terminate at the sentinel");
    }
    if (count != doc->ver_count) return tree_fail(err, err_cap, "root list length disagrees with version count");
    return true;
}

bool store_check_tree_invariants(ArcState* state, TextDocId id, char* err, U64 err_cap) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc) return tree_fail(err, err_cap, "missing document");
    if (!check_root_list(doc, err, err_cap)) return false;
    for (Root* r = doc_head(doc); r; r = r->next == &doc->sentinel ? nullptr : r->next) {
        DocVer* ver = &r->ver;
        if (!ver->live) continue;
        if (ver->form == DocForm::Empty) {
            if (ver->bytes != 0 || ver->units != 0 || ver->line_count != 1) return tree_fail(err, err_cap, "empty version has tree state");
            continue;
        }
        if (ver->form == DocForm::Page) {
            if (ver->bytes == 0 || ver->bytes > 4096) return tree_fail(err, err_cap, "page version size is outside the page range");
            if (ver->page_cap != page_cap_for(ver->bytes)) return tree_fail(err, err_cap, "page capacity is not the adaptive tier for its bytes");
            if (ver->page.v >= store->page_count) return tree_fail(err, err_cap, "page id is outside the page pool");
            if (store->pages[ver->page.v].bytes != ver->bytes) return tree_fail(err, err_cap, "page bytes disagree with the version");
            if (store->pages[ver->page.v].cap != ver->page_cap) return tree_fail(err, err_cap, "page capacity disagrees with the version");
            continue;
        }
        if (ver->form != DocForm::Tree) return tree_fail(err, err_cap, "live version is neither empty nor a tree");
        U32 leaf_depth = 0xFFFFFFFFu;
        U32 pieces = 0;
        U64 units = 0;
        U8 prev_inline = 0;
        if (!check_piece_node(store, ver->piece_root, 1, 0, &leaf_depth, &pieces, &units, &prev_inline, err, err_cap)) return false;
        if (units != ver->units) {
            return tree_fail(err, err_cap, "piece tree units disagree with the version");
        }
        if (pieces == 0) return tree_fail(err, err_cap, "piece tree has no pieces");
        if (pieces != piece_count_of(store, ver->piece_root)) return tree_fail(err, err_cap, "stored piece count disagrees with the walk");
        if (piece_bytes_of(store, ver->piece_root) != ver->bytes) return tree_fail(err, err_cap, "stored piece bytes disagree with the version");
        PieceCursor piece_cursor{};
        PieceView piece_view{};
        U32 walked_pieces = 0;
        U64 walked_units = 0;
        U64 walked_bytes = 0;
        if (piece_iter_first(store, ver->piece_root, &piece_cursor, &piece_view)) {
            do {
                if (piece_view.unit_offset != walked_units) return tree_fail(err, err_cap, "piece iterator unit offset disagrees with the walk");
                walked_units += piece_view.piece.unit_len;
                walked_bytes += piece_view.len;
                walked_pieces++;
            } while (piece_iter_next(store, &piece_cursor, &piece_view));
        }
        if (walked_pieces != pieces || walked_units != ver->units || walked_bytes != ver->bytes) return tree_fail(err, err_cap, "piece iterator does not cover the version");
        Piece* collected = (Piece*)arena_alloc(temp_arena(store), sizeof(Piece) * pieces, 8);
        U32 collected_count = piece_collect(store, ver->piece_root, collected, pieces);
        if (collected_count != pieces) return tree_fail(err, err_cap, "piece collect count disagrees with the walk");
        U64 collected_units = 0;
        for (U32 i = 0; i < collected_count; i++) collected_units += collected[i].unit_len;
        if (collected_units != ver->units) return tree_fail(err, err_cap, "piece collect units disagree with the version");
        LineCursor line_cursor{};
        LineView line_view{};
        U32 walked_lines = 0;
        U64 line_units = 0;
        if (line_iter_first(store, ver->line_root, &line_cursor, &line_view)) {
            do {
                if (line_view.unit_offset != line_units) return tree_fail(err, err_cap, "line iterator unit offset disagrees with the walk");
                line_units += line_view.content + line_view.eol_len;
                walked_lines++;
            } while (line_iter_next(store, &line_cursor, &line_view));
        }
        if (walked_lines != ver->line_count || line_units != ver->units) return tree_fail(err, err_cap, "line iterator does not cover the version");
        U32 piece_height = leaf_depth == 0xFFFFFFFFu ? 0 : leaf_depth;
        if (piece_height > ceil_log(pieces, kPieceFan) + 1) return tree_fail(err, err_cap, "piece tree height is not a function of piece count");
        leaf_depth = 0xFFFFFFFFu;
        U32 lines = 0;
        units = 0;
        if (!check_line_node(store, ver->line_root, 1, 0, &leaf_depth, &lines, &units, err, err_cap)) return false;
        if (units != ver->units) return tree_fail(err, err_cap, "line tree units disagree with the version");
        if (lines != ver->line_count) return tree_fail(err, err_cap, "line tree line count disagrees with the version");
        U32 line_height = leaf_depth == 0xFFFFFFFFu ? 0 : leaf_depth;
        if (line_height > ceil_log(lines, kLineFan) + 1) return tree_fail(err, err_cap, "line tree height is not a function of line count");
        if (ver->units > 0) {
            Position p = store_position_at(state, id, 0);
            if (store_offset_at(state, id, p) != 0) return tree_fail(err, err_cap, "line and column to offset failed at the document start");
        }
    }
    return true;
}

}
