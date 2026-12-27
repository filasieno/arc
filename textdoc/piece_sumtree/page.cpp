#include "piece_sumtree/sum_internal.hpp"

#include <string.h>

namespace textdoc {

static U32 leaf_units_at() { return kSumHeaderBytes; }
static U32 leaf_breaks_at(U32 cap) { return kSumHeaderBytes + cap * 4; }
static U32 leaf_flags_at(U32 cap) { return kSumHeaderBytes + cap * 8; }
static U32 leaf_slots_at(U32 cap) { return kSumHeaderBytes + cap * 9; }

static U32 fan_units_at() { return kSumHeaderBytes; }
static U32 fan_breaks_at(U32 cap) { return kSumHeaderBytes + cap * 8; }
static U32 fan_flags_at(U32 cap) { return kSumHeaderBytes + cap * 12; }
static U32 fan_child_at(U32 cap, U32 index) { return kSumNodeBytes - (cap - index) * 4; }

LineMark mark_combine(LineMark a, LineMark b) {
    if (!a.present) return b;
    if (!b.present) return a;
    LineMark out{};
    out.breaks = a.breaks + b.breaks - (U32)(a.ends_cr && b.starts_lf);
    out.starts_lf = a.starts_lf;
    out.ends_cr = b.ends_cr;
    out.present = 1;
    return out;
}

LineMark text_mark(const U8* s, U64 n) {
    LineMark m{};
    if (!s || n == 0) return m;
    m.present = 1;
    m.starts_lf = s[0] == '\n';
    m.ends_cr = s[n - 1] == '\r';
    U64 i = 0;
    while (i < n) {
        if (s[i] == '\r' || s[i] == '\n') {
            m.breaks++;
            if (s[i] == '\r' && i + 1 < n && s[i + 1] == '\n') i += 2;
            else i += 1;
        } else {
            i += utf8_is_wtf8_surrogate(s, i, n) ? 3 : utf8_seq_len(s[i]);
        }
    }
    return m;
}

LineMark piece_mark(Store* store, const SumPiece& piece) {
    U64 n = 0;
    const U8* s = sum_piece_text(store, piece, &n);
    if (piece.embed_len || !s || n == 0) return text_mark(s, n);
    LineMark m{};
    m.present = 1;
    m.starts_lf = s[0] == '\n';
    m.ends_cr = s[n - 1] == '\r';
    m.breaks = sum_piece_break_count(store, piece);
    return m;
}

LineMark node_mark(const U8* n) {
    LineMark m{};
    m.breaks = get_u32(n + 24);
    m.starts_lf = n[28] & 1;
    m.ends_cr = (U8)((n[28] >> 1) & 1);
    m.present = (U8)((n[28] >> 2) & 1);
    return m;
}

void node_mark_write(U8* n, LineMark m) {
    set_u32(n + 24, m.breaks);
    n[28] = (U8)((m.starts_lf ? 1 : 0) | (m.ends_cr ? 2 : 0) | (m.present ? 4 : 0));
}

static U32 encode_piece(U8* dst, const SumPiece& piece) {
    if (piece.embed_len) {
        dst[0] = 1;
        dst[1] = piece.embed_len;
        memcpy(dst + 2, piece.embed, piece.embed_len);
        return (U32)(2 + piece.embed_len);
    }
    dst[0] = 0;
    set_u32(dst + 1, piece.buf);
    set_u32(dst + 5, piece.start);
    set_u32(dst + 9, piece.end);
    set_u32(dst + 13, piece.units);
    return 17;
}

static SumPiece decode_piece(const U8* src) {
    SumPiece p{};
    if (src[0] == 1) {
        p.embed_len = src[1];
        if (p.embed_len > 9) p.embed_len = 9;
        memcpy(p.embed, src + 2, p.embed_len);
        p.start = 0;
        p.end = p.embed_len;
        p.units = (U32)utf16_units(p.embed, p.embed_len);
        p.buf = 0xFFFFFFFFu;
        return p;
    }
    p.buf = get_u32(src + 1);
    p.start = get_u32(src + 5);
    p.end = get_u32(src + 9);
    p.units = get_u32(src + 13);
    return p;
}

void release_leaf_bufs(Store* store, NodeId id) {
    U8* n = sum_node_bytes(store, id);
    if (n[0] != 1) return;
    for (U32 i = 0; i < n[1]; i++) {
        SumPiece p = leaf_piece(store, id, i);
        if (!p.embed_len) buf_release(store, p.buf);
    }
}

void retain_leaf_bufs(Store* store, NodeId id) {
    U8* n = sum_node_bytes(store, id);
    if (n[0] != 1) return;
    for (U32 i = 0; i < n[1]; i++) {
        SumPiece p = leaf_piece(store, id, i);
        if (!p.embed_len) buf_retain(store, p.buf);
    }
}

void leaf_write(Store* store, NodeId id, const SumPiece* pieces, U32 count) {
    U8* n = sum_node_bytes(store, id);
    U32 cap = sum_leaf_cap();
    if (count > cap) count = cap;
    release_leaf_bufs(store, id);
    memset(n, 0, kSumNodeBytes);
    n[0] = 1;
    n[1] = (U8)count;
    U32 heap = kSumNodeBytes;
    U64 units = 0;
    U64 bytes = 0;
    LineMark mark{};
    for (U32 i = 0; i < count; i++) {
        U8 tmp[17];
        U32 len = encode_piece(tmp, pieces[i]);
        heap -= len;
        memcpy(n + heap, tmp, len);
        set_u32(n + leaf_units_at() + i * 4, pieces[i].units);
        LineMark pm = piece_mark(store, pieces[i]);
        set_u32(n + leaf_breaks_at(cap) + i * 4, pm.breaks);
        n[leaf_flags_at(cap) + i] = (U8)((pm.starts_lf ? 1 : 0) | (pm.ends_cr ? 2 : 0) | (pm.present ? 4 : 0));
        set_u16(n + leaf_slots_at(cap) + i * 2, (U16)heap);
        units += pieces[i].units;
        U64 pb = 0;
        sum_piece_text(store, pieces[i], &pb);
        bytes += pb;
        mark = mark_combine(mark, pm);
        if (!pieces[i].embed_len) buf_retain(store, pieces[i].buf);
    }
    set_u32(n + 4, count);
    set_u64(n + 8, units);
    set_u64(n + 16, bytes);
    node_mark_write(n, mark);
    set_u32(n + 32, heap);
}

SumPiece leaf_piece(Store* store, NodeId id, U32 index) {
    U8* n = sum_node_bytes(store, id);
    U32 cap = sum_leaf_cap();
    U16 off = get_u16(n + leaf_slots_at(cap) + index * 2);
    return decode_piece(n + off);
}

const U8* leaf_piece_bytes(Store* store, NodeId id, U32 index, U64* bytes) {
    U8* n = sum_node_bytes(store, id);
    U32 cap = sum_leaf_cap();
    U16 off = get_u16(n + leaf_slots_at(cap) + index * 2);
    U8* src = n + off;
    if (src[0] == 1) {
        *bytes = src[1];
        return src + 2;
    }
    SumPiece p = decode_piece(src);
    return sum_piece_text(store, p, bytes);
}

U32 leaf_read(Store* store, NodeId id, SumPiece* out, U32 cap_out) {
    U8* n = sum_node_bytes(store, id);
    U32 count = n[1];
    if (count > cap_out) count = cap_out;
    for (U32 i = 0; i < count; i++) out[i] = leaf_piece(store, id, i);
    return count;
}

NodeId make_leaf(Store* store, const SumPiece* pieces, U32 count) {
    NodeId id = sum_alloc_node(store);
    leaf_write(store, id, pieces, count);
    return id;
}

void refresh_internal(Store* store, NodeId id) {
    U8* n = sum_node_bytes(store, id);
    U32 cap = sum_fan_cap();
    U32 count = n[1];
    U64 units = 0;
    U64 bytes = 0;
    U32 pieces = 0;
    LineMark mark{};
    for (U32 i = 0; i < count; i++) {
        NodeId child{get_u32(n + fan_child_at(cap, i))};
        U8* c = sum_node_bytes(store, child);
        U64 cu = get_u64(c + 8);
        set_u64(n + fan_units_at() + i * 8, cu);
        LineMark cm = node_mark(c);
        set_u32(n + fan_breaks_at(cap) + i * 4, cm.breaks);
        n[fan_flags_at(cap) + i] = c[28];
        units += cu;
        bytes += get_u64(c + 16);
        pieces += get_u32(c + 4);
        mark = mark_combine(mark, cm);
    }
    set_u32(n + 4, pieces);
    set_u64(n + 8, units);
    set_u64(n + 16, bytes);
    node_mark_write(n, mark);
}

NodeId make_internal(Store* store, const NodeId* children, U32 count) {
    NodeId id = sum_alloc_node(store);
    U8* n = sum_node_bytes(store, id);
    U32 cap = sum_fan_cap();
    n[0] = 2;
    n[1] = (U8)count;
    for (U32 i = 0; i < count; i++) set_u32(n + fan_child_at(cap, i), children[i].v);
    refresh_internal(store, id);
    return id;
}

U32 internal_child_id(Store* store, NodeId id, U32 index) {
    U8* n = sum_node_bytes(store, id);
    return get_u32(n + fan_child_at(sum_fan_cap(), index));
}

U64 internal_child_units(Store* store, NodeId id, U32 index) {
    return get_u64(sum_node_bytes(store, id) + fan_units_at() + index * 8);
}

void internal_set_child(Store* store, NodeId id, U32 index, NodeId child) {
    set_u32(sum_node_bytes(store, id) + fan_child_at(sum_fan_cap(), index), child.v);
}

}
