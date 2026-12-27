#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "textdoc/invariants.hpp"

#include <stdio.h>

#include <string.h>

namespace textdoc {

static constexpr U32 kPieceLeafCap = 15;
static constexpr U32 kPieceFan = 40;
static constexpr U32 kLineLeafCap = 30;
static constexpr U32 kLineFan = 31;
static constexpr U32 kPathMax = 32;
static constexpr U32 kPieceLeafMin = 7;
static constexpr U32 kPieceFanMin = 20;
static constexpr U32 kLineLeafMin = 15;
static constexpr U32 kLineFanMin = 15;

struct PathFrame {
    NodeId node;
    U32 child;
};

struct Path {
    PathFrame frames[kPathMax];
    U32 depth;
};

struct LineLeaf {
    U64 content;
    U8 eol_len;
    U8 eol0;
    U8 eol1;
    U8 pad[5];
};

struct Node {
    U8 bytes[kNodeBytes];
};

struct Record {
    U8* data;
    U32* line_starts;
    U64 bytes;
    U64 units;
    U32 line_count;
    U32 refs;
    Version version;
    SegmentId segment;
    TextDocId doc;
};

struct Segment {
    U8* data;
    U32 used;
    U32 live_records;
    U8 free;
};

struct DocVer {
    Version version;
    DocForm form;
    NodeId piece_root;
    NodeId line_root;
    U64 units;
    U64 bytes;
    U64 line_count;
    U8 live;
};

struct Root {
    Root* prev;
    Root* next;
    DocVer ver;
};

struct Doc {
    TextDocId id;
    Encoding encoding;
    Root sentinel;
    U32 ver_count;
    U8 open;
    U8 saved;
};

struct Store {
    ArcState* state;
    Arena* arena;
    Node* nodes;
    U32 node_count;
    U32 node_cap;
    U32* node_free;
    U32 node_free_count;
    U32 node_free_cap;
    Record* records;
    U32 record_count;
    U32 record_cap;
    Segment* segments;
    U32 segment_count;
    U32 segment_cap;
    U32* segment_free;
    U32 segment_free_count;
    Doc* docs;
    U32 doc_count;
    U32 doc_cap;
    EditReport* reports;
    U32 report_count;
    U32 report_cap;
    U8* node_color;
    U8* node_mutable;
    U32 node_color_cap;
    U32* grey;
    U32 grey_count;
    U32 grey_cap;
    U32* node_version;
    U32 node_version_cap;
    GcPhase gc_phase;
    U32 sweep_node;
    U32 sweep_record;
    U32 sweep_segment;
    Version write_version;
    Version last_version;
    U32 write_gen;
    U8 persist;
    Root* roots;
    U32 root_count;
    U32 root_cap;
    Root* root_free;
};

static Store* S(ArcState* state) { return arc_state_store(state); }
static Arena* temp_arena(Store* store) { return arc_state_scratch(store->state); }

static void set_u32(U8* p, U32 v) { memcpy(p, &v, 4); }
static U32 get_u32(const U8* p) { U32 v; memcpy(&v, p, 4); return v; }
static void set_u64(U8* p, U64 v) { memcpy(p, &v, 8); }
static U64 get_u64(const U8* p) { U64 v; memcpy(&v, p, 8); return v; }
static U8* node_bytes(Store* store, NodeId id) { return store->nodes[id.v].bytes; }

static void retain_record(Store* store, RecordId id);
static void release_record(Store* store, RecordId id);
static NodeId writable(Store* store, NodeId id);
static NodeId alloc_node(Store* store);
static NodeId copy_node(Store* store, NodeId src);
static U32 piece_count_of(Store* store, NodeId root);
static U64 piece_units_of(Store* store, NodeId root);
static U64 line_tree_count(Store* store, NodeId id);
static bool line_leaf_at(Store* store, NodeId id, U64 line, LineLeaf* out, U64* start_units);
static U64 line_of_offset(Store* store, NodeId id, U64 offset, U64* line_start);
static NodeId piece_at_index(Store* store, NodeId root, U32 index, Piece* out);

static void ensure_node_gc(Store* store, U32 cap) {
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

static void shade_node(Store* store, NodeId id) {
    if (id.v >= store->node_count) return;
    ensure_node_gc(store, store->node_count);
    if (store->gc_phase != GcPhase::Mark) return;
    if (store->node_color[id.v] != (U8)GcColor::White) return;
    store->node_color[id.v] = (U8)GcColor::Grey;
    grey_push(store, id);
}

static NodeId alloc_node(Store* store) {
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
    return id;
}

static NodeId writable(Store* store, NodeId id) {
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
        alloc_segment(store);
    }
    *segment = SegmentId{store->segment_count - 1};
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

static RecordId alloc_record(Store* store, TextDocId doc, const U8* data, U64 bytes, Version version) {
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
    if (rec->refs > 0) rec->refs--;
    if (rec->refs == 0 && rec->segment.v < store->segment_count && store->segments[rec->segment.v].live_records > 0) {
        store->segments[rec->segment.v].live_records--;
        if (store->segments[rec->segment.v].live_records == 0) {
            store->segments[rec->segment.v].free = 1;
            store->segment_free[store->segment_free_count++] = rec->segment.v;
        }
    }
}

static Doc* find_doc(Store* store, TextDocId id) {
    for (U32 i = 0; i < store->doc_count; i++) {
        if (store->docs[i].id.v == id.v && store->docs[i].open) return &store->docs[i];
    }
    return nullptr;
}

static void doc_init_roots(Doc* doc) {
    doc->sentinel.prev = &doc->sentinel;
    doc->sentinel.next = &doc->sentinel;
    doc->ver_count = 0;
}

static Root* doc_head(Doc* doc) {
    if (!doc || doc->sentinel.next == &doc->sentinel) return nullptr;
    return doc->sentinel.next;
}

static Root* doc_tail(Doc* doc) {
    if (!doc || doc->sentinel.prev == &doc->sentinel) return nullptr;
    return doc->sentinel.prev;
}

static DocVer* current(Doc* doc) {
    Root* tail = doc_tail(doc);
    return tail ? &tail->ver : nullptr;
}

static DocVer* find_ver(Doc* doc, Version version) {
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

static void free_root(Store* store, Root* root) {
    root->prev = nullptr;
    root->next = store->root_free;
    store->root_free = root;
}

static DocVer* append_root(Store* store, Doc* doc) {
    Root* root = alloc_root(store);
    Root* tail = doc->sentinel.prev;
    root->prev = tail;
    root->next = &doc->sentinel;
    tail->next = root;
    doc->sentinel.prev = root;
    doc->ver_count++;
    return &root->ver;
}

static void clear_roots(Store* store, Doc* doc) {
    Root* r = doc_head(doc);
    while (r) {
        Root* next = r->next == &doc->sentinel ? nullptr : r->next;
        free_root(store, r);
        r = next;
    }
    doc_init_roots(doc);
}

static void write_piece(U8* e, const Piece& p) {
    set_u32(e + 0, p.record.v);
    set_u32(e + 4, p.start.byte);
    set_u32(e + 8, p.end.byte);
    set_u32(e + 12, (U32)p.unit_len);
    set_u32(e + 16, p.line_feed_cnt);
    set_u32(e + 20, p.start.line);
    set_u32(e + 24, p.start.column);
    set_u32(e + 28, p.end.line);
}

static Piece read_piece(const U8* e) {
    Piece p{};
    p.record.v = get_u32(e + 0);
    p.start.byte = get_u32(e + 4);
    p.end.byte = get_u32(e + 8);
    p.unit_len = get_u32(e + 12);
    p.line_feed_cnt = get_u32(e + 16);
    p.start.line = get_u32(e + 20);
    p.start.column = get_u32(e + 24);
    p.end.line = get_u32(e + 28);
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

static Piece make_piece(Store* store, RecordId rec, U32 start, U32 end) {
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

static void piece_leaf_write(Store* store, NodeId id, const Piece* pieces, U32 count) {
    U8* n = node_bytes(store, id);
    n[0] = 1;
    n[1] = (U8)count;
    U64 units = 0;
    memset(n + 16, 0, kPieceLeafCap * 32);
    for (U32 i = 0; i < count; i++) {
        write_piece(n + 16 + i * 32, pieces[i]);
        units += pieces[i].unit_len;
    }
    set_u64(n + 8, units);
}

static NodeId make_piece_leaf(Store* store, const Piece* pieces, U32 count) {
    NodeId id = alloc_node(store);
    piece_leaf_write(store, id, pieces, count);
    return id;
}

static void refresh_piece_internal(Store* store, NodeId id) {
    U8* n = node_bytes(store, id);
    U64 units = 0;
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{get_u32(n + 16 + i * 12)};
        U64 sum = get_u64(node_bytes(store, child) + 8);
        set_u64(n + 16 + i * 12 + 4, sum);
        units += sum;
    }
    set_u64(n + 8, units);
}

static NodeId make_piece_internal(Store* store, const NodeId* children, U32 count) {
    NodeId id = alloc_node(store);
    U8* n = node_bytes(store, id);
    n[0] = 2;
    n[1] = (U8)count;
    for (U32 i = 0; i < count; i++) set_u32(n + 16 + i * 12, children[i].v);
    refresh_piece_internal(store, id);
    return id;
}

static U32 piece_count_of(Store* store, NodeId root) {
    U8* n = node_bytes(store, root);
    if (n[0] == 1) return n[1];
    U32 count = 0;
    for (U32 i = 0; i < n[1]; i++) count += piece_count_of(store, NodeId{get_u32(n + 16 + i * 12)});
    return count;
}

static U64 piece_units_of(Store* store, NodeId root) {
    return get_u64(node_bytes(store, root) + 8);
}

static NodeId piece_at_index(Store* store, NodeId root, U32 index, Piece* out) {
    U8* n = node_bytes(store, root);
    if (n[0] == 1) {
        if (index >= n[1]) return NodeId{0xFFFFFFFFu};
        *out = read_piece(n + 16 + index * 32);
        return root;
    }
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{get_u32(n + 16 + i * 12)};
        U32 c = piece_count_of(store, child);
        if (index < c) return piece_at_index(store, child, index, out);
        index -= c;
    }
    return NodeId{0xFFFFFFFFu};
}

static void write_line_leaf(Store* store, NodeId id, const LineLeaf* lines, U32 count) {
    U8* n = node_bytes(store, id);
    n[0] = 3;
    n[1] = (U8)count;
    U64 units = 0;
    memset(n + 16, 0, kLineLeafCap * 16);
    for (U32 i = 0; i < count; i++) {
        U8* e = n + 16 + i * 16;
        set_u64(e, lines[i].content);
        e[8] = lines[i].eol_len;
        e[9] = lines[i].eol0;
        e[10] = lines[i].eol1;
        units += lines[i].content + lines[i].eol_len;
    }
    set_u64(n + 8, units);
    set_u32(n + 4, count);
}

static NodeId make_line_leaf(Store* store, const LineLeaf* lines, U32 count) {
    NodeId id = alloc_node(store);
    write_line_leaf(store, id, lines, count);
    return id;
}

static void refresh_line_internal(Store* store, NodeId id) {
    U8* n = node_bytes(store, id);
    U64 units = 0;
    U32 lines = 0;
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{get_u32(n + 16 + i * 16)};
        U8* c = node_bytes(store, child);
        U32 ls = c[0] == 3 ? c[1] : get_u32(c + 4);
        U64 us = get_u64(c + 8);
        set_u32(n + 16 + i * 16 + 4, ls);
        set_u64(n + 16 + i * 16 + 8, us);
        units += us;
        lines += ls;
    }
    set_u64(n + 8, units);
    set_u32(n + 4, lines);
}

static NodeId make_line_internal(Store* store, const NodeId* children, U32 count) {
    NodeId id = alloc_node(store);
    U8* n = node_bytes(store, id);
    n[0] = 4;
    n[1] = (U8)count;
    for (U32 i = 0; i < count; i++) set_u32(n + 16 + i * 16, children[i].v);
    refresh_line_internal(store, id);
    return id;
}

static bool line_leaf_at(Store* store, NodeId id, U64 line, LineLeaf* out, U64* start_units) {
    U8* n = node_bytes(store, id);
    if (n[0] == 3) {
        if (line >= n[1]) return false;
        U64 off = 0;
        for (U32 i = 0; i < n[1]; i++) {
            U8* e = n + 16 + i * 16;
            if (i == line) {
                out->content = get_u64(e);
                out->eol_len = e[8];
                out->eol0 = e[9];
                out->eol1 = e[10];
                *start_units = off;
                return true;
            }
            off += get_u64(e) + e[8];
        }
        return false;
    }
    U64 seen_lines = 0;
    U64 seen_units = 0;
    for (U32 i = 0; i < n[1]; i++) {
        U8* e = n + 16 + i * 16;
        U32 ls = get_u32(e + 4);
        U64 us = get_u64(e + 8);
        if (line < seen_lines + ls) {
            U64 local = 0;
            bool ok = line_leaf_at(store, NodeId{get_u32(e)}, line - seen_lines, out, &local);
            *start_units = seen_units + local;
            return ok;
        }
        seen_lines += ls;
        seen_units += us;
    }
    return false;
}

static U64 line_tree_count(Store* store, NodeId id) {
    U8* n = node_bytes(store, id);
    if (n[0] == 3) return n[1];
    return get_u32(n + 4);
}

static U64 line_of_offset(Store* store, NodeId id, U64 offset, U64* line_start) {
    U8* n = node_bytes(store, id);
    if (n[0] == 3) {
        U64 off = 0;
        for (U32 i = 0; i < n[1]; i++) {
            U8* e = n + 16 + i * 16;
            U64 len = get_u64(e) + e[8];
            if (i + 1 == n[1] || offset < off + len) {
                *line_start = off;
                return i;
            }
            off += len;
        }
        *line_start = 0;
        return 0;
    }
    U64 seen_lines = 0;
    U64 seen_units = 0;
    for (U32 i = 0; i < n[1]; i++) {
        U8* e = n + 16 + i * 16;
        U64 us = get_u64(e + 8);
        U32 ls = get_u32(e + 4);
        if (i + 1 == n[1] || offset < seen_units + us) {
            U64 local_start = 0;
            U64 line = line_of_offset(store, NodeId{get_u32(e)}, offset - seen_units, &local_start);
            *line_start = seen_units + local_start;
            return seen_lines + line;
        }
        seen_units += us;
        seen_lines += ls;
    }
    *line_start = 0;
    return 0;
}

static void scan_text_lines(const U8* text, U64 bytes, LineLeaf* lines, U64* line_count, U64* units_out) {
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

static U32 balanced_groups(U32 count, U32 cap, U32 min);

static NodeId build_piece_level_nodes(Store* store, const NodeId* nodes, U32 count) {
    if (count <= kPieceFan) return make_piece_internal(store, nodes, count);
    U32 groups = balanced_groups(count, kPieceFan, kPieceFanMin);
    NodeId* parents = (NodeId*)arena_alloc(temp_arena(store), sizeof(NodeId) * groups, 4);
    U32 begin = 0;
    for (U32 g = 0; g < groups; g++) {
        U32 n = (count - begin) / (groups - g);
        if (n < kPieceFanMin) n = kPieceFanMin;
        if (n > kPieceFan) n = kPieceFan;
        parents[g] = make_piece_internal(store, nodes + begin, n);
        begin += n;
    }
    return build_piece_level_nodes(store, parents, groups);
}

static U32 balanced_groups(U32 count, U32 cap, U32 min) {
    if (count <= cap) return 1;
    U32 groups = (count + cap - 1) / cap;
    while (groups > 1 && count < groups * min) groups--;
    return groups;
}

static NodeId build_piece_tree_from_pieces(Store* store, const Piece* pieces, U32 count) {
    if (count == 0) {
        Piece empty{};
        return make_piece_leaf(store, &empty, 0);
    }
    if (count <= kPieceLeafCap) return make_piece_leaf(store, pieces, count);
    U32 leaf_count = balanced_groups(count, kPieceLeafCap, kPieceLeafMin);
    NodeId* leaves = (NodeId*)arena_alloc(temp_arena(store), sizeof(NodeId) * leaf_count, 4);
    U32 begin = 0;
    for (U32 i = 0; i < leaf_count; i++) {
        U32 n = (count - begin) / (leaf_count - i);
        if (n < kPieceLeafMin) n = kPieceLeafMin;
        if (n > kPieceLeafCap) n = kPieceLeafCap;
        leaves[i] = make_piece_leaf(store, pieces + begin, n);
        begin += n;
    }
    return build_piece_level_nodes(store, leaves, leaf_count);
}

static NodeId build_line_level_nodes(Store* store, const NodeId* nodes, U32 count) {
    if (count <= kLineFan) return make_line_internal(store, nodes, count);
    U32 groups = balanced_groups(count, kLineFan, kLineFanMin);
    NodeId* parents = (NodeId*)arena_alloc(temp_arena(store), sizeof(NodeId) * groups, 4);
    U32 begin = 0;
    for (U32 g = 0; g < groups; g++) {
        U32 n = (count - begin) / (groups - g);
        if (n < kLineFanMin) n = kLineFanMin;
        if (n > kLineFan) n = kLineFan;
        parents[g] = make_line_internal(store, nodes + begin, n);
        begin += n;
    }
    return build_line_level_nodes(store, parents, groups);
}

static NodeId build_line_tree_from_leaves(Store* store, const LineLeaf* lines, U32 count) {
    if (count == 0) {
        LineLeaf empty{0, 0, 0, 0, {0, 0, 0, 0, 0}};
        return make_line_leaf(store, &empty, 1);
    }
    if (count <= kLineLeafCap) return make_line_leaf(store, lines, count);
    U32 leaf_count = balanced_groups(count, kLineLeafCap, kLineLeafMin);
    NodeId* leaves = (NodeId*)arena_alloc(temp_arena(store), sizeof(NodeId) * leaf_count, 4);
    U32 begin = 0;
    for (U32 i = 0; i < leaf_count; i++) {
        U32 n = (count - begin) / (leaf_count - i);
        if (n < kLineLeafMin) n = kLineLeafMin;
        if (n > kLineLeafCap) n = kLineLeafCap;
        leaves[i] = make_line_leaf(store, lines + begin, n);
        begin += n;
    }
    return build_line_level_nodes(store, leaves, leaf_count);
}

static void path_writable(Store* store, Path* path) {
    for (U32 i = 0; i < path->depth; i++) {
        path->frames[i].node = writable(store, path->frames[i].node);
        if (i > 0) {
            U8* parent = node_bytes(store, path->frames[i - 1].node);
            U32 stride = parent[0] == 2 ? 12 : 16;
            set_u32(parent + 16 + path->frames[i - 1].child * stride, path->frames[i].node.v);
        }
    }
}

static void piece_seek_units(Store* store, NodeId root, U64 offset, Path* path, U32* leaf_index, U64* local, U64* leaf_base) {
    path->depth = 0;
    NodeId cur = root;
    U64 base = 0;
    while (path->depth < kPathMax) {
        path->frames[path->depth].node = cur;
        path->frames[path->depth].child = 0;
        U8* n = node_bytes(store, cur);
        if (n[0] == 1) {
            U64 seen = 0;
            for (U32 i = 0; i < n[1]; i++) {
                Piece p = read_piece(n + 16 + i * 32);
                if (i + 1 == n[1] || offset < base + seen + p.unit_len) {
                    *leaf_index = i;
                    *local = offset > base + seen ? offset - (base + seen) : 0;
                    if (*local > p.unit_len) *local = p.unit_len;
                    path->frames[path->depth].child = i;
                    path->depth++;
                    *leaf_base = base;
                    return;
                }
                seen += p.unit_len;
            }
            *leaf_index = 0;
            *local = 0;
            *leaf_base = base;
            path->depth++;
            return;
        }
        U64 seen = 0;
        for (U32 i = 0; i < n[1]; i++) {
            U64 sum = get_u64(n + 16 + i * 12 + 4);
            if (i + 1 == n[1] || offset < base + seen + sum) {
                path->frames[path->depth].child = i;
                cur = NodeId{get_u32(n + 16 + i * 12)};
                base += seen;
                break;
            }
            seen += sum;
        }
        path->depth++;
    }
}

static void line_seek(Store* store, NodeId root, U64 line, Path* path, U32* leaf_index) {
    path->depth = 0;
    NodeId cur = root;
    while (path->depth < kPathMax) {
        path->frames[path->depth].node = cur;
        U8* n = node_bytes(store, cur);
        if (n[0] == 3) {
            *leaf_index = line < n[1] ? (U32)line : (n[1] ? n[1] - 1 : 0);
            path->frames[path->depth].child = *leaf_index;
            path->depth++;
            return;
        }
        U32 seen = 0;
        for (U32 i = 0; i < n[1]; i++) {
            U32 ls = get_u32(n + 16 + i * 16 + 4);
            if (i + 1 == n[1] || line < seen + ls) {
                path->frames[path->depth].child = i;
                cur = NodeId{get_u32(n + 16 + i * 16)};
                line -= seen;
                break;
            }
            seen += ls;
        }
        path->depth++;
    }
}

static bool path_next_leaf(Store* store, Path* path) {
    if (path->depth < 2) return false;
    U32 d = path->depth - 2;
    while (true) {
        U8* parent = node_bytes(store, path->frames[d].node);
        if (path->frames[d].child + 1 < parent[1]) {
            path->frames[d].child++;
            NodeId cur{get_u32(parent + 16 + path->frames[d].child * (parent[0] == 2 ? 12 : 16))};
            path->depth = d + 1;
            while (path->depth < kPathMax) {
                path->frames[path->depth].node = cur;
                U8* n = node_bytes(store, cur);
                if (n[0] == 1 || n[0] == 3) {
                    path->frames[path->depth].child = 0;
                    path->depth++;
                    return true;
                }
                path->frames[path->depth].child = 0;
                cur = NodeId{get_u32(n + 16)};
                path->depth++;
            }
            return false;
        }
        if (d == 0) return false;
        d--;
    }
}

static bool path_prev_leaf(Store* store, Path* path) {
    if (path->depth < 2) return false;
    U32 d = path->depth - 2;
    while (true) {
        U8* parent = node_bytes(store, path->frames[d].node);
        if (path->frames[d].child > 0) {
            path->frames[d].child--;
            NodeId cur{get_u32(parent + 16 + path->frames[d].child * (parent[0] == 2 ? 12 : 16))};
            path->depth = d + 1;
            while (path->depth < kPathMax) {
                path->frames[path->depth].node = cur;
                U8* n = node_bytes(store, cur);
                if (n[0] == 1 || n[0] == 3) {
                    path->frames[path->depth].child = n[1] ? n[1] - 1 : 0;
                    path->depth++;
                    return true;
                }
                U32 last = n[1] ? n[1] - 1 : 0;
                path->frames[path->depth].child = last;
                cur = NodeId{get_u32(n + 16 + last * (n[0] == 2 ? 12 : 16))};
                path->depth++;
            }
            return false;
        }
        if (d == 0) return false;
        d--;
    }
}

static void refresh_piece_path(Store* store, Path* path) {
    for (U32 i = path->depth; i > 1; i--) {
        path->frames[i - 2].node = writable(store, path->frames[i - 2].node);
        if (i > 2) {
            U8* gp = node_bytes(store, path->frames[i - 3].node);
            set_u32(gp + 16 + path->frames[i - 3].child * 12, path->frames[i - 2].node.v);
        }
        U8* parent = node_bytes(store, path->frames[i - 2].node);
        set_u32(parent + 16 + path->frames[i - 2].child * 12, path->frames[i - 1].node.v);
        refresh_piece_internal(store, path->frames[i - 2].node);
    }
}

static void refresh_line_path(Store* store, Path* path) {
    for (U32 i = path->depth; i > 1; i--) {
        path->frames[i - 2].node = writable(store, path->frames[i - 2].node);
        if (i > 2) {
            U8* gp = node_bytes(store, path->frames[i - 3].node);
            set_u32(gp + 16 + path->frames[i - 3].child * 16, path->frames[i - 2].node.v);
        }
        U8* parent = node_bytes(store, path->frames[i - 2].node);
        set_u32(parent + 16 + path->frames[i - 2].child * 16, path->frames[i - 1].node.v);
        refresh_line_internal(store, path->frames[i - 2].node);
    }
}

static NodeId piece_collapse_root(Store* store, NodeId root) {
    U8* n = node_bytes(store, root);
    while (n[0] == 2 && n[1] == 1) {
        root = NodeId{get_u32(n + 16)};
        n = node_bytes(store, root);
    }
    return root;
}

static NodeId line_collapse_root(Store* store, NodeId root) {
    U8* n = node_bytes(store, root);
    while (n[0] == 4 && n[1] == 1) {
        root = NodeId{get_u32(n + 16)};
        n = node_bytes(store, root);
    }
    return root;
}

static U32 read_piece_leaf(Store* store, NodeId leaf, Piece* out) {
    U8* n = node_bytes(store, leaf);
    U32 count = n[1];
    for (U32 i = 0; i < count; i++) out[i] = read_piece(n + 16 + i * 32);
    return count;
}

static U32 read_line_leaf_slots(Store* store, NodeId leaf, LineLeaf* out) {
    U8* n = node_bytes(store, leaf);
    U32 count = n[1];
    for (U32 i = 0; i < count; i++) {
        U8* e = n + 16 + i * 16;
        out[i] = LineLeaf{get_u64(e), e[8], e[9], e[10], {0, 0, 0, 0, 0}};
    }
    return count;
}

static NodeId piece_install_leaf_nodes(Store* store, Path* path, const NodeId* leaves, U32 leaf_count) {
    if (path->depth == 1) {
        if (leaf_count == 1) return leaves[0];
        return build_piece_level_nodes(store, leaves, leaf_count);
    }
    NodeId parent_id = writable(store, path->frames[path->depth - 2].node);
    path->frames[path->depth - 2].node = parent_id;
    U8* parent = node_bytes(store, parent_id);
    U32 child = path->frames[path->depth - 2].child;
    U32 old_count = parent[1];
    if (old_count - 1 + leaf_count <= kPieceFan) {
        NodeId kids[kPieceFan];
        U32 n = 0;
        for (U32 i = 0; i < child; i++) kids[n++] = NodeId{get_u32(parent + 16 + i * 12)};
        for (U32 i = 0; i < leaf_count; i++) kids[n++] = leaves[i];
        for (U32 i = child + 1; i < old_count; i++) kids[n++] = NodeId{get_u32(parent + 16 + i * 12)};
        parent[1] = (U8)n;
        for (U32 i = 0; i < n; i++) set_u32(parent + 16 + i * 12, kids[i].v);
        refresh_piece_internal(store, parent_id);
        path->frames[path->depth - 1].node = leaves[0];
        refresh_piece_path(store, path);
        return piece_collapse_root(store, path->frames[0].node);
    }
    NodeId kids[kPieceFan + 16];
    U32 n = 0;
    for (U32 i = 0; i < child; i++) kids[n++] = NodeId{get_u32(parent + 16 + i * 12)};
    for (U32 i = 0; i < leaf_count; i++) kids[n++] = leaves[i];
    for (U32 i = child + 1; i < old_count; i++) kids[n++] = NodeId{get_u32(parent + 16 + i * 12)};
    U32 mid = n / 2;
    NodeId left = make_piece_internal(store, kids, mid);
    NodeId right = make_piece_internal(store, kids + mid, n - mid);
    if (path->depth == 2) {
        NodeId roots[2] = {left, right};
        return make_piece_internal(store, roots, 2);
    }
    path->frames[path->depth - 2].node = left;
    NodeId extra[2] = {left, right};
    Path up = *path;
    up.depth = path->depth - 1;
    return piece_install_leaf_nodes(store, &up, extra, 2);
}

static NodeId piece_rewrite_one_leaf(Store* store, NodeId root, Path* path, const Piece* pieces, U32 count) {
    path_writable(store, path);
    NodeId leaf = path->frames[path->depth - 1].node;
    if (count <= kPieceLeafCap) {
        if (count == 0) {
            Piece empty{};
            piece_leaf_write(store, leaf, &empty, 0);
        } else {
            piece_leaf_write(store, leaf, pieces, count);
        }
        refresh_piece_path(store, path);
        NodeId out = path->depth ? path->frames[0].node : root;
        return piece_collapse_root(store, out);
    }
    U32 leaf_count = balanced_groups(count, kPieceLeafCap, kPieceLeafMin);
    NodeId* leaves = (NodeId*)arena_alloc(temp_arena(store), sizeof(NodeId) * leaf_count, 4);
    U32 begin = 0;
    for (U32 i = 0; i < leaf_count; i++) {
        U32 n = (count - begin) / (leaf_count - i);
        if (n < kPieceLeafMin) n = kPieceLeafMin;
        if (n > kPieceLeafCap) n = kPieceLeafCap;
        leaves[i] = make_piece_leaf(store, pieces + begin, n);
        begin += n;
    }
    return piece_install_leaf_nodes(store, path, leaves, leaf_count);
}

static U32 splice_piece_list(Store* store, const Piece* old_pieces, U32 old_count, U64 base, U64 start, U64 end, const Piece* added, U32 added_count, Piece* out) {
    U32 n = 0;
    U64 seen = base;
    U8 placed = 0;
    for (U32 i = 0; i < old_count; i++) {
        Piece p = old_pieces[i];
        U64 piece_end = seen + p.unit_len;
        if (p.unit_len == 0) {
            seen = piece_end;
            continue;
        }
        if (piece_end <= start || (start < end && seen >= end) || (start == end && seen >= start && placed)) {
            out[n++] = p;
            seen = piece_end;
            continue;
        }
        if (start == end && seen >= start) {
            for (U32 a = 0; a < added_count; a++) out[n++] = added[a];
            placed = 1;
            out[n++] = p;
            seen = piece_end;
            continue;
        }
        if (seen < start) {
            Record* rec = &store->records[p.record.v];
            U32 byte = p.start.byte + (U32)utf16_to_byte(rec->data + p.start.byte, p.end.byte - p.start.byte, start - seen);
            if (byte > p.start.byte) out[n++] = make_piece(store, p.record, p.start.byte, byte);
        }
        if (!placed) {
            for (U32 a = 0; a < added_count; a++) out[n++] = added[a];
            placed = 1;
        }
        if (piece_end > end) {
            Record* rec = &store->records[p.record.v];
            U32 byte = p.start.byte + (U32)utf16_to_byte(rec->data + p.start.byte, p.end.byte - p.start.byte, end - seen);
            if (byte < p.end.byte) out[n++] = make_piece(store, p.record, byte, p.end.byte);
        }
        seen = piece_end;
    }
    if (!placed) {
        for (U32 a = 0; a < added_count; a++) out[n++] = added[a];
    }
    return n;
}

static NodeId piece_child_at(Store* store, NodeId parent, U32 index) {
    return NodeId{get_u32(node_bytes(store, parent) + 16 + index * 12)};
}

static void piece_set_child(Store* store, NodeId parent, U32 index, NodeId child) {
    set_u32(node_bytes(store, parent) + 16 + index * 12, child.v);
}

static void piece_remove_child(Store* store, NodeId parent, U32 index) {
    U8* n = node_bytes(store, parent);
    U32 count = n[1];
    if (index >= count) return;
    for (U32 i = index; i + 1 < count; i++) memcpy(n + 16 + i * 12, n + 16 + (i + 1) * 12, 12);
    n[1] = (U8)(count - 1);
    refresh_piece_internal(store, parent);
}

static void piece_insert_child(Store* store, NodeId parent, U32 index, NodeId child) {
    U8* n = node_bytes(store, parent);
    U32 count = n[1];
    for (U32 i = count; i > index; i--) memcpy(n + 16 + i * 12, n + 16 + (i - 1) * 12, 12);
    set_u32(n + 16 + index * 12, child.v);
    n[1] = (U8)(count + 1);
    refresh_piece_internal(store, parent);
}

static U32 piece_node_count(Store* store, NodeId id) { return node_bytes(store, id)[1]; }

static void piece_borrow_from_right(Store* store, NodeId left, NodeId right, U8 left_is_leaf) {
    left = writable(store, left);
    right = writable(store, right);
    if (left_is_leaf) {
        Piece a[kPieceLeafCap + 1];
        Piece b[kPieceLeafCap];
        U32 na = read_piece_leaf(store, left, a);
        U32 nb = read_piece_leaf(store, right, b);
        a[na++] = b[0];
        for (U32 i = 1; i < nb; i++) b[i - 1] = b[i];
        piece_leaf_write(store, left, a, na);
        piece_leaf_write(store, right, b, nb - 1);
    } else {
        U8* l = node_bytes(store, left);
        U8* r = node_bytes(store, right);
        piece_set_child(store, left, l[1], piece_child_at(store, right, 0));
        l[1] = (U8)(l[1] + 1);
        for (U32 i = 1; i < r[1]; i++) memcpy(r + 16 + (i - 1) * 12, r + 16 + i * 12, 12);
        r[1] = (U8)(r[1] - 1);
        refresh_piece_internal(store, left);
        refresh_piece_internal(store, right);
    }
}

static void piece_borrow_from_left(Store* store, NodeId left, NodeId right, U8 right_is_leaf) {
    left = writable(store, left);
    right = writable(store, right);
    if (right_is_leaf) {
        Piece a[kPieceLeafCap];
        Piece b[kPieceLeafCap + 1];
        U32 na = read_piece_leaf(store, left, a);
        U32 nb = read_piece_leaf(store, right, b);
        for (U32 i = nb; i > 0; i--) b[i] = b[i - 1];
        b[0] = a[na - 1];
        piece_leaf_write(store, left, a, na - 1);
        piece_leaf_write(store, right, b, nb + 1);
    } else {
        U8* l = node_bytes(store, left);
        U8* r = node_bytes(store, right);
        for (U32 i = r[1]; i > 0; i--) memcpy(r + 16 + i * 12, r + 16 + (i - 1) * 12, 12);
        piece_set_child(store, right, 0, piece_child_at(store, left, l[1] - 1));
        r[1] = (U8)(r[1] + 1);
        l[1] = (U8)(l[1] - 1);
        refresh_piece_internal(store, left);
        refresh_piece_internal(store, right);
    }
}

static void piece_merge_into_left(Store* store, NodeId left, NodeId right, U8 leaf) {
    left = writable(store, left);
    right = writable(store, right);
    if (leaf) {
        Piece a[kPieceLeafCap * 2];
        U32 na = read_piece_leaf(store, left, a);
        U32 nb = read_piece_leaf(store, right, a + na);
        piece_leaf_write(store, left, a, na + nb);
    } else {
        U8* l = node_bytes(store, left);
        U8* r = node_bytes(store, right);
        U32 base = l[1];
        for (U32 i = 0; i < r[1]; i++) piece_set_child(store, left, base + i, piece_child_at(store, right, i));
        l[1] = (U8)(base + r[1]);
        refresh_piece_internal(store, left);
    }
}

static NodeId piece_rebalance_at(Store* store, NodeId root, U64 offset) {
    if (node_bytes(store, root)[0] == 1) return root;
    for (U32 guard = 0; guard < 64; guard++) {
        Path path{};
        U32 leaf_index = 0;
        U64 local = 0;
        U64 leaf_base = 0;
        U64 units = piece_units_of(store, root);
        if (offset > units) offset = units;
        piece_seek_units(store, root, offset, &path, &leaf_index, &local, &leaf_base);
        path_writable(store, &path);
        root = path.frames[0].node;
        U8 changed = 0;
        for (U32 d = path.depth - 1; d > 0; d--) {
            NodeId node = path.frames[d].node;
            NodeId parent = writable(store, path.frames[d - 1].node);
            path.frames[d - 1].node = parent;
            if (d > 1) piece_set_child(store, path.frames[d - 2].node, path.frames[d - 2].child, parent);
            U32 index = path.frames[d - 1].child;
            U8* pn = node_bytes(store, parent);
            U8 leaf = node_bytes(store, node)[0] == 1;
            U32 min = leaf ? kPieceLeafMin : kPieceFanMin;
            U32 cap = leaf ? kPieceLeafCap : kPieceFan;
            U32 count = piece_node_count(store, node);
            if (count == 0 && pn[1] > 1) {
                piece_remove_child(store, parent, index);
                changed = 1;
                break;
            }
            if (d == 1 && pn[1] == 1) break;
            if (count >= min) {
                refresh_piece_internal(store, parent);
                continue;
            }
            if (index + 1 < pn[1]) {
                NodeId right = writable(store, piece_child_at(store, parent, index + 1));
                piece_set_child(store, parent, index + 1, right);
                U32 rc = piece_node_count(store, right);
                if (rc > min) {
                    piece_borrow_from_right(store, node, right, leaf);
                    refresh_piece_internal(store, parent);
                    changed = 1;
                    break;
                }
                if (count + rc <= cap) {
                    piece_merge_into_left(store, node, right, leaf);
                    piece_remove_child(store, parent, index + 1);
                    changed = 1;
                    break;
                }
            }
            if (index > 0) {
                NodeId left = writable(store, piece_child_at(store, parent, index - 1));
                piece_set_child(store, parent, index - 1, left);
                U32 lc = piece_node_count(store, left);
                if (lc > min) {
                    piece_borrow_from_left(store, left, node, leaf);
                    refresh_piece_internal(store, parent);
                    changed = 1;
                    break;
                }
                if (lc + count <= cap) {
                    piece_merge_into_left(store, left, node, leaf);
                    piece_remove_child(store, parent, index);
                    changed = 1;
                    break;
                }
            }
            refresh_piece_internal(store, parent);
        }
        root = piece_collapse_root(store, path.frames[0].node);
        if (!changed) break;
    }
    return piece_collapse_root(store, root);
}

static NodeId line_child_at(Store* store, NodeId parent, U32 index) {
    return NodeId{get_u32(node_bytes(store, parent) + 16 + index * 16)};
}

static void line_set_child(Store* store, NodeId parent, U32 index, NodeId child) {
    set_u32(node_bytes(store, parent) + 16 + index * 16, child.v);
}

static void line_remove_child(Store* store, NodeId parent, U32 index) {
    U8* n = node_bytes(store, parent);
    U32 count = n[1];
    if (index >= count) return;
    for (U32 i = index; i + 1 < count; i++) memcpy(n + 16 + i * 16, n + 16 + (i + 1) * 16, 16);
    n[1] = (U8)(count - 1);
    refresh_line_internal(store, parent);
}

static U32 line_node_count(Store* store, NodeId id) { return node_bytes(store, id)[1]; }

static void line_borrow_from_right(Store* store, NodeId left, NodeId right, U8 left_is_leaf) {
    left = writable(store, left);
    right = writable(store, right);
    if (left_is_leaf) {
        LineLeaf a[kLineLeafCap + 1];
        LineLeaf b[kLineLeafCap];
        U32 na = read_line_leaf_slots(store, left, a);
        U32 nb = read_line_leaf_slots(store, right, b);
        a[na++] = b[0];
        for (U32 i = 1; i < nb; i++) b[i - 1] = b[i];
        write_line_leaf(store, left, a, na);
        write_line_leaf(store, right, b, nb - 1);
    } else {
        U8* l = node_bytes(store, left);
        U8* r = node_bytes(store, right);
        line_set_child(store, left, l[1], line_child_at(store, right, 0));
        l[1] = (U8)(l[1] + 1);
        for (U32 i = 1; i < r[1]; i++) memcpy(r + 16 + (i - 1) * 16, r + 16 + i * 16, 16);
        r[1] = (U8)(r[1] - 1);
        refresh_line_internal(store, left);
        refresh_line_internal(store, right);
    }
}

static void line_borrow_from_left(Store* store, NodeId left, NodeId right, U8 right_is_leaf) {
    left = writable(store, left);
    right = writable(store, right);
    if (right_is_leaf) {
        LineLeaf a[kLineLeafCap];
        LineLeaf b[kLineLeafCap + 1];
        U32 na = read_line_leaf_slots(store, left, a);
        U32 nb = read_line_leaf_slots(store, right, b);
        for (U32 i = nb; i > 0; i--) b[i] = b[i - 1];
        b[0] = a[na - 1];
        write_line_leaf(store, left, a, na - 1);
        write_line_leaf(store, right, b, nb + 1);
    } else {
        U8* l = node_bytes(store, left);
        U8* r = node_bytes(store, right);
        for (U32 i = r[1]; i > 0; i--) memcpy(r + 16 + i * 16, r + 16 + (i - 1) * 16, 16);
        line_set_child(store, right, 0, line_child_at(store, left, l[1] - 1));
        r[1] = (U8)(r[1] + 1);
        l[1] = (U8)(l[1] - 1);
        refresh_line_internal(store, left);
        refresh_line_internal(store, right);
    }
}

static void line_merge_into_left(Store* store, NodeId left, NodeId right, U8 leaf) {
    left = writable(store, left);
    right = writable(store, right);
    if (leaf) {
        LineLeaf a[kLineLeafCap * 2];
        U32 na = read_line_leaf_slots(store, left, a);
        U32 nb = read_line_leaf_slots(store, right, a + na);
        write_line_leaf(store, left, a, na + nb);
    } else {
        U8* l = node_bytes(store, left);
        U8* r = node_bytes(store, right);
        U32 base = l[1];
        for (U32 i = 0; i < r[1]; i++) line_set_child(store, left, base + i, line_child_at(store, right, i));
        l[1] = (U8)(base + r[1]);
        refresh_line_internal(store, left);
    }
}

static NodeId line_rebalance_at(Store* store, NodeId root, U64 line) {
    if (node_bytes(store, root)[0] == 3) return root;
    for (U32 guard = 0; guard < 64; guard++) {
        Path path{};
        U32 leaf_index = 0;
        U64 lines = line_tree_count(store, root);
        if (lines == 0) return root;
        if (line >= lines) line = lines - 1;
        line_seek(store, root, line, &path, &leaf_index);
        path_writable(store, &path);
        root = path.frames[0].node;
        U8 changed = 0;
        for (U32 d = path.depth - 1; d > 0; d--) {
            NodeId node = path.frames[d].node;
            NodeId parent = writable(store, path.frames[d - 1].node);
            path.frames[d - 1].node = parent;
            if (d > 1) line_set_child(store, path.frames[d - 2].node, path.frames[d - 2].child, parent);
            U32 index = path.frames[d - 1].child;
            U8* pn = node_bytes(store, parent);
            U8 leaf = node_bytes(store, node)[0] == 3;
            U32 min = leaf ? kLineLeafMin : kLineFanMin;
            U32 cap = leaf ? kLineLeafCap : kLineFan;
            U32 count = line_node_count(store, node);
            if (d == 1 && pn[1] == 1) break;
            if (count >= min) {
                refresh_line_internal(store, parent);
                continue;
            }
            if (index + 1 < pn[1]) {
                NodeId right = writable(store, line_child_at(store, parent, index + 1));
                line_set_child(store, parent, index + 1, right);
                U32 rc = line_node_count(store, right);
                if (rc > min) {
                    line_borrow_from_right(store, node, right, leaf);
                    refresh_line_internal(store, parent);
                    changed = 1;
                    break;
                }
                if (count + rc <= cap) {
                    line_merge_into_left(store, node, right, leaf);
                    line_remove_child(store, parent, index + 1);
                    changed = 1;
                    break;
                }
            }
            if (index > 0) {
                NodeId left = writable(store, line_child_at(store, parent, index - 1));
                line_set_child(store, parent, index - 1, left);
                U32 lc = line_node_count(store, left);
                if (lc > min) {
                    line_borrow_from_left(store, left, node, leaf);
                    refresh_line_internal(store, parent);
                    changed = 1;
                    break;
                }
                if (lc + count <= cap) {
                    line_merge_into_left(store, left, node, leaf);
                    line_remove_child(store, parent, index);
                    changed = 1;
                    break;
                }
            }
            refresh_line_internal(store, parent);
        }
        root = line_collapse_root(store, path.frames[0].node);
        if (!changed) break;
    }
    return line_collapse_root(store, root);
}

static U32 piece_join_layer(const Path* start, const Path* end) {
    U32 join = 0;
    U32 limit = start->depth < end->depth ? start->depth : end->depth;
    while (join + 1 < limit && start->frames[join].node.v == end->frames[join].node.v) join++;
    if (join > 0 && start->frames[join].node.v != end->frames[join].node.v) join--;
    return join;
}

static void piece_drop_child_range(Store* store, NodeId node, U32 first, U32 last) {
    U8* n = node_bytes(store, node);
    if (n[0] != 2 || first > last || last >= n[1]) return;
    U32 count = n[1];
    U32 w = 0;
    for (U32 i = 0; i < count; i++) {
        if (i >= first && i <= last) continue;
        if (w != i) memcpy(n + 16 + w * 12, n + 16 + i * 12, 12);
        w++;
    }
    n[1] = (U8)w;
    refresh_piece_internal(store, node);
}

static NodeId piece_replace_units(Store* store, NodeId root, U64 start, U64 end, const Piece* added, U32 added_count) {
    Path path{};
    U32 leaf_index = 0;
    U64 local = 0;
    U64 leaf_base = 0;
    piece_seek_units(store, root, start, &path, &leaf_index, &local, &leaf_base);
    Path end_path{};
    U32 end_index = 0;
    U64 end_local = 0;
    U64 end_base = 0;
    piece_seek_units(store, root, end, &end_path, &end_index, &end_local, &end_base);
    U8 same_leaf = path.frames[path.depth - 1].node.v == end_path.frames[end_path.depth - 1].node.v;
    if (same_leaf) {
        Piece old_pieces[kPieceLeafCap];
        U32 old_count = read_piece_leaf(store, path.frames[path.depth - 1].node, old_pieces);
        Piece next[kPieceLeafCap + 64];
        U32 next_count = splice_piece_list(store, old_pieces, old_count, leaf_base, start, end, added, added_count, next);
        return piece_rebalance_at(store, piece_rewrite_one_leaf(store, root, &path, next, next_count), start);
    }

    path_writable(store, &path);
    piece_seek_units(store, path.frames[0].node, end, &end_path, &end_index, &end_local, &end_base);
    path_writable(store, &end_path);

    Piece start_old[kPieceLeafCap];
    U32 start_count = read_piece_leaf(store, path.frames[path.depth - 1].node, start_old);
    Piece start_next[kPieceLeafCap + 64];
    U32 start_next_count = 0;
    U64 seen = leaf_base;
    U8 placed = 0;
    for (U32 i = 0; i < start_count; i++) {
        Piece p = start_old[i];
        U64 piece_end = seen + p.unit_len;
        if (piece_end <= start) {
            start_next[start_next_count++] = p;
            seen = piece_end;
            continue;
        }
        if (seen < start) {
            Record* rec = &store->records[p.record.v];
            U32 byte = p.start.byte + (U32)utf16_to_byte(rec->data + p.start.byte, p.end.byte - p.start.byte, start - seen);
            if (byte > p.start.byte) start_next[start_next_count++] = make_piece(store, p.record, p.start.byte, byte);
        }
        if (!placed) {
            for (U32 a = 0; a < added_count; a++) start_next[start_next_count++] = added[a];
            placed = 1;
        }
        break;
    }
    if (!placed) {
        for (U32 a = 0; a < added_count; a++) start_next[start_next_count++] = added[a];
    }

    Piece end_old[kPieceLeafCap];
    U32 end_count = read_piece_leaf(store, end_path.frames[end_path.depth - 1].node, end_old);
    Piece end_next[kPieceLeafCap + 8];
    U32 end_next_count = 0;
    seen = end_base;
    for (U32 i = 0; i < end_count; i++) {
        Piece p = end_old[i];
        U64 piece_end = seen + p.unit_len;
        if (seen >= end) {
            end_next[end_next_count++] = p;
        } else if (piece_end > end) {
            Record* rec = &store->records[p.record.v];
            U32 byte = p.start.byte + (U32)utf16_to_byte(rec->data + p.start.byte, p.end.byte - p.start.byte, end - seen);
            if (byte < p.end.byte) end_next[end_next_count++] = make_piece(store, p.record, byte, p.end.byte);
        }
        seen = piece_end;
    }

    NodeId start_leaf = path.frames[path.depth - 1].node;
    NodeId end_leaf = end_path.frames[end_path.depth - 1].node;
    if (start_next_count + end_next_count <= kPieceLeafCap) {
        Piece merged[kPieceLeafCap];
        U32 merged_count = 0;
        for (U32 i = 0; i < start_next_count; i++) merged[merged_count++] = start_next[i];
        for (U32 i = 0; i < end_next_count; i++) merged[merged_count++] = end_next[i];
        piece_leaf_write(store, start_leaf, merged, merged_count);
        start_next_count = merged_count;
        end_next_count = 0;
    } else {
        if (start_next_count == 0) {
            Piece empty{};
            piece_leaf_write(store, start_leaf, &empty, 0);
        } else if (start_next_count <= kPieceLeafCap) {
            piece_leaf_write(store, start_leaf, start_next, start_next_count);
        } else {
            return piece_rebalance_at(store, piece_rewrite_one_leaf(store, root, &path, start_next, start_next_count), start);
        }
        if (end_next_count == 0) {
            Piece empty{};
            piece_leaf_write(store, end_leaf, &empty, 0);
        } else {
            piece_leaf_write(store, end_leaf, end_next, end_next_count);
        }
    }

    U8 merged_edges = end_next_count == 0;
    if (path.depth >= 2 && end_path.depth >= 2 && path.frames[path.depth - 2].node.v == end_path.frames[end_path.depth - 2].node.v) {
        NodeId parent = writable(store, path.frames[path.depth - 2].node);
        path.frames[path.depth - 2].node = parent;
        end_path.frames[end_path.depth - 2].node = parent;
        U32 left = path.frames[path.depth - 2].child;
        U32 right = end_path.frames[end_path.depth - 2].child;
        if (merged_edges && right > left) piece_drop_child_range(store, parent, left + 1, right);
        else if (!merged_edges && right > left + 1) piece_drop_child_range(store, parent, left + 1, right - 1);
        refresh_piece_path(store, &path);
    } else {
        if (path.depth >= 2) {
            NodeId parent = writable(store, path.frames[path.depth - 2].node);
            path.frames[path.depth - 2].node = parent;
            U8* n = node_bytes(store, parent);
            U32 left = path.frames[path.depth - 2].child;
            if (left + 1 < n[1]) piece_drop_child_range(store, parent, left + 1, (U32)n[1] - 1);
            refresh_piece_path(store, &path);
        }
        if (!merged_edges && end_path.depth >= 2) {
            NodeId end_parent = writable(store, end_path.frames[end_path.depth - 2].node);
            end_path.frames[end_path.depth - 2].node = end_parent;
            U32 right = end_path.frames[end_path.depth - 2].child;
            if (right > 0) piece_drop_child_range(store, end_parent, 0, right - 1);
            refresh_piece_path(store, &end_path);
        }
        U32 join = piece_join_layer(&path, &end_path);
        if (join + 1 < path.depth && join + 1 < end_path.depth) {
            NodeId join_node = writable(store, path.frames[join].node);
            U32 left = path.frames[join].child;
            U32 right = end_path.frames[join].child;
            if (right > left + 1) piece_drop_child_range(store, join_node, left + 1, right - 1);
            path.frames[join].node = join_node;
            refresh_piece_path(store, &path);
        }
    }
    NodeId out = path.frames[0].node;
    return piece_rebalance_at(store, piece_collapse_root(store, out), start);
}

static NodeId line_install_leaf_nodes(Store* store, Path* path, const NodeId* leaves, U32 leaf_count) {
    if (path->depth == 1) {
        if (leaf_count == 1) return leaves[0];
        return build_line_level_nodes(store, leaves, leaf_count);
    }
    NodeId parent_id = writable(store, path->frames[path->depth - 2].node);
    path->frames[path->depth - 2].node = parent_id;
    U8* parent = node_bytes(store, parent_id);
    U32 child = path->frames[path->depth - 2].child;
    U32 old_count = parent[1];
    if (old_count - 1 + leaf_count <= kLineFan) {
        NodeId kids[kLineFan];
        U32 n = 0;
        for (U32 i = 0; i < child; i++) kids[n++] = NodeId{get_u32(parent + 16 + i * 16)};
        for (U32 i = 0; i < leaf_count; i++) kids[n++] = leaves[i];
        for (U32 i = child + 1; i < old_count; i++) kids[n++] = NodeId{get_u32(parent + 16 + i * 16)};
        parent[1] = (U8)n;
        for (U32 i = 0; i < n; i++) set_u32(parent + 16 + i * 16, kids[i].v);
        refresh_line_internal(store, parent_id);
        path->frames[path->depth - 1].node = leaves[0];
        refresh_line_path(store, path);
        return line_collapse_root(store, path->frames[0].node);
    }
    NodeId kids[kLineFan + 16];
    U32 n = 0;
    for (U32 i = 0; i < child; i++) kids[n++] = NodeId{get_u32(parent + 16 + i * 16)};
    for (U32 i = 0; i < leaf_count; i++) kids[n++] = leaves[i];
    for (U32 i = child + 1; i < old_count; i++) kids[n++] = NodeId{get_u32(parent + 16 + i * 16)};
    U32 mid = n / 2;
    NodeId left = make_line_internal(store, kids, mid);
    NodeId right = make_line_internal(store, kids + mid, n - mid);
    if (path->depth == 2) {
        NodeId roots[2] = {left, right};
        return make_line_internal(store, roots, 2);
    }
    Path up = *path;
    up.depth = path->depth - 1;
    NodeId extra[2] = {left, right};
    return line_install_leaf_nodes(store, &up, extra, 2);
}

static NodeId line_rewrite_one_leaf(Store* store, NodeId root, Path* path, const LineLeaf* lines, U32 count) {
    path_writable(store, path);
    NodeId leaf = path->frames[path->depth - 1].node;
    if (count == 0) {
        LineLeaf empty{0, 0, 0, 0, {0, 0, 0, 0, 0}};
        write_line_leaf(store, leaf, &empty, 1);
        refresh_line_path(store, path);
        return line_collapse_root(store, path->frames[0].node);
    }
    if (count <= kLineLeafCap) {
        write_line_leaf(store, leaf, lines, count);
        refresh_line_path(store, path);
        return line_collapse_root(store, path->frames[0].node);
    }
    U32 leaf_count = balanced_groups(count, kLineLeafCap, kLineLeafMin);
    NodeId* leaves = (NodeId*)arena_alloc(temp_arena(store), sizeof(NodeId) * leaf_count, 4);
    U32 begin = 0;
    for (U32 i = 0; i < leaf_count; i++) {
        U32 n = (count - begin) / (leaf_count - i);
        if (n < kLineLeafMin) n = kLineLeafMin;
        if (n > kLineLeafCap) n = kLineLeafCap;
        leaves[i] = make_line_leaf(store, lines + begin, n);
        begin += n;
    }
    return line_install_leaf_nodes(store, path, leaves, leaf_count);
}

static NodeId line_replace_span(Store* store, NodeId root, U32 start_line, U32 end_line, const LineLeaf* lines, U32 count) {
    Path path{};
    U32 leaf_index = 0;
    line_seek(store, root, start_line, &path, &leaf_index);
    Path end_path{};
    U32 end_index = 0;
    line_seek(store, root, end_line, &end_path, &end_index);
    U8 same_leaf = path.frames[path.depth - 1].node.v == end_path.frames[end_path.depth - 1].node.v;
    if (same_leaf) {
        LineLeaf old_lines[kLineLeafCap];
        U32 old_count = read_line_leaf_slots(store, path.frames[path.depth - 1].node, old_lines);
        LineLeaf next[kLineLeafCap + 64];
        U32 next_count = 0;
        U32 span = end_line >= start_line ? end_line - start_line + 1 : 0;
        for (U32 i = 0; i < leaf_index; i++) next[next_count++] = old_lines[i];
        for (U32 i = 0; i < count; i++) next[next_count++] = lines[i];
        for (U32 i = leaf_index + span; i < old_count; i++) next[next_count++] = old_lines[i];
        return line_rebalance_at(store, line_rewrite_one_leaf(store, root, &path, next, next_count), start_line);
    }
    path_writable(store, &path);
    line_seek(store, path.frames[0].node, end_line, &end_path, &end_index);
    path_writable(store, &end_path);
    LineLeaf start_old[kLineLeafCap];
    read_line_leaf_slots(store, path.frames[path.depth - 1].node, start_old);
    LineLeaf start_next[kLineLeafCap + 64];
    U32 start_next_count = 0;
    for (U32 i = 0; i < leaf_index; i++) start_next[start_next_count++] = start_old[i];
    for (U32 i = 0; i < count; i++) start_next[start_next_count++] = lines[i];

    LineLeaf end_old[kLineLeafCap];
    U32 end_count = read_line_leaf_slots(store, end_path.frames[end_path.depth - 1].node, end_old);
    LineLeaf end_next[kLineLeafCap];
    U32 end_next_count = 0;
    for (U32 i = end_index + 1; i < end_count; i++) end_next[end_next_count++] = end_old[i];

    NodeId start_leaf = path.frames[path.depth - 1].node;
    NodeId end_leaf = end_path.frames[end_path.depth - 1].node;
    if (start_next_count + end_next_count <= kLineLeafCap) {
        LineLeaf merged[kLineLeafCap];
        U32 merged_count = 0;
        for (U32 i = 0; i < start_next_count; i++) merged[merged_count++] = start_next[i];
        for (U32 i = 0; i < end_next_count; i++) merged[merged_count++] = end_next[i];
        if (merged_count == 0) {
            LineLeaf empty{0, 0, 0, 0, {0, 0, 0, 0, 0}};
            write_line_leaf(store, start_leaf, &empty, 1);
        } else {
            write_line_leaf(store, start_leaf, merged, merged_count);
        }
        end_next_count = 0;
    } else {
        if (start_next_count == 0) {
            LineLeaf empty{0, 0, 0, 0, {0, 0, 0, 0, 0}};
            write_line_leaf(store, start_leaf, &empty, 1);
        } else if (start_next_count <= kLineLeafCap) {
            write_line_leaf(store, start_leaf, start_next, start_next_count);
        } else {
            return line_rebalance_at(store, line_rewrite_one_leaf(store, root, &path, start_next, start_next_count), start_line);
        }
        if (end_next_count == 0) {
            LineLeaf empty{0, 0, 0, 0, {0, 0, 0, 0, 0}};
            write_line_leaf(store, end_leaf, &empty, 1);
        } else {
            write_line_leaf(store, end_leaf, end_next, end_next_count);
        }
    }

    if (path.depth >= 2) {
        NodeId parent = writable(store, path.frames[path.depth - 2].node);
        path.frames[path.depth - 2].node = parent;
        U8* n = node_bytes(store, parent);
        U32 left = path.frames[path.depth - 2].child;
        if (end_path.depth >= 2 && path.frames[path.depth - 2].node.v == end_path.frames[end_path.depth - 2].node.v) {
            U32 right = end_path.frames[end_path.depth - 2].child;
            U32 drop_from = left + 1;
            U32 drop_to = (end_next_count == 0) ? right : (right > 0 ? right - 1 : 0);
            if (right > left && drop_from <= drop_to && drop_to < n[1]) {
                U32 w = 0;
                U32 old = n[1];
                for (U32 i = 0; i < old; i++) {
                    if (i >= drop_from && i <= drop_to) continue;
                    if (w != i) memcpy(n + 16 + w * 16, n + 16 + i * 16, 16);
                    w++;
                }
                n[1] = (U8)w;
                refresh_line_internal(store, parent);
            }
        } else if (left + 1 < n[1]) {
            U32 w = 0;
            U32 old = n[1];
            for (U32 i = 0; i < old; i++) {
                if (i > left) continue;
                if (w != i) memcpy(n + 16 + w * 16, n + 16 + i * 16, 16);
                w++;
            }
            n[1] = (U8)w;
            refresh_line_internal(store, parent);
        }
        refresh_line_path(store, &path);
    }
    if (end_next_count > 0 && end_path.depth >= 2) {
        NodeId end_parent = writable(store, end_path.frames[end_path.depth - 2].node);
        end_path.frames[end_path.depth - 2].node = end_parent;
        U8* n = node_bytes(store, end_parent);
        U32 right = end_path.frames[end_path.depth - 2].child;
        if (right > 0 && (path.depth < 2 || path.frames[path.depth - 2].node.v != end_parent.v)) {
            U32 w = 0;
            U32 old = n[1];
            for (U32 i = 0; i < old; i++) {
                if (i < right) continue;
                memcpy(n + 16 + w * 16, n + 16 + i * 16, 16);
                w++;
            }
            n[1] = (U8)w;
            refresh_line_internal(store, end_parent);
        }
        refresh_line_path(store, &end_path);
    }
    U32 join = 0;
    U32 limit = path.depth < end_path.depth ? path.depth : end_path.depth;
    while (join + 1 < limit && path.frames[join].node.v == end_path.frames[join].node.v) join++;
    if (join > 0 && path.frames[join].node.v != end_path.frames[join].node.v) join--;
    if (join + 1 < path.depth && join + 1 < end_path.depth) {
        NodeId join_node = writable(store, path.frames[join].node);
        U8* n = node_bytes(store, join_node);
        U32 left = path.frames[join].child;
        U32 right = end_path.frames[join].child;
        if (right > left + 1) {
            U32 w = 0;
            U32 old = n[1];
            for (U32 i = 0; i < old; i++) {
                if (i > left && i < right) continue;
                if (w != i) memcpy(n + 16 + w * 16, n + 16 + i * 16, 16);
                w++;
            }
            n[1] = (U8)w;
            refresh_line_internal(store, join_node);
        }
        path.frames[join].node = join_node;
        refresh_line_path(store, &path);
    }
    return line_rebalance_at(store, line_collapse_root(store, path.frames[0].node), start_line);
}

static U64 copy_units(Store* store, DocVer* ver, U64 start_u, U64 end_u, U8* out, U64 cap) {
    if (!ver || ver->form == DocForm::Empty || end_u <= start_u) return 0;
    U64 seen = 0;
    U64 written = 0;
    U32 count = piece_count_of(store, ver->piece_root);
    for (U32 i = 0; i < count; i++) {
        Piece p{};
        piece_at_index(store, ver->piece_root, i, &p);
        U64 piece_end = seen + p.unit_len;
        if (piece_end > start_u && seen < end_u) {
            Record* rec = &store->records[p.record.v];
            U64 local_start = start_u > seen ? start_u - seen : 0;
            U64 local_end = end_u < piece_end ? end_u - seen : p.unit_len;
            const U8* src = rec->data + p.start.byte;
            U64 src_n = p.end.byte - p.start.byte;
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
        seen = piece_end;
        if (seen >= end_u) break;
    }
    return written;
}

static U8 unit_byte_at(Store* store, DocVer* ver, U64 offset, U8* out) {
    if (!ver || ver->form == DocForm::Empty || offset >= ver->units) return 0;
    return (U8)copy_units(store, ver, offset, offset + 1, out, 4);
}

static U32 splice_lines(Store* store, DocVer* ver, U64 start_u, U64 end_u, const U8* ins, U64 ins_bytes, LineLeaf* out, U32* start_line, U32* end_line) {
    U64 start_base = 0;
    U64 end_base = 0;
    U64 sline = 0;
    U64 eline = 0;
    if (ver->form != DocForm::Empty) {
        sline = line_of_offset(store, ver->line_root, start_u, &start_base);
        eline = line_of_offset(store, ver->line_root, end_u, &end_base);
    }
    *start_line = (U32)sline;
    *end_line = (U32)eline;
    LineLeaf start_leaf{0, 0, 0, 0, {0, 0, 0, 0, 0}};
    LineLeaf end_leaf{0, 0, 0, 0, {0, 0, 0, 0, 0}};
    U64 tmp = 0;
    if (ver->form != DocForm::Empty) {
        line_leaf_at(store, ver->line_root, sline, &start_leaf, &tmp);
        line_leaf_at(store, ver->line_root, eline, &end_leaf, &tmp);
    }
    LineLeaf* scanned = out;
    U64 ins_lc = 1;
    U64 ins_units = 0;
    if (ins_bytes) scan_text_lines(ins, ins_bytes, scanned, &ins_lc, &ins_units);
    else scanned[0] = LineLeaf{0, 0, 0, 0, {0, 0, 0, 0, 0}};
    U64 prefix = start_u - start_base;
    if (prefix > start_leaf.content) prefix = start_leaf.content;
    U64 end_col = end_u - end_base;
    if (end_col > end_leaf.content) end_col = end_leaf.content;
    U64 suffix = end_leaf.content - end_col;
    U8 prev[4] = {0, 0, 0, 0};
    U8 nextb[4] = {0, 0, 0, 0};
    U8 prev_n = start_u > 0 ? unit_byte_at(store, ver, start_u - 1, prev) : 0;
    U8 next_n = unit_byte_at(store, ver, end_u, nextb);
    if (ins_bytes == 1 && ins[0] == '\n' && prev_n && prev[0] == '\r' && prefix == 0 && sline > 0) {
        *start_line = (U32)sline - 1;
        *end_line = (U32)sline - 1;
        LineLeaf joined{};
        line_leaf_at(store, ver->line_root, sline - 1, &joined, &tmp);
        joined.eol_len = 2;
        joined.eol0 = '\r';
        joined.eol1 = '\n';
        out[0] = joined;
        return 1;
    }
    if (ins_bytes == 0 && prev_n && prev[0] == '\r' && next_n && nextb[0] == '\n' && sline > 0) {
        LineLeaf joined{};
        line_leaf_at(store, ver->line_root, sline - 1, &joined, &tmp);
        joined.eol_len = 2;
        joined.eol0 = '\r';
        joined.eol1 = '\n';
        *start_line = (U32)sline - 1;
        if (eline > sline) {
            LineLeaf end_keep = end_leaf;
            U64 end_col2 = end_u - end_base;
            if (end_col2 > end_keep.content) end_col2 = end_keep.content;
            end_keep.content = end_keep.content - end_col2;
            out[0] = joined;
            out[1] = end_keep;
            *end_line = (U32)eline;
            return 2;
        }
        *end_line = (U32)eline;
        out[0] = joined;
        return 1;
    }
    if (ins_bytes == 1 && ins[0] == '\r' && prefix == start_leaf.content && start_leaf.eol_len == 1 && start_leaf.eol0 == '\n' && sline == eline) {
        *start_line = (U32)sline;
        *end_line = (U32)sline;
        LineLeaf joined = start_leaf;
        joined.eol_len = 2;
        joined.eol0 = '\r';
        joined.eol1 = '\n';
        out[0] = joined;
        return 1;
    }
    if (ins_lc == 1) {
        LineLeaf line = start_leaf;
        line.content = prefix + scanned[0].content + suffix;
        if (sline != eline) {
            line.eol_len = end_leaf.eol_len;
            line.eol0 = end_leaf.eol0;
            line.eol1 = end_leaf.eol1;
        }
        out[0] = line;
        return 1;
    }
    U32 n = 0;
    LineLeaf first = scanned[0];
    first.content += prefix;
    out[n++] = first;
    for (U64 i = 1; i + 1 < ins_lc; i++) out[n++] = scanned[i];
    LineLeaf last = scanned[ins_lc - 1];
    last.content += suffix;
    last.eol_len = end_leaf.eol_len;
    last.eol0 = end_leaf.eol0;
    last.eol1 = end_leaf.eol1;
    out[n++] = last;
    return n;
}

static U64 ver_bytes_of_pieces(Store* store, NodeId root) {
    U64 bytes = 0;
    U32 count = piece_count_of(store, root);
    for (U32 i = 0; i < count; i++) {
        Piece p{};
        piece_at_index(store, root, i, &p);
        bytes += p.end.byte - p.start.byte;
    }
    return bytes;
}

static void retain_tree_records(Store* store, NodeId root) {
    U32 count = piece_count_of(store, root);
    for (U32 i = 0; i < count; i++) {
        Piece p{};
        piece_at_index(store, root, i, &p);
        if (p.end.byte > p.start.byte || piece_count_of(store, root) == 1) retain_record(store, p.record);
    }
}

static void release_tree_records(Store* store, NodeId root) {
    U32 count = piece_count_of(store, root);
    for (U32 i = 0; i < count; i++) {
        Piece p{};
        piece_at_index(store, root, i, &p);
        release_record(store, p.record);
    }
}

static U32 make_records_from_text(Store* store, TextDocId doc, Version version, const U8* text, U64 bytes, Piece* pieces, U32 piece_cap) {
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

static bool publish_from_text(Store* store, Doc* doc, Version version, const U8* text, U64 bytes) {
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
    retain_tree_records(store, ver->piece_root);
    return true;
}

static I64 clamp_offset_ver(Store* store, DocVer* ver, Position position) {
    if (ver->form == DocForm::Empty) return 0;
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

static void add_report(Store* store, EditReport report) {
    if (store->report_count == store->report_cap) {
        U32 cap = store->report_cap ? store->report_cap * 2 : 8;
        EditReport* next = (EditReport*)arena_alloc(store->arena, sizeof(EditReport) * cap, 8);
        if (store->reports) memcpy(next, store->reports, sizeof(EditReport) * store->report_count);
        store->reports = next;
        store->report_cap = cap;
    }
    store->reports[store->report_count++] = report;
}

Store* store_create(ArcState* state) {
    Arena* arena = arc_state_arena(state);
    Store* store = (Store*)arena_alloc(arena, sizeof(Store), 16);
    memset(store, 0, sizeof(Store));
    store->state = state;
    store->arena = arena;
    store->node_free = (U32*)arena_alloc(arena, sizeof(U32) * 1024, 4);
    store->node_free_cap = 1024;
    store->segment_free = (U32*)arena_alloc(arena, sizeof(U32) * 64, 4);
    store->persist = 1;
    return store;
}

bool store_open(ArcState* state, TextDocId id, Version version, Encoding encoding, const U8* text, U64 bytes, U64 declared_size) {
    if (encoding != Encoding::Utf16) {
        encoding_units(encoding, text, bytes);
        return false;
    }
    if (declared_size > kMaxDocBytes || bytes > kMaxDocBytes) return false;
    Store* store = S(state);
    U8* decoded = (U8*)arena_alloc(store->arena, bytes * 3 + 4, 1);
    U64 n = utf8_decode_replace(text, bytes, decoded, bytes * 3 + 4);
    if (n > kMaxDocBytes) return false;
    Doc* doc = find_doc(store, id);
    if (!doc) {
        if (store->doc_count == store->doc_cap) {
            U32 cap = store->doc_cap ? store->doc_cap * 2 : 8;
            Doc* next = (Doc*)arena_alloc(store->arena, sizeof(Doc) * cap, 8);
            if (store->docs) {
                memcpy(next, store->docs, sizeof(Doc) * store->doc_count);
                for (U32 i = 0; i < store->doc_count; i++) {
                    Doc* moved = &next[i];
                    Root* old_sentinel = &store->docs[i].sentinel;
                    if (moved->sentinel.next == old_sentinel) moved->sentinel.next = &moved->sentinel;
                    else if (moved->sentinel.next) moved->sentinel.next->prev = &moved->sentinel;
                    if (moved->sentinel.prev == old_sentinel) moved->sentinel.prev = &moved->sentinel;
                    else if (moved->sentinel.prev) moved->sentinel.prev->next = &moved->sentinel;
                }
            }
            store->docs = next;
            store->doc_cap = cap;
        }
        doc = &store->docs[store->doc_count++];
        memset(doc, 0, sizeof(Doc));
        doc->id = id;
        doc_init_roots(doc);
    }
    doc->encoding = encoding;
    doc->open = 1;
    clear_roots(store, doc);
    store->report_count = 0;
    return publish_from_text(store, doc, version, decoded, n);
}

bool store_change_full(ArcState* state, TextDocId id, Version version, const U8* text, U64 bytes) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc) return false;
    if (bytes > kMaxDocBytes) return false;
    U8* decoded = (U8*)arena_alloc(store->arena, bytes * 3 + 4, 1);
    U64 n = utf8_decode_replace(text, bytes, decoded, bytes * 3 + 4);
    DocVer* prev = current(doc);
    add_report(store, EditReport{{{0, 0}, store_position_at(state, id, (I64)prev->units)}, prev->units, utf16_units(decoded, n), 0});
    if (!store->persist && prev->form == DocForm::Tree) release_tree_records(store, prev->piece_root);
    return publish_from_text(store, doc, version, decoded, n);
}

#ifdef TEXTDOC_DEBUG_SLOW
static void debug_slow_check(ArcState* state, TextDocId id, const char* when) {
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

bool store_change_range(ArcState* state, TextDocId id, Version version, Range range, const U8* text, U64 bytes) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc) return false;
#ifdef TEXTDOC_DEBUG_SLOW
    debug_slow_check(state, id, "before");
#endif
    DocVer* ver = current(doc);
    I64 start_u = clamp_offset_ver(store, ver, range.start);
    I64 end_u = clamp_offset_ver(store, ver, range.end);
    if (start_u > end_u) {
        I64 tmp = start_u;
        start_u = end_u;
        end_u = tmp;
    }
    U8* decoded = (U8*)arena_alloc(store->arena, bytes * 3 + 4, 1);
    U64 ins = utf8_decode_replace(text, bytes, decoded, bytes * 3 + 4);
    add_report(store, EditReport{range, (U64)(end_u - start_u), utf16_units(decoded, ins), 0});
    if (start_u == end_u && ins == 0) {
        if (store->persist) {
            DocVer* out = append_root(store, doc);
            *out = *ver;
            out->version = version;
            out->live = 1;
        } else {
            ver->version = version;
        }
        return true;
    }
    if ((U64)start_u == 0 && (U64)end_u == ver->units) {
        if (!store->persist && ver->form == DocForm::Tree) release_tree_records(store, ver->piece_root);
        return publish_from_text(store, doc, version, decoded, ins);
    }
    if (ver->form == DocForm::Empty && ins == 0) return publish_from_text(store, doc, version, decoded, 0);

    store->write_version = version;
    store->last_version = version;
    store->write_gen++;
    NodeId piece_root = ver->piece_root;
    NodeId line_root = ver->line_root;
    if (ver->form == DocForm::Empty) {
        LineLeaf empty{0, 0, 0, 0, {0, 0, 0, 0, 0}};
        line_root = make_line_leaf(store, &empty, 1);
        Piece empty_piece{};
        piece_root = make_piece_leaf(store, &empty_piece, 0);
    }

    Piece* added = nullptr;
    U32 added_count = 0;
    if (ins > 0) {
        U32 piece_cap = (U32)(ins / 1024 + 4);
        added = (Piece*)arena_alloc(store->arena, sizeof(Piece) * piece_cap, 8);
        added_count = make_records_from_text(store, doc->id, version, decoded, ins, added, piece_cap);
    }
    piece_root = piece_replace_units(store, piece_root, (U64)start_u, (U64)end_u, added, added_count);

    LineLeaf* new_lines = (LineLeaf*)arena_alloc(temp_arena(store), sizeof(LineLeaf) * (ins + 4), 8);
    U32 start_line = 0;
    U32 end_line = 0;
    U32 new_lc = splice_lines(store, ver, (U64)start_u, (U64)end_u, decoded, ins, new_lines, &start_line, &end_line);
    line_root = line_replace_span(store, line_root, start_line, end_line, new_lines, new_lc);

    if (store->persist) {
        DocVer* out = append_root(store, doc);
        memset(out, 0, sizeof(DocVer));
        ver = out;
    }
    ver->version = version;
    ver->live = 1;
    ver->piece_root = piece_root;
    ver->line_root = line_root;
    ver->units = piece_units_of(store, piece_root);
    ver->bytes = ver_bytes_of_pieces(store, piece_root);
    ver->line_count = line_tree_count(store, line_root);
    ver->form = ver->bytes == 0 ? DocForm::Empty : DocForm::Tree;
    if (ver->form == DocForm::Empty) ver->line_count = 1;
    if (ver->form == DocForm::Tree) retain_tree_records(store, piece_root);
#ifdef TEXTDOC_DEBUG_SLOW
    debug_slow_check(state, id, "after");
#endif
    return true;
}

bool store_close(ArcState* state, TextDocId id) {
    Doc* doc = find_doc(S(state), id);
    if (!doc) return false;
    doc->open = 0;
    return true;
}

bool store_save(ArcState* state, TextDocId id) {
    Doc* doc = find_doc(S(state), id);
    if (!doc) return false;
    doc->saved = 1;
    return true;
}

Status store_commit(ArcState* state, TextDocId id) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc || !store->persist) return Status::Failed;
    DocVer* ver = current(doc);
    if (!ver) return Status::Failed;
    store->last_version = ver->version;
    return Status::Ok;
}

bool store_has(ArcState* state, TextDocId id) { return find_doc(S(state), id) != nullptr; }

Version store_version(ArcState* state, TextDocId id) {
    DocVer* ver = current(find_doc(S(state), id));
    return ver ? ver->version : Version{0};
}

U64 store_line_count(ArcState* state, TextDocId id) {
    DocVer* ver = current(find_doc(S(state), id));
    return ver ? ver->line_count : 0;
}

U64 store_get_text(ArcState* state, TextDocId id, U8* out, U64 cap) {
    Store* store = S(state);
    DocVer* ver = current(find_doc(store, id));
    if (!ver) return 0;
    return copy_units(store, ver, 0, ver->units, out, cap);
}

U64 store_get_text_range(ArcState* state, TextDocId id, Range range, U8* out, U64 cap) {
    Store* store = S(state);
    DocVer* ver = current(find_doc(store, id));
    if (!ver) return 0;
    I64 start_u = clamp_offset_ver(store, ver, range.start);
    I64 end_u = clamp_offset_ver(store, ver, range.end);
    if (start_u > end_u) {
        I64 tmp = start_u;
        start_u = end_u;
        end_u = tmp;
    }
    return copy_units(store, ver, (U64)start_u, (U64)end_u, out, cap);
}

Position store_position_at(ArcState* state, TextDocId id, I64 offset) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    Position zero{0, 0};
    if (!doc) return zero;
    DocVer* ver = current(doc);
    if (offset < 0) offset = 0;
    if (offset > (I64)ver->units) offset = (I64)ver->units;
    if (ver->form == DocForm::Empty) return zero;
    U64 line_start = 0;
    U64 line = line_of_offset(store, ver->line_root, (U64)offset, &line_start);
    LineLeaf leaf{};
    U64 start = 0;
    line_leaf_at(store, ver->line_root, line, &leaf, &start);
    U64 adj = (U64)offset;
    while (adj > start && adj > start + leaf.content) adj--;
    return Position{(I64)line, (I64)(adj - start)};
}

I64 store_offset_at(ArcState* state, TextDocId id, Position position) {
    Store* store = S(state);
    DocVer* ver = current(find_doc(store, id));
    if (!ver) return 0;
    return clamp_offset_ver(store, ver, position);
}

Range store_line_range(ArcState* state, TextDocId id, I64 line) {
    Range empty{{0, 0}, {0, 0}};
    Store* store = S(state);
    DocVer* ver = current(find_doc(store, id));
    if (!ver) return empty;
    if (line < 0) return empty;
    if (ver->form == DocForm::Empty) return Range{{0, 0}, {0, 0}};
    if ((U64)line >= ver->line_count) line = (I64)ver->line_count - 1;
    LineLeaf leaf{};
    U64 start = 0;
    line_leaf_at(store, ver->line_root, (U64)line, &leaf, &start);
    return Range{{line, 0}, {line, (I64)leaf.content}};
}

U64 store_eol(ArcState* state, TextDocId id, I64 line, U8* out, U64 cap) {
    Store* store = S(state);
    DocVer* ver = current(find_doc(store, id));
    if (!ver || ver->form == DocForm::Empty || line < 0 || (U64)line >= ver->line_count) return 0;
    LineLeaf leaf{};
    U64 start = 0;
    line_leaf_at(store, ver->line_root, (U64)line, &leaf, &start);
    if (leaf.eol_len == 0 || cap < leaf.eol_len) return 0;
    out[0] = leaf.eol0;
    if (leaf.eol_len == 2) out[1] = leaf.eol1;
    return leaf.eol_len;
}

static bool doc_current_is_last(Doc* doc) {
    if (!doc || doc->ver_count == 0) return false;
    U32 live = 0;
    for (Root* r = doc_head(doc); r; r = r->next == &doc->sentinel ? nullptr : r->next) {
        if (r->ver.live) live++;
    }
    DocVer* cur = current(doc);
    return live == 1 && cur && cur->live;
}

static void mark_reachable(Store* store, NodeId id, U8* seen) {
    if (id.v >= store->node_count || seen[id.v]) return;
    seen[id.v] = 1;
    U8* n = node_bytes(store, id);
    if (n[0] == 2) {
        for (U32 i = 0; i < n[1]; i++) mark_reachable(store, NodeId{get_u32(n + 16 + i * 12)}, seen);
    } else if (n[0] == 4) {
        for (U32 i = 0; i < n[1]; i++) mark_reachable(store, NodeId{get_u32(n + 16 + i * 16)}, seen);
    }
}

static void refresh_mutable_nodes(Store* store) {
    ensure_node_gc(store, store->node_count ? store->node_count : 1);
    U8* current_seen = (U8*)arena_alloc(temp_arena(store), store->node_count + 1, 1);
    U8* old_seen = (U8*)arena_alloc(temp_arena(store), store->node_count + 1, 1);
    memset(current_seen, 0, store->node_count + 1);
    memset(old_seen, 0, store->node_count + 1);
    memset(store->node_mutable, 0, store->node_count);
    for (U32 d = 0; d < store->doc_count; d++) {
        Doc* doc = &store->docs[d];
        if (!doc_current_is_last(doc)) {
            for (Root* r = doc_head(doc); r; r = r->next == &doc->sentinel ? nullptr : r->next) {
                if (!r->ver.live || r->ver.form != DocForm::Tree) continue;
                mark_reachable(store, r->ver.piece_root, old_seen);
                mark_reachable(store, r->ver.line_root, old_seen);
            }
            continue;
        }
        DocVer* cur = current(doc);
        if (cur->form == DocForm::Tree) {
            mark_reachable(store, cur->piece_root, current_seen);
            mark_reachable(store, cur->line_root, current_seen);
        }
    }
    for (U32 i = 0; i < store->node_count; i++) {
        store->node_mutable[i] = (current_seen[i] && !old_seen[i]) ? 1 : 0;
    }
}

static void gc_push_roots(Store* store) {
    for (U32 d = 0; d < store->doc_count; d++) {
        Doc* doc = &store->docs[d];
        for (Root* r = doc_head(doc); r; r = r->next == &doc->sentinel ? nullptr : r->next) {
            if (!r->ver.live || r->ver.form != DocForm::Tree) continue;
            shade_node(store, r->ver.piece_root);
            shade_node(store, r->ver.line_root);
        }
    }
}

static void gc_begin(Store* store) {
    ensure_node_gc(store, store->node_count ? store->node_count : 1);
    for (U32 i = 0; i < store->node_count; i++) store->node_color[i] = (U8)GcColor::White;
    store->grey_count = 0;
    store->gc_phase = GcPhase::Mark;
    store->sweep_node = 0;
    store->sweep_record = 0;
    store->sweep_segment = 0;
    gc_push_roots(store);
}

static void gc_scan_black(Store* store, NodeId id) {
    U8* n = node_bytes(store, id);
    if (n[0] == 2) {
        for (U32 i = 0; i < n[1]; i++) shade_node(store, NodeId{get_u32(n + 16 + i * 12)});
    } else if (n[0] == 4) {
        for (U32 i = 0; i < n[1]; i++) shade_node(store, NodeId{get_u32(n + 16 + i * 16)});
    }
    store->node_color[id.v] = (U8)GcColor::Black;
}

static void node_free_push(Store* store, U32 id) {
    if (store->node_free_count == store->node_free_cap) {
        U32 cap = store->node_free_cap ? store->node_free_cap * 2 : 64;
        U32* next = (U32*)arena_alloc(store->arena, sizeof(U32) * cap, 4);
        if (store->node_free) memcpy(next, store->node_free, sizeof(U32) * store->node_free_count);
        store->node_free = next;
        store->node_free_cap = cap;
    }
    store->node_free[store->node_free_count++] = id;
}

static U32 gc_mark_budget(Store* store, U32 budget) {
    U32 done = 0;
    while (done < budget && store->grey_count > 0) {
        NodeId id{store->grey[--store->grey_count]};
        if (id.v >= store->node_count) continue;
        if (store->node_color[id.v] == (U8)GcColor::Black) continue;
        gc_scan_black(store, id);
        done++;
    }
    if (store->grey_count == 0) {
        store->gc_phase = GcPhase::SweepNodes;
        store->sweep_node = 0;
        store->node_free_count = 0;
    }
    return done;
}

static U32 gc_sweep_nodes_budget(Store* store, U32 budget) {
    U32 done = 0;
    while (done < budget && store->sweep_node < store->node_count) {
        U32 id = store->sweep_node++;
        if (store->node_color[id] == (U8)GcColor::White) node_free_push(store, id);
        done++;
    }
    if (store->sweep_node >= store->node_count) {
        store->gc_phase = GcPhase::SweepRecords;
        store->sweep_record = 0;
    }
    return done;
}

static U32 gc_sweep_records_budget(Store* store, U32 budget) {
    U32 done = 0;
    while (done < budget && store->sweep_record < store->record_count) {
        store->sweep_record++;
        done++;
    }
    if (store->sweep_record >= store->record_count) {
        store->sweep_segment = 0;
        while (store->sweep_segment < store->segment_count) {
            Segment* seg = &store->segments[store->sweep_segment];
            if (seg->live_records == 0 && !seg->free) {
                seg->free = 1;
                seg->used = 0;
                if (store->segment_free_count == store->segment_cap) {
                    U32 cap = store->segment_cap ? store->segment_cap * 2 : 8;
                    U32* next = (U32*)arena_alloc(store->arena, sizeof(U32) * cap, 4);
                    if (store->segment_free) memcpy(next, store->segment_free, sizeof(U32) * store->segment_free_count);
                    store->segment_free = next;
                }
                store->segment_free[store->segment_free_count++] = store->sweep_segment;
            }
            store->sweep_segment++;
        }
        refresh_mutable_nodes(store);
        store->gc_phase = GcPhase::Idle;
    }
    return done;
}

void store_gc_begin(ArcState* state) { gc_begin(S(state)); }

U32 store_gc_step(ArcState* state, U32 budget) {
    Store* store = S(state);
    if (budget == 0) budget = 1;
    if (store->gc_phase == GcPhase::Idle) return 0;
    if (store->gc_phase == GcPhase::Mark) return gc_mark_budget(store, budget);
    if (store->gc_phase == GcPhase::SweepNodes) return gc_sweep_nodes_budget(store, budget);
    return gc_sweep_records_budget(store, budget);
}

bool store_gc_pending(ArcState* state) { return S(state)->gc_phase != GcPhase::Idle; }

void store_collect(ArcState* state, TextDocId id, Version version) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc || doc->ver_count == 0) return;
    DocVer* cur = current(doc);
    Version current_ver = cur->version;
    I32 limit = version.v;
    if (limit >= current_ver.v) limit = current_ver.v - 1;
    Root* r = doc_head(doc);
    while (r && r != doc_tail(doc)) {
        Root* next = r->next == &doc->sentinel ? nullptr : r->next;
        if (r->ver.live && r->ver.version.v <= limit) {
            r->ver.live = 0;
            if (r->ver.form == DocForm::Tree) release_tree_records(store, r->ver.piece_root);
            r->prev->next = r->next;
            r->next->prev = r->prev;
            doc->ver_count--;
            free_root(store, r);
        }
        r = next;
    }
    gc_begin(store);
    while (store->gc_phase != GcPhase::Idle) store_gc_step(state, 64);
}

bool store_current_nodes_mutable(ArcState* state, TextDocId id) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc_current_is_last(doc)) return false;
    refresh_mutable_nodes(store);
    DocVer* cur = current(doc);
    if (!cur || cur->form != DocForm::Tree) return doc_current_is_last(doc);
    return store->node_mutable[cur->piece_root.v] && store->node_mutable[cur->line_root.v];
}

void store_collect_all(ArcState* state, TextDocId id) {
    Doc* doc = find_doc(S(state), id);
    if (!doc || doc->ver_count == 0) return;
    store_collect(state, id, current(doc)->version);
}

DocForm store_form(ArcState* state, TextDocId id) {
    DocVer* ver = current(find_doc(S(state), id));
    return ver ? ver->form : DocForm::Empty;
}

U64 store_bytes(ArcState* state, TextDocId id) {
    DocVer* ver = current(find_doc(S(state), id));
    return ver ? ver->bytes : 0;
}

U64 store_units(ArcState* state, TextDocId id) {
    DocVer* ver = current(find_doc(S(state), id));
    return ver ? ver->units : 0;
}

bool store_snapshot_first(ArcState* state, TextDocId id, Version version, Chunk* chunk, PieceId* cursor) {
    Doc* doc = find_doc(S(state), id);
    DocVer* ver = find_ver(doc, version);
    if (!ver) return false;
    cursor->v = 0;
    return store_snapshot_next(state, id, version, chunk, cursor);
}

bool store_snapshot_next(ArcState* state, TextDocId id, Version version, Chunk* chunk, PieceId* cursor) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    DocVer* ver = find_ver(doc, version);
    if (!ver || ver->form != DocForm::Tree) return false;
    if (cursor->v >= piece_count_of(store, ver->piece_root)) return false;
    Piece p{};
    piece_at_index(store, ver->piece_root, cursor->v, &p);
    Record* rec = &store->records[p.record.v];
    chunk->record = p.record;
    chunk->bytes = rec->data + p.start.byte;
    chunk->len = p.end.byte - p.start.byte;
    chunk->start = p.start;
    chunk->end = p.end;
    cursor->v++;
    return true;
}

U32 store_edit_report_count(ArcState* state) { return S(state)->report_count; }

EditReport store_edit_report(ArcState* state, U32 index) {
    Store* store = S(state);
    if (index >= store->report_count) return EditReport{};
    return store->reports[index];
}

bool store_version_text_eq(ArcState* state, TextDocId id, Version version, const U8* text, U64 bytes) {
    Store* store = S(state);
    DocVer* ver = find_ver(find_doc(store, id), version);
    if (!ver || ver->bytes != bytes) return false;
    U8* cur = (U8*)arena_alloc(temp_arena(store), bytes + 1, 1);
    U64 n = copy_units(store, ver, 0, ver->units, cur, bytes + 1);
    return n == bytes && memcmp(cur, text, bytes) == 0;
}

PageId store_page_id(ArcState* state, TextDocId id, Version version) {
    (void)state;
    (void)id;
    (void)version;
    return PageId{0xFFFFFFFFu};
}

Version store_page_version(ArcState* state, TextDocId id, Version version) {
    (void)state;
    (void)id;
    (void)version;
    return Version{0};
}

TextRootId store_piece_root(ArcState* state, TextDocId id, Version version) {
    DocVer* ver = find_ver(find_doc(S(state), id), version);
    if (!ver || ver->form != DocForm::Tree) return TextRootId{0xFFFFFFFFu};
    return TextRootId{ver->piece_root.v};
}

TextRootId store_line_root(ArcState* state, TextDocId id, Version version) {
    DocVer* ver = find_ver(find_doc(S(state), id), version);
    if (!ver || ver->form != DocForm::Tree) return TextRootId{0xFFFFFFFFu};
    return TextRootId{ver->line_root.v};
}

TextDocId store_record_doc(ArcState* state, RecordId record) {
    Store* store = S(state);
    if (record.v >= store->record_count) return TextDocId{0xFFFFFFFFu};
    return store->records[record.v].doc;
}

bool store_stats(ArcState* state, TextDocId id, StoreStats* stats) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    DocVer* ver = current(doc);
    if (!ver || !stats) return false;
    memset(stats, 0, sizeof(StoreStats));
    stats->version = ver->version;
    stats->form = ver->form;
    stats->bytes = ver->bytes;
    stats->units = ver->units;
    stats->line_count = ver->line_count;
    stats->piece_root = TextRootId{ver->piece_root.v};
    stats->line_root = TextRootId{ver->line_root.v};
    if (ver->form == DocForm::Tree) {
        stats->piece_count = piece_count_of(store, ver->piece_root);
        stats->piece_units = piece_units_of(store, ver->piece_root);
        stats->line_units = get_u64(node_bytes(store, ver->line_root) + 8);
        stats->line_nodes = line_tree_count(store, ver->line_root);
    } else {
        stats->line_nodes = ver->line_count;
        stats->line_units = ver->units;
        stats->piece_units = ver->units;
    }
    U8* text = (U8*)arena_alloc(temp_arena(store), ver->bytes * 3 + 4, 1);
    U64 n = copy_units(store, ver, 0, ver->units, text, ver->bytes * 3 + 4);
    U64 content = 0;
    U64 max_line = 0;
    U64 i = 0;
    while (i < n) {
        if (text[i] == '\r' || text[i] == '\n') {
            if (content > max_line) max_line = content;
            content = 0;
            if (text[i] == '\r' && i + 1 < n && text[i + 1] == '\n') {
                stats->lf_crlf++;
                i += 2;
            } else if (text[i] == '\r') {
                stats->lf_cr++;
                i += 1;
            } else {
                stats->lf_lf++;
                i += 1;
            }
        } else {
            U32 w = utf8_unit_width(text, i, n);
            U32 len = utf8_is_wtf8_surrogate(text, i, n) ? 3 : utf8_seq_len(text[i]);
            if (i + len > n) len = 1;
            content += w;
            i += len;
        }
    }
    if (content > max_line) max_line = content;
    stats->max_line_units = max_line;
    for (Root* r = doc_head(doc); r; r = r->next == &doc->sentinel ? nullptr : r->next) {
        if (r->ver.live) stats->live_versions++;
    }
    stats->record_count = store->record_count;
    for (U32 r = 0; r < store->record_count; r++) {
        if (store->records[r].refs > 0) stats->live_records++;
        if (store->records[r].refs == 0) stats->collectible_records++;
    }
    stats->segment_count = store->segment_count;
    for (U32 s = 0; s < store->segment_count; s++) {
        if (store->segments[s].live_records == 0) stats->empty_segments++;
    }
    if (store->node_color) {
        for (U32 i = 0; i < store->node_count; i++) {
            if (store->node_color[i] == (U8)GcColor::White) stats->gc_white++;
            else if (store->node_color[i] == (U8)GcColor::Grey) stats->gc_grey++;
            else stats->gc_black++;
            if (store->node_mutable && store->node_mutable[i]) stats->mutable_nodes++;
        }
    }
    return true;
}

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

static bool check_piece_node(Store* store, NodeId id, U8 is_root, U32 depth, U32* leaf_depth, U32* pieces, U64* units, char* err, U64 err_cap) {
    if (id.v >= store->node_count) return tree_fail(err, err_cap, "piece node id is outside the pool");
    U8* n = node_bytes(store, id);
    if (n[0] == 1) {
        if (*leaf_depth == 0xFFFFFFFFu) *leaf_depth = depth;
        if (*leaf_depth != depth) return tree_fail(err, err_cap, "piece leaves are not on one level");
        if (!is_root && (n[1] < kPieceLeafMin || n[1] > kPieceLeafCap)) return tree_fail(err, err_cap, "piece leaf occupancy is outside the balanced range");
        if (is_root && n[1] > kPieceLeafCap) return tree_fail(err, err_cap, "piece root leaf exceeds capacity");
        U64 sum = 0;
        for (U32 i = 0; i < n[1]; i++) {
            Piece p = read_piece(n + 16 + i * 32);
            if (p.unit_len == 0 && n[1] > 1) return tree_fail(err, err_cap, "piece tree contains a zero-length piece");
            sum += p.unit_len;
            (*pieces)++;
        }
        if (sum != get_u64(n + 8)) return tree_fail(err, err_cap, "piece leaf unit sum disagrees with its pieces");
        *units += sum;
        return true;
    }
    if (n[0] != 2) return tree_fail(err, err_cap, "piece tree node has the wrong kind");
    if (!is_root && (n[1] < kPieceFanMin || n[1] > kPieceFan)) return tree_fail(err, err_cap, "piece internal occupancy is outside the balanced range");
    if (is_root && (n[1] < 2 || n[1] > kPieceFan)) return tree_fail(err, err_cap, "piece root internal occupancy is invalid");
    U64 sum = 0;
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{get_u32(n + 16 + i * 12)};
        U64 child_units = 0;
        U32 before = *pieces;
        if (!check_piece_node(store, child, 0, depth + 1, leaf_depth, pieces, &child_units, err, err_cap)) return false;
        if (child_units != get_u64(n + 16 + i * 12 + 4)) return tree_fail(err, err_cap, "piece child unit sum disagrees with the child");
        if (*pieces < before) return tree_fail(err, err_cap, "piece count walk failed");
        sum += child_units;
    }
    if (sum != get_u64(n + 8)) return tree_fail(err, err_cap, "piece internal unit sum disagrees with its children");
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
        if (ver->form != DocForm::Tree) return tree_fail(err, err_cap, "live version is neither empty nor a tree");
        U32 leaf_depth = 0xFFFFFFFFu;
        U32 pieces = 0;
        U64 units = 0;
        if (!check_piece_node(store, ver->piece_root, 1, 0, &leaf_depth, &pieces, &units, err, err_cap)) return false;
        if (units != ver->units) {
            return tree_fail(err, err_cap, "piece tree units disagree with the version");
        }
        if (pieces == 0) return tree_fail(err, err_cap, "piece tree has no pieces");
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
