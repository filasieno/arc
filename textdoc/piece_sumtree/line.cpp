#include "piece_sumtree/sum_internal.hpp"

namespace textdoc {

static U8 next_byte(Store* store, NodeId root, U64 offset, U8* out) {
    if (offset >= piece_units_of(store, root)) return 0;
    PieceCursor cursor{};
    PieceView view{};
    if (!piece_iter_seek(store, root, offset, &cursor, &view)) return 0;
    U64 local = offset - view.unit_offset;
    U32 byte = (U32)utf16_to_byte(view.bytes, view.len, local);
    if (byte >= view.len) return 0;
    *out = view.bytes[byte];
    return 1;
}

static U8 find_break_in_piece(Store* store, const SumPiece& piece, U32 j, U64* start_units, U8* eol_len, U8* eol0, U8* eol1) {
    return sum_piece_break_at(store, piece, j, start_units, eol_len, eol0, eol1);
}

static U8 find_break_node(Store* store, NodeId root, NodeId id, U32 k, U8 skip, U64 base, U64* start, U8* eol_len, U8* eol0, U8* eol1) {
    U8* n = sum_node_bytes(store, id);
    if (n[0] == 1) {
        LineMark prefix{};
        U8 first = 1;
        for (U32 i = 0; i < n[1]; i++) {
            SumPiece p = leaf_piece(store, id, i);
            LineMark mark = piece_mark(store, p);
            U8 merge = (U8)((prefix.present && prefix.ends_cr && mark.starts_lf) || (first && skip && mark.starts_lf));
            U32 contrib = mark.present ? mark.breaks - merge : 0;
            if (k < contrib) {
                U64 local_start = 0;
                U8 len = 0;
                U8 a = 0;
                U8 b = 0;
                if (!find_break_in_piece(store, p, k + merge, &local_start, &len, &a, &b)) return 0;
                *start = base + local_start;
                *eol_len = len;
                *eol0 = a;
                *eol1 = b;
                if (len == 1 && a == '\r' && local_start + 1 == p.units) {
                    U8 nxt = 0;
                    if (next_byte(store, root, *start + 1, &nxt) && nxt == '\n') {
                        *eol_len = 2;
                        *eol1 = '\n';
                    }
                }
                return 1;
            }
            k -= contrib;
            prefix = mark_combine(prefix, mark);
            base += p.units;
            first = 0;
        }
        return 0;
    }
    LineMark prefix{};
    U8 first = 1;
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{internal_child_id(store, id, i)};
        LineMark mark = node_mark(sum_node_bytes(store, child));
        U8 merge = (U8)((prefix.present && prefix.ends_cr && mark.starts_lf) || (first && skip && mark.starts_lf));
        U32 contrib = mark.present ? mark.breaks - merge : 0;
        if (k < contrib) return find_break_node(store, root, child, k, merge, base, start, eol_len, eol0, eol1);
        k -= contrib;
        prefix = mark_combine(prefix, mark);
        base += internal_child_units(store, id, i);
        first = 0;
    }
    return 0;
}

static U8 find_break(Store* store, NodeId root, U32 k, U64* start, U8* eol_len, U8* eol0, U8* eol1) {
    return find_break_node(store, root, root, k, 0, 0, start, eol_len, eol0, eol1);
}

static U32 breaks_ending_le_node(Store* store, NodeId root, NodeId id, U64 offset, U64 base) {
    U64 units = get_u64(sum_node_bytes(store, id) + 8);
    if (offset <= base) return 0;
    if (offset >= base + units) {
        U32 breaks = node_mark(sum_node_bytes(store, id)).breaks;
        if (offset == base + units && node_mark(sum_node_bytes(store, id)).ends_cr) {
            U8 nxt = 0;
            if (next_byte(store, root, offset, &nxt) && nxt == '\n' && breaks > 0) breaks--;
        }
        return breaks;
    }
    U8* n = sum_node_bytes(store, id);
    if (n[0] == 1) {
        U32 breaks = 0;
        LineMark prefix{};
        for (U32 i = 0; i < n[1]; i++) {
            SumPiece p = leaf_piece(store, id, i);
            if (offset <= base) break;
            U64 local = offset > base ? offset - base : 0;
            if (local > p.units) local = p.units;
            U8 prev_cr = prefix.ends_cr;
            U32 local_breaks = sum_piece_break_count(store, p);
            for (U32 bi = 0; bi < local_breaks; bi++) {
                U64 start_units = 0;
                U8 len = 0;
                U8 a = 0;
                U8 b = 0;
                if (!sum_piece_break_at(store, p, bi, &start_units, &len, &a, &b)) break;
                U8 joined = (U8)(bi == 0 && a == '\n' && prev_cr);
                U64 end_units = base + start_units + len;
                if (len == 1 && a == '\r' && start_units + 1 == p.units) {
                    U8 nxt = 0;
                    if (next_byte(store, root, base + p.units, &nxt) && nxt == '\n') end_units += 1;
                }
                if (!joined && end_units <= offset) breaks++;
            }
            prefix = mark_combine(prefix, piece_mark(store, p));
            base += p.units;
            if (offset <= base) break;
        }
        return breaks;
    }
    U32 breaks = 0;
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{internal_child_id(store, id, i)};
        U64 cu = internal_child_units(store, id, i);
        if (offset <= base) break;
        breaks += breaks_ending_le_node(store, root, child, offset, base);
        base += cu;
        if (offset <= base) break;
    }
    return breaks;
}

bool line_at(Store* store, NodeId root, U64 line, U64* start, U64* content, U8* eol_len, U8* eol0, U8* eol1) {
    U64 lines = piece_line_count_of(store, root);
    if (line >= lines) return false;
    U64 line_start = 0;
    if (line > 0) {
        U64 br = 0;
        U8 len = 0;
        U8 a = 0;
        U8 b = 0;
        if (!find_break(store, root, (U32)(line - 1), &br, &len, &a, &b)) return false;
        line_start = br + len;
    }
    *start = line_start;
    *eol_len = 0;
    *eol0 = 0;
    *eol1 = 0;
    if (line + 1 < lines) {
        U64 br = 0;
        U8 len = 0;
        if (!find_break(store, root, (U32)line, &br, &len, eol0, eol1)) return false;
        *eol_len = len;
        *content = br - line_start;
    } else {
        *content = piece_units_of(store, root) - line_start;
    }
    return true;
}

U64 line_of_offset(Store* store, NodeId root, U64 offset, U64* line_start) {
    U64 units = piece_units_of(store, root);
    if (offset > units) offset = units;
    U32 line = breaks_ending_le_node(store, root, root, offset, 0);
    U64 start = 0;
    U64 content = 0;
    U8 eol_len = 0;
    U8 eol0 = 0;
    U8 eol1 = 0;
    line_at(store, root, line, &start, &content, &eol_len, &eol0, &eol1);
    if (line_start) *line_start = start;
    return line;
}

}
