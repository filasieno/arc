#include "store/support.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>
#include "textdoc/invariants.hpp"
#include <stdio.h>

namespace textdoc {

Store* S(ArcState* state) { return arc_state_store(state); }

Arena* temp_arena(Store* store) { return arc_state_scratch(store->state); }


U8* node_bytes(Store* store, NodeId id) { return store->nodes[id.v].bytes; }

void ensure_node_gc(Store* store, U32 cap) {
    if (cap <= store->node_color_cap) return;
    U32 next_cap = store->node_color_cap ? store->node_color_cap : 64;
    while (next_cap < cap) next_cap *= 2;
    U8* colors = (U8*)arena_alloc(store->arena, next_cap, 1);
    U8* mut = (U8*)arena_alloc(store->arena, next_cap, 1);
    if (store->node_color) memcpy(colors, store->node_color, store->node_color_cap);
    if (store->node_mutable) memcpy(mut, store->node_mutable, store->node_color_cap);
    memset(colors + store->node_color_cap, 0, next_cap - store->node_color_cap);
    memset(mut + store->node_color_cap, 0, next_cap - store->node_color_cap);
    store->node_color = colors;
    store->node_mutable = mut;
    store->node_color_cap = next_cap;
}

static void grey_push(Store* store, NodeId id) {
    if (store->grey_count == store->grey_cap) {
        U32 cap = store->grey_cap ? store->grey_cap * 2 : 64;
        U32* next = (U32*)arena_alloc(store->arena, sizeof(U32) * cap, 4);
        if (store->grey) memcpy(next, store->grey, sizeof(U32) * store->grey_count);
        store->grey = next;
        store->grey_cap = cap;
    }
    store->grey[store->grey_count++] = id.v;
}

void shade_node(Store* store, NodeId id) {
    if (id.v >= store->node_count) return;
    ensure_node_gc(store, store->node_count);
    if (store->gc_phase != GcPhase::Mark) return;
    if (store->node_color[id.v] != (U8)GcColor::White) return;
    store->node_color[id.v] = (U8)GcColor::Grey;
    grey_push(store, id);
}

NodeId alloc_node(Store* store) {
    NodeId id{0};
    if (store->node_free_count > 0) {
        id.v = store->node_free[--store->node_free_count];
        memset(store->nodes[id.v].bytes, 0, kNodeBytes);
    } else {
        if (store->node_count == store->node_cap) {
            U32 cap = store->node_cap ? store->node_cap * 2 : 64;
            Node* next = (Node*)arena_alloc(store->arena, sizeof(Node) * cap, 64);
            if (store->nodes) memcpy(next, store->nodes, sizeof(Node) * store->node_count);
            store->nodes = next;
            store->node_cap = cap;
        }
        id.v = store->node_count++;
        memset(store->nodes[id.v].bytes, 0, kNodeBytes);
    }
    ensure_node_gc(store, store->node_count);
    store->node_mutable[id.v] = 1;
    if (store->node_version_cap < store->node_count) {
        U32 cap = store->node_version_cap ? store->node_version_cap * 2 : 64;
        while (cap < store->node_count) cap *= 2;
        U32* next = (U32*)arena_alloc(store->arena, sizeof(U32) * cap, 4);
        if (store->node_version) memcpy(next, store->node_version, sizeof(U32) * store->node_version_cap);
        store->node_version = next;
        store->node_version_cap = cap;
    }
    store->node_version[id.v] = store->write_gen;
    if (store->gc_phase == GcPhase::Mark) {
        store->node_color[id.v] = (U8)GcColor::Grey;
        grey_push(store, id);
    } else {
        store->node_color[id.v] = (U8)GcColor::Black;
    }
    return id;
}

static NodeId copy_node(Store* store, NodeId src) {
    NodeId id = alloc_node(store);
    memcpy(store->nodes[id.v].bytes, store->nodes[src.v].bytes, kNodeBytes);
    if (id.v < store->node_version_cap) store->node_version[id.v] = store->write_gen;
    retain_leaf_records(store, id);
    return id;
}

NodeId writable(Store* store, NodeId id) {
    if (!store->persist) {
        if (id.v < store->node_version_cap) store->node_version[id.v] = store->write_gen;
        if (store->node_mutable && id.v < store->node_color_cap) store->node_mutable[id.v] = 1;
        return id;
    }
    if (id.v < store->node_version_cap && store->node_version[id.v] == store->write_gen) return id;
    return copy_node(store, id);
}

static SegmentId alloc_segment(Store* store) {
    if (store->segment_free_count > 0) {
        SegmentId id{store->segment_free[--store->segment_free_count]};
        store->segments[id.v].used = 0;
        store->segments[id.v].live_records = 0;
        store->segments[id.v].free = 0;
        return id;
    }
    if (store->segment_count == store->segment_cap) {
        U32 cap = store->segment_cap ? store->segment_cap * 2 : 8;
        Segment* next = (Segment*)arena_alloc(store->arena, sizeof(Segment) * cap, 8);
        if (store->segments) memcpy(next, store->segments, sizeof(Segment) * store->segment_count);
        store->segments = next;
        store->segment_cap = cap;
        U32* freen = (U32*)arena_alloc(store->arena, sizeof(U32) * cap, 4);
        if (store->segment_free) memcpy(freen, store->segment_free, sizeof(U32) * store->segment_free_count);
        store->segment_free = freen;
    }
    SegmentId id{store->segment_count++};
    store->segments[id.v].data = (U8*)arena_alloc(store->arena, kSegmentBytes, 64);
    store->segments[id.v].used = 0;
    store->segments[id.v].live_records = 0;
    store->segments[id.v].free = 0;
    return id;
}

static U8* segment_take(Store* store, U64 bytes, SegmentId* segment) {
    U64 need = bytes ? bytes : 1;
    if (need > kSegmentBytes) {
        *segment = alloc_segment(store);
        store->segments[segment->v].data = (U8*)arena_alloc(store->arena, need, 1);
        store->segments[segment->v].used = (U32)need;
        return store->segments[segment->v].data;
    }
    if (store->segment_count == 0 || store->segments[store->segment_count - 1].free || store->segments[store->segment_count - 1].used + need > kSegmentBytes) {
        *segment = alloc_segment(store);
    } else {
        *segment = SegmentId{store->segment_count - 1};
    }
    Segment* seg = &store->segments[segment->v];
    U8* out = seg->data + seg->used;
    seg->used += (U32)need;
    return out;
}

static void fill_line_starts(Store* store, Record* rec) {
    U32 cap = (U32)rec->bytes + 2;
    rec->line_starts = (U32*)arena_alloc(store->arena, sizeof(U32) * cap, 4);
    rec->line_starts[0] = 0;
    rec->line_count = 1;
    U64 i = 0;
    while (i < rec->bytes) {
        if (rec->data[i] == '\r' || rec->data[i] == '\n') {
            if (rec->data[i] == '\r' && i + 1 < rec->bytes && rec->data[i + 1] == '\n') i += 2;
            else i += 1;
            rec->line_starts[rec->line_count++] = (U32)i;
        } else {
            i += utf8_is_wtf8_surrogate(rec->data, i, rec->bytes) ? 3 : utf8_seq_len(rec->data[i]);
        }
    }
}

static void record_free_push(Store* store, U32 id) {
    if (store->record_free_count == store->record_free_cap) {
        U32 cap = store->record_free_cap ? store->record_free_cap * 2 : 64;
        U32* next = (U32*)arena_alloc(store->arena, sizeof(U32) * cap, 4);
        if (store->record_free) memcpy(next, store->record_free, sizeof(U32) * store->record_free_count);
        store->record_free = next;
        store->record_free_cap = cap;
    }
    store->record_free[store->record_free_count++] = id;
}

static RecordId alloc_record(Store* store, TextDocId doc, const U8* data, U64 bytes, Version version) {
    if (store->record_free_count > 0) {
        RecordId id{store->record_free[--store->record_free_count]};
        Record* rec = &store->records[id.v];
        rec->data = segment_take(store, bytes, &rec->segment);
        if (bytes) memcpy(rec->data, data, bytes);
        rec->bytes = bytes;
        rec->units = utf16_units(data, bytes);
        rec->refs = 0;
        rec->version = version;
        rec->doc = doc;
        fill_line_starts(store, rec);
        store->segments[rec->segment.v].live_records++;
        return id;
    }
    if (store->record_count == store->record_cap) {
        U32 cap = store->record_cap ? store->record_cap * 2 : 32;
        Record* next = (Record*)arena_alloc(store->arena, sizeof(Record) * cap, 16);
        if (store->records) memcpy(next, store->records, sizeof(Record) * store->record_count);
        store->records = next;
        store->record_cap = cap;
    }
    RecordId id{store->record_count++};
    Record* rec = &store->records[id.v];
    rec->data = segment_take(store, bytes, &rec->segment);
    if (bytes) memcpy(rec->data, data, bytes);
    rec->bytes = bytes;
    rec->units = utf16_units(data, bytes);
    rec->refs = 0;
    rec->version = version;
    rec->doc = doc;
    fill_line_starts(store, rec);
    store->segments[rec->segment.v].live_records++;
    return id;
}

static void retain_record(Store* store, RecordId id) {
    if (id.v >= store->record_count) return;
    store->records[id.v].refs++;
}

static void release_record(Store* store, RecordId id) {
    if (id.v >= store->record_count) return;
    Record* rec = &store->records[id.v];
    if (rec->refs == 0) return;
    rec->refs--;
    if (rec->refs == 0) {
        record_free_push(store, id.v);
        if (rec->segment.v < store->segment_count && store->segments[rec->segment.v].live_records > 0) {
            store->segments[rec->segment.v].live_records--;
            if (store->segments[rec->segment.v].live_records == 0) {
                store->segments[rec->segment.v].free = 1;
                store->segment_free[store->segment_free_count++] = rec->segment.v;
            }
        }
    }
}

void release_record_ref(Store* store, RecordId id) {
    release_record(store, id);
}

Doc* find_doc(Store* store, TextDocId id) {
    for (U32 i = 0; i < store->doc_count; i++) {
        if (store->docs[i].id.v == id.v && store->docs[i].open) return &store->docs[i];
    }
    return nullptr;
}

void doc_init_roots(Doc* doc) {
    doc->sentinel.prev = &doc->sentinel;
    doc->sentinel.next = &doc->sentinel;
    doc->ver_count = 0;
}

Root* doc_head(Doc* doc) {
    if (!doc || doc->sentinel.next == &doc->sentinel) return nullptr;
    return doc->sentinel.next;
}

Root* doc_tail(Doc* doc) {
    if (!doc || doc->sentinel.prev == &doc->sentinel) return nullptr;
    return doc->sentinel.prev;
}

DocVer* current(Doc* doc) {
    Root* tail = doc_tail(doc);
    return tail ? &tail->ver : nullptr;
}

DocVer* find_ver(Doc* doc, Version version) {
    if (!doc) return nullptr;
    for (Root* r = doc_tail(doc); r; r = r->prev == &doc->sentinel ? nullptr : r->prev) {
        if (r->ver.live && r->ver.version.v == version.v) return &r->ver;
    }
    return nullptr;
}

static Root* alloc_root(Store* store) {
    if (store->root_free) {
        Root* root = store->root_free;
        store->root_free = root->next;
        memset(root, 0, sizeof(Root));
        return root;
    }
    Root* root = (Root*)arena_alloc(store->arena, sizeof(Root), 8);
    memset(root, 0, sizeof(Root));
    store->root_count++;
    return root;
}

void free_root(Store* store, Root* root) {
    root->prev = nullptr;
    root->next = store->root_free;
    store->root_free = root;
}

DocVer* append_root(Store* store, Doc* doc) {
    Root* root = alloc_root(store);
    Root* tail = doc->sentinel.prev;
    root->prev = tail;
    root->next = &doc->sentinel;
    tail->next = root;
    doc->sentinel.prev = root;
    doc->ver_count++;
    return &root->ver;
}

static void release_tree_leaf_records(Store* store, NodeId id) {
    if (id.v >= store->node_count) return;
    U8* n = node_bytes(store, id);
    if (n[0] == 1) {
        release_leaf_records(store, id);
        return;
    }
    if (n[0] != 2) return;
    for (U32 i = 0; i < n[1]; i++) release_tree_leaf_records(store, NodeId{get_u32(n + 16 + i * 12)});
}

static void release_ver_storage(Store* store, DocVer* ver) {
    if (!ver || !ver->live) return;
    if (ver->form == DocForm::Page) release_page(store, ver->page);
    if (ver->form == DocForm::Tree) release_tree_leaf_records(store, ver->piece_root);
    ver->live = 0;
}

void clear_roots(Store* store, Doc* doc) {
    Root* r = doc_head(doc);
    while (r) {
        Root* next = r->next == &doc->sentinel ? nullptr : r->next;
        release_ver_storage(store, &r->ver);
        free_root(store, r);
        r = next;
    }
    doc_init_roots(doc);
}

static U32 piece_lf(const U8* s, U32 start, U32 end);

void write_piece(U8* e, const Piece& p) {
    memset(e, 0, 32);
    if (p.inline_size) {
        e[0] = 0x80;
        e[1] = p.inline_size;
        memcpy(e + 2, p.inline_text, p.inline_size);
        set_u32(e + 12, (U32)p.unit_len);
        return;
    }
    e[0] = 0;
    set_u32(e + 1, p.record.v);
    set_u32(e + 5, p.start.byte);
    set_u32(e + 9, p.end.byte);
    set_u32(e + 13, (U32)p.unit_len);
    set_u32(e + 17, p.line_feed_cnt);
    set_u32(e + 21, p.start.line);
    set_u32(e + 25, p.end.line);
}

Piece read_piece(const U8* e) {
    Piece p{};
    if (e[0] == 0x80) {
        p.inline_size = e[1];
        if (p.inline_size > 9) p.inline_size = 9;
        memcpy(p.inline_text, e + 2, p.inline_size);
        p.start.byte = 0;
        p.end.byte = p.inline_size;
        p.unit_len = get_u32(e + 12);
        if (p.unit_len == 0) p.unit_len = utf16_units(p.inline_text, p.inline_size);
        p.line_feed_cnt = piece_lf(p.inline_text, 0, p.inline_size);
        return p;
    }
    p.record.v = get_u32(e + 1);
    p.start.byte = get_u32(e + 5);
    p.end.byte = get_u32(e + 9);
    p.unit_len = get_u32(e + 13);
    p.line_feed_cnt = get_u32(e + 17);
    p.start.line = get_u32(e + 21);
    p.end.line = get_u32(e + 25);
    return p;
}

static U32 piece_lf(const U8* s, U32 start, U32 end) {
    U32 lf = 0;
    U32 i = start;
    while (i < end) {
        if (s[i] == '\r' || s[i] == '\n') {
            lf++;
            if (s[i] == '\r' && i + 1 < end && s[i + 1] == '\n') i += 2;
            else i += 1;
        } else {
            i += utf8_is_wtf8_surrogate(s, i, end) ? 3 : utf8_seq_len(s[i]);
        }
    }
    return lf;
}

Piece make_piece(Store* store, RecordId rec, U32 start, U32 end) {
    Record* r = &store->records[rec.v];
    Piece p{};
    p.record = rec;
    p.start.byte = start;
    p.end.byte = end;
    p.unit_len = utf16_units(r->data + start, end - start);
    p.line_feed_cnt = piece_lf(r->data, start, end);
    U32 line = 0;
    while (line + 1 < r->line_count && r->line_starts[line + 1] <= start) line++;
    p.start.line = line;
    p.start.column = (U32)utf16_units(r->data + r->line_starts[line], start - r->line_starts[line]);
    line = 0;
    while (line + 1 < r->line_count && r->line_starts[line + 1] <= end) line++;
    p.end.line = line;
    p.end.column = (U32)utf16_units(r->data + r->line_starts[line], end - r->line_starts[line]);
    return p;
}

Piece make_inline_piece(const U8* text, U32 bytes) {
    Piece p{};
    if (bytes > 9) bytes = 9;
    p.inline_size = (U8)bytes;
    if (bytes) memcpy(p.inline_text, text, bytes);
    p.start.byte = 0;
    p.end.byte = bytes;
    p.unit_len = utf16_units(p.inline_text, bytes);
    p.line_feed_cnt = piece_lf(p.inline_text, 0, bytes);
    return p;
}

const U8* piece_text(Store* store, const Piece& piece, U64* bytes) {
    if (piece.inline_size) {
        *bytes = piece.inline_size;
        return piece.inline_text;
    }
    Record* rec = &store->records[piece.record.v];
    *bytes = piece.end.byte - piece.start.byte;
    return rec->data + piece.start.byte;
}

Piece slice_piece(Store* store, Piece piece, U32 start, U32 end) {
    if (piece.inline_size) return make_inline_piece(piece.inline_text + start, end - start);
    return make_piece(store, piece.record, piece.start.byte + start, piece.start.byte + end);
}

static Piece piece_from_bytes(Store* store, TextDocId doc, Version version, const U8* text, U32 bytes) {
    if (bytes < 10) return make_inline_piece(text, bytes);
    RecordId rec = alloc_record(store, doc, text, bytes, version);
    return make_piece(store, rec, 0, bytes);
}

Piece piece_prefix_units(Store* store, TextDocId doc, Version version, Piece piece, U64 units) {
    U64 src_n = 0;
    const U8* src = piece_text(store, piece, &src_n);
    U32 byte = (U32)utf16_to_byte(src, src_n, units);
    if (utf16_units(src, byte) == units) return slice_piece(store, piece, 0, byte);
    U64 cap = piece.unit_len * 3 + 4;
    U8* text = (U8*)arena_alloc(temp_arena(store), cap, 1);
    U64 n = utf16_encode_wtf8(src, src_n, 0, units, text, cap);
    return piece_from_bytes(store, doc, version, text, (U32)n);
}

Piece piece_suffix_units(Store* store, TextDocId doc, Version version, Piece piece, U64 units) {
    U64 src_n = 0;
    const U8* src = piece_text(store, piece, &src_n);
    U32 byte = (U32)utf16_to_byte(src, src_n, units);
    if (utf16_units(src, byte) == units) return slice_piece(store, piece, byte, (U32)src_n);
    U64 cap = piece.unit_len * 3 + 4;
    U8* text = (U8*)arena_alloc(temp_arena(store), cap, 1);
    U64 n = utf16_encode_wtf8(src, src_n, units, piece.unit_len, text, cap);
    return piece_from_bytes(store, doc, version, text, (U32)n);
}

U32 merge_inline_pieces(Store* store, TextDocId doc, Version version, const Piece* pieces, U32 count, Piece* out) {
    U32 n = 0;
    U32 i = 0;
    while (i < count) {
        if (!pieces[i].inline_size) {
            out[n++] = pieces[i++];
            continue;
        }
        U32 run = 0;
        U32 bytes = 0;
        while (i + run < count && pieces[i + run].inline_size) {
            bytes += pieces[i + run].inline_size;
            run++;
        }
        if (run == 1) {
            out[n++] = pieces[i];
        } else if (bytes < 10) {
            U8 text[9];
            U32 used = 0;
            for (U32 k = 0; k < run; k++) {
                memcpy(text + used, pieces[i + k].inline_text, pieces[i + k].inline_size);
                used += pieces[i + k].inline_size;
            }
            out[n++] = make_inline_piece(text, used);
        } else {
            U8* text = (U8*)arena_alloc(temp_arena(store), bytes, 1);
            U32 used = 0;
            for (U32 k = 0; k < run; k++) {
                memcpy(text + used, pieces[i + k].inline_text, pieces[i + k].inline_size);
                used += pieces[i + k].inline_size;
            }
            RecordId rec = alloc_record(store, doc, text, bytes, version);
            out[n++] = make_piece(store, rec, 0, bytes);
        }
        i += run;
    }
    return n;
}

void scan_text_lines(const U8* text, U64 bytes, LineLeaf* lines, U64* line_count, U64* units_out) {
    U64 lc = 1;
    U64 content = 0;
    U64 units = 0;
    lines[0] = LineLeaf{0, 0, 0, 0, {0, 0, 0, 0, 0}};
    U64 i = 0;
    while (i < bytes) {
        U8 c = text[i];
        if (c == '\r' || c == '\n') {
            lines[lc - 1].content = content;
            lines[lc - 1].eol0 = c;
            lines[lc - 1].eol_len = 1;
            lines[lc - 1].eol1 = 0;
            content = 0;
            units += 1;
            i++;
            if (c == '\r' && i < bytes && text[i] == '\n') {
                lines[lc - 1].eol_len = 2;
                lines[lc - 1].eol1 = '\n';
                units += 1;
                i++;
            }
            lines[lc] = LineLeaf{0, 0, 0, 0, {0, 0, 0, 0, 0}};
            lc++;
        } else {
            U32 w = utf8_unit_width(text, i, bytes);
            U32 len = utf8_is_wtf8_surrogate(text, i, bytes) ? 3 : utf8_seq_len(c);
            if (i + len > bytes) len = 1;
            content += w;
            units += w;
            i += len;
        }
    }
    lines[lc - 1].content = content;
    *line_count = lc;
    *units_out = units;
}

U32 balanced_groups(U32 count, U32 cap, U32 min) {
    if (count <= cap) return 1;
    U32 groups = (count + cap - 1) / cap;
    while (groups > 1 && count < groups * min) groups--;
    return groups;
}

void path_writable(Store* store, Path* path) {
    for (U32 i = 0; i < path->depth; i++) {
        path->frames[i].node = writable(store, path->frames[i].node);
        if (i > 0) {
            U8* parent = node_bytes(store, path->frames[i - 1].node);
            U32 stride = parent[0] == 2 ? 12 : 16;
            set_u32(parent + 16 + path->frames[i - 1].child * stride, path->frames[i].node.v);
        }
    }
}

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
        Piece p = view.piece;
        U64 seen = view.unit_offset;
        U64 piece_end = seen + p.unit_len;
        if (piece_end > start_u && seen < end_u) {
            U64 local_start = start_u > seen ? start_u - seen : 0;
            U64 local_end = end_u < piece_end ? end_u - seen : p.unit_len;
            U64 src_n = 0;
            const U8* src = piece_text(store, p, &src_n);
            U32 byte0 = (U32)utf16_to_byte(src, src_n, local_start);
            U32 byte1 = (U32)utf16_to_byte(src, src_n, local_end);
            U64 start_units = utf16_units(src, byte0);
            U64 end_units = utf16_units(src, byte1);
            if (start_units == local_start && end_units == local_end) {
                U64 n = byte1 - byte0;
                if (written + n > cap) n = cap - written;
                memcpy(out + written, src + byte0, n);
                written += n;
            } else {
                written += utf16_encode_wtf8(src, src_n, local_start, local_end, out + written, cap - written);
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

U64 ver_bytes_of_pieces(Store* store, NodeId root) {
    return piece_bytes_of(store, root);
}

static void retain_tree_leaves(Store* store, NodeId root, U8* seen) {
    if (root.v >= store->node_count || (seen && seen[root.v])) return;
    if (seen) seen[root.v] = 1;
    U8* n = node_bytes(store, root);
    if (n[0] == 1) {
        retain_leaf_records(store, root);
        return;
    }
    if (n[0] != 2) return;
    for (U32 i = 0; i < n[1]; i++) retain_tree_leaves(store, NodeId{get_u32(n + 16 + i * 12)}, seen);
}

void retain_tree_records(Store* store, NodeId root) {
    retain_tree_leaves(store, root, nullptr);
}

void retain_tree_records_unique(Store* store, NodeId root, U8* seen) {
    retain_tree_leaves(store, root, seen);
}

void release_tree_records(Store* store, NodeId root) {
    (void)store;
    (void)root;
}

U32 make_records_from_text(Store* store, TextDocId doc, Version version, const U8* text, U64 bytes, Piece* pieces, U32 piece_cap) {
    if (bytes > 0 && bytes < 10 && piece_cap > 0) {
        pieces[0] = make_inline_piece(text, (U32)bytes);
        return 1;
    }
    U32 piece_count = 0;
    U64 off = 0;
    while (off < bytes && piece_count < piece_cap) {
        U64 chunk = bytes - off;
        if (chunk > kSegmentBytes) chunk = kSegmentBytes;
        while (chunk > 0 && off + chunk < bytes) {
            U8 c = text[off + chunk - 1];
            if (c == '\r' && text[off + chunk] == '\n') {
                if (chunk + 1 <= kSegmentBytes) chunk++;
                else chunk--;
                break;
            }
            if ((text[off + chunk] & 0xC0) == 0x80) {
                chunk--;
                continue;
            }
            break;
        }
        if (chunk == 0) chunk = 1;
        RecordId rec = alloc_record(store, doc, text + off, chunk, version);
        pieces[piece_count++] = make_piece(store, rec, 0, (U32)chunk);
        off += chunk;
    }
    return piece_count;
}

U32 page_cap_for(U64 bytes) {
    if (bytes == 0) return 0;
    for (U32 i = 0; i < 6; i++) {
        if (bytes <= kPageCaps[i]) return kPageCaps[i];
    }
    return 4096;
}

static PageId alloc_page(Store* store, TextDocId doc, Version version, const U8* text, U64 bytes) {
    if (store->page_count == store->page_cap) {
        U32 cap = store->page_cap ? store->page_cap * 2 : 16;
        Page* next = (Page*)arena_alloc(store->arena, sizeof(Page) * cap, 8);
        if (store->pages) memcpy(next, store->pages, sizeof(Page) * store->page_count);
        store->pages = next;
        store->page_cap = cap;
    }
    PageId id{store->page_count++};
    Page* page = &store->pages[id.v];
    page->version = version;
    page->cap = page_cap_for(bytes);
    page->bytes = bytes;
    page->record = alloc_record(store, doc, text, bytes, version);
    page->refs = 0;
    page->live = 1;
    return id;
}

PageId alloc_page_for_demote(Store* store, TextDocId doc, Version version, const U8* text, U64 bytes) {
    return alloc_page(store, doc, version, text, bytes);
}

void retain_page(Store* store, PageId id) {
    if (id.v >= store->page_count) return;
    store->pages[id.v].refs++;
    retain_record(store, store->pages[id.v].record);
}

void release_page(Store* store, PageId id) {
    if (id.v >= store->page_count) return;
    Page* page = &store->pages[id.v];
    if (page->refs > 0) page->refs--;
    release_record(store, page->record);
    if (page->refs == 0) page->live = 0;
}

const U8* page_bytes(Store* store, DocVer* ver, U64* bytes) {
    if (!ver || ver->form != DocForm::Page || ver->page.v >= store->page_count) {
        *bytes = 0;
        return nullptr;
    }
    Record* rec = &store->records[store->pages[ver->page.v].record.v];
    *bytes = rec->bytes;
    return rec->data;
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
        ver->form = DocForm::Page;
        ver->page_cap = page_cap_for(bytes);
        ver->page = alloc_page(store, doc->id, version, text, bytes);
        retain_page(store, ver->page);
        ver->units = store->records[store->pages[ver->page.v].record.v].units;
        LineLeaf* lines = (LineLeaf*)arena_alloc(temp_arena(store), sizeof(LineLeaf) * (bytes + 2), 8);
        U64 lc = 0;
        U64 units = 0;
        scan_text_lines(text, bytes, lines, &lc, &units);
        ver->line_count = lc;
        ver->units = units;
        return true;
    }
    U32 piece_cap = (U32)(bytes / 1024 + 8);
    Piece* pieces = (Piece*)arena_alloc(store->arena, sizeof(Piece) * piece_cap, 8);
    U32 piece_count = make_records_from_text(store, doc->id, version, text, bytes, pieces, piece_cap);
    ver->form = DocForm::Tree;
    ver->piece_root = build_piece_tree_from_pieces(store, pieces, piece_count);
    LineLeaf* lines = (LineLeaf*)arena_alloc(store->arena, sizeof(LineLeaf) * (bytes + 2), 8);
    U64 lc = 0;
    U64 units = 0;
    scan_text_lines(text, bytes, lines, &lc, &units);
    ver->line_root = build_line_tree_from_leaves(store, lines, (U32)lc);
    ver->line_count = lc;
    ver->units = units;
    return true;
}

I64 clamp_offset_ver(Store* store, DocVer* ver, Position position) {
    if (ver->form == DocForm::Empty) return 0;
    if (ver->form == DocForm::Page) {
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
    U64 lc = ver->line_count;
    if (position.line >= (I64)lc) return (I64)ver->units;
    if (position.line < 0) return 0;
    LineLeaf leaf{};
    U64 start = 0;
    line_leaf_at(store, ver->line_root, (U64)position.line, &leaf, &start);
    if (position.character <= 0) return (I64)start;
    U64 next = start + leaf.content;
    U64 offset = start + (U64)position.character;
    if (offset > next) offset = next;
    return (I64)offset;
}

void add_report(Store* store, EditReport report) {
    if (store->report_count == store->report_cap) {
        U32 cap = store->report_cap ? store->report_cap * 2 : 8;
        EditReport* next = (EditReport*)arena_alloc(store->arena, sizeof(EditReport) * cap, 8);
        if (store->reports) memcpy(next, store->reports, sizeof(EditReport) * store->report_count);
        store->reports = next;
        store->report_cap = cap;
    }
    store->reports[store->report_count++] = report;
}

#ifdef TEXTDOC_DEBUG_SLOW
void debug_slow_check(ArcState* state, TextDocId id, const char* when) {
    char err[160];
    err[0] = 0;
    U8 text_ok = store_check_invariants(state, id, err, 160);
    U8 tree_ok = store_check_tree_invariants(state, id, err, 160);
    if (!text_ok || !tree_ok) {
        U8 out[32];
        U64 n = store_get_text(state, id, out, 32);
        fprintf(stderr, "debug_slow %s: %s lines=%llu bytes=%llu text0=%u n=%llu\n", when, err,
                (unsigned long long)store_line_count(state, id), (unsigned long long)store_bytes(state, id),
                n ? out[0] : 0, (unsigned long long)n);
        __builtin_trap();
    }
}
#endif

bool doc_current_is_last(Doc* doc) {
    if (!doc || doc->ver_count == 0) return false;
    U32 live = 0;
    for (Root* r = doc_head(doc); r; r = r->next == &doc->sentinel ? nullptr : r->next) {
        if (r->ver.live) live++;
    }
    DocVer* cur = current(doc);
    return live == 1 && cur && cur->live;
}

}
