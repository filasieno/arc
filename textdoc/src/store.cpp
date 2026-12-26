#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"

#include <string.h>

namespace textdoc {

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

struct Page {
    Version version;
    U32 cap;
    U64 bytes;
    RecordId record;
    U32 refs;
    U8 live;
};

struct DocVer {
    Version version;
    DocForm form;
    U32 page_cap;
    PageId page;
    NodeId piece_root;
    NodeId line_root;
    U64 units;
    U64 bytes;
    U64 line_count;
    U8 live;
};

struct Doc {
    TextDocId id;
    Encoding encoding;
    U32 ver_count;
    U32 ver_cap;
    DocVer* vers;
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
    Page* pages;
    U32 page_count;
    U32 page_cap;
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
    GcPhase gc_phase;
    U32 sweep_node;
    U32 sweep_record;
    U32 sweep_segment;
};

static Store* S(ArcState* state) { return arc_state_store(state); }
static Arena* temp_arena(Store* store) { return arc_state_scratch(store->state); }

static void set_u32(U8* p, U32 v) { memcpy(p, &v, 4); }
static U32 get_u32(const U8* p) { U32 v; memcpy(&v, p, 4); return v; }
static void set_u64(U8* p, U64 v) { memcpy(p, &v, 8); }
static U64 get_u64(const U8* p) { U64 v; memcpy(&v, p, 8); return v; }

static U8* node_bytes(Store* store, NodeId id) { return store->nodes[id.v].bytes; }

static U32 page_cap_next(U32 prev_cap, U64 bytes);
static void retain_record(Store* store, RecordId id);
static void release_record(Store* store, RecordId id);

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
    store->node_mutable[id.v] = 0;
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
    return id;
}

static NodeId publish_root(Store* store, NodeId built) {
    return copy_node(store, built);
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

static RecordId alloc_record_cap(Store* store, TextDocId doc, const U8* data, U64 bytes, U64 reserved, Version version) {
    if (store->record_count == store->record_cap) {
        U32 cap = store->record_cap ? store->record_cap * 2 : 32;
        Record* next = (Record*)arena_alloc(store->arena, sizeof(Record) * cap, 16);
        if (store->records) memcpy(next, store->records, sizeof(Record) * store->record_count);
        store->records = next;
        store->record_cap = cap;
    }
    RecordId id{store->record_count++};
    Record* rec = &store->records[id.v];
    U64 take = reserved > bytes ? reserved : bytes;
    rec->data = segment_take(store, take, &rec->segment);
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

static RecordId alloc_record(Store* store, TextDocId doc, const U8* data, U64 bytes, Version version) {
    return alloc_record_cap(store, doc, data, bytes, bytes, version);
}

static PageId alloc_page(Store* store, TextDocId doc, Version version, const U8* text, U64 bytes, U32 cap) {
    if (store->page_count == store->page_cap) {
        U32 next_cap = store->page_cap ? store->page_cap * 2 : 16;
        Page* next = (Page*)arena_alloc(store->arena, sizeof(Page) * next_cap, 8);
        if (store->pages) memcpy(next, store->pages, sizeof(Page) * store->page_count);
        store->pages = next;
        store->page_cap = next_cap;
    }
    PageId id{store->page_count++};
    Page* page = &store->pages[id.v];
    page->version = version;
    page->cap = cap;
    page->bytes = bytes;
    page->record = alloc_record_cap(store, doc, text, bytes, cap, version);
    page->refs = 0;
    page->live = 1;
    return id;
}

static RecordId page_record(Store* store, PageId id) {
    return store->pages[id.v].record;
}

static void retain_page(Store* store, PageId id) {
    store->pages[id.v].refs++;
    retain_record(store, store->pages[id.v].record);
}

static void release_page(Store* store, PageId id) {
    Page* page = &store->pages[id.v];
    if (page->refs > 0) page->refs--;
    release_record(store, page->record);
    if (page->refs == 0) page->live = 0;
}

static void retain_record(Store* store, RecordId id) {
    store->records[id.v].refs++;
}

static void release_record(Store* store, RecordId id) {
    Record* rec = &store->records[id.v];
    if (rec->refs > 0) rec->refs--;
    if (rec->refs == 0 && store->segments[rec->segment.v].live_records > 0) {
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

static DocVer* current(Doc* doc) {
    if (!doc || doc->ver_count == 0) return nullptr;
    return &doc->vers[doc->ver_count - 1];
}

static DocVer* find_ver(Doc* doc, Version version) {
    if (!doc) return nullptr;
    DocVer* found = nullptr;
    for (U32 i = 0; i < doc->ver_count; i++) {
        if (doc->vers[i].live && doc->vers[i].version.v == version.v) found = &doc->vers[i];
    }
    return found ? found : current(doc);
}

static U32 page_cap_next(U32 prev_cap, U64 bytes) {
    if (bytes == 0 || bytes > 4096) return 0;
    U32 cap = prev_cap < 128 ? 128 : prev_cap;
    while (cap < bytes) {
        if (cap >= 4096) return 0;
        cap *= 2;
    }
    while (cap > 128 && bytes <= cap / 4) cap /= 2;
    while (cap < bytes) cap *= 2;
    return cap;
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
    p.end.byte = p.end.byte;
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

static NodeId make_piece_leaf(Store* store, const Piece* pieces, U32 count) {
    NodeId id = alloc_node(store);
    U8* n = node_bytes(store, id);
    n[0] = 1;
    n[1] = (U8)count;
    U64 units = 0;
    for (U32 i = 0; i < count; i++) {
        write_piece(n + 16 + i * 32, pieces[i]);
        units += pieces[i].unit_len;
    }
    set_u64(n + 8, units);
    return id;
}

static NodeId build_piece_level(Store* store, const NodeId* nodes, const U64* sums, U32 count) {
    const U32 fan = 40;
    if (count <= fan) {
        NodeId id = alloc_node(store);
        U8* n = node_bytes(store, id);
        n[0] = 2;
        n[1] = (U8)count;
        U64 units = 0;
        for (U32 i = 0; i < count; i++) {
            U8* e = n + 16 + i * 12;
            set_u32(e + 0, nodes[i].v);
            set_u64(e + 4, sums[i]);
            units += sums[i];
        }
        set_u64(n + 8, units);
        return id;
    }
    U32 groups = (count + fan - 1) / fan;
    NodeId* parents = (NodeId*)arena_alloc(store->arena, sizeof(NodeId) * groups, 4);
    U64* ps = (U64*)arena_alloc(store->arena, sizeof(U64) * groups, 8);
    for (U32 g = 0; g < groups; g++) {
        U32 begin = g * fan;
        U32 n = count - begin;
        if (n > fan) n = fan;
        parents[g] = build_piece_level(store, nodes + begin, sums + begin, n);
        ps[g] = get_u64(node_bytes(store, parents[g]) + 8);
    }
    return build_piece_level(store, parents, ps, groups);
}

static bool leaf_matches(Store* store, NodeId leaf, const Piece* pieces, U32 count) {
    U8* n = node_bytes(store, leaf);
    if (n[0] != 1 || n[1] != count) return false;
    for (U32 i = 0; i < count; i++) {
        Piece p = read_piece(n + 16 + i * 32);
        if (p.record.v != pieces[i].record.v || p.start.byte != pieces[i].start.byte || p.end.byte != pieces[i].end.byte) return false;
    }
    return true;
}

static void collect_piece_leaves(Store* store, NodeId id, NodeId* out, U32* count) {
    U8* n = node_bytes(store, id);
    if (n[0] == 1) {
        out[(*count)++] = id;
        return;
    }
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{get_u32(n + 16 + i * 12)};
        collect_piece_leaves(store, child, out, count);
    }
}

static void collect_piece_internals(Store* store, NodeId id, NodeId* out, U32* count) {
    U8* n = node_bytes(store, id);
    if (n[0] != 2) return;
    out[(*count)++] = id;
    for (U32 i = 0; i < n[1]; i++) {
        collect_piece_internals(store, NodeId{get_u32(n + 16 + i * 12)}, out, count);
    }
}

static bool piece_internal_matches(Store* store, NodeId id, const NodeId* children, U32 count) {
    U8* n = node_bytes(store, id);
    if (n[0] != 2 || n[1] != count) return false;
    for (U32 i = 0; i < count; i++) {
        if (get_u32(n + 16 + i * 12) != children[i].v) return false;
    }
    return true;
}

static NodeId reuse_or_build_piece_level(Store* store, const NodeId* nodes, const U64* sums, U32 count, NodeId* old_internals, U32 old_count) {
    const U32 fan = 40;
    if (count <= fan) {
        for (U32 i = 0; i < old_count; i++) {
            if (piece_internal_matches(store, old_internals[i], nodes, count)) return old_internals[i];
        }
        return build_piece_level(store, nodes, sums, count);
    }
    U32 groups = (count + fan - 1) / fan;
    NodeId* parents = (NodeId*)arena_alloc(store->arena, sizeof(NodeId) * groups, 4);
    U64* ps = (U64*)arena_alloc(store->arena, sizeof(U64) * groups, 8);
    for (U32 g = 0; g < groups; g++) {
        U32 begin = g * fan;
        U32 n = count - begin;
        if (n > fan) n = fan;
        parents[g] = reuse_or_build_piece_level(store, nodes + begin, sums + begin, n, old_internals, old_count);
        ps[g] = get_u64(node_bytes(store, parents[g]) + 8);
    }
    return reuse_or_build_piece_level(store, parents, ps, groups, old_internals, old_count);
}

static NodeId build_piece_tree(Store* store, const Piece* pieces, U32 count, NodeId old_root, U8 has_old) {
    const U32 leaf_cap = 15;
    NodeId built{0};
    if (count == 0) {
        Piece empty{};
        built = make_piece_leaf(store, &empty, 0);
        return publish_root(store, built);
    }
    U32 child_count = (count + leaf_cap - 1) / leaf_cap;
    NodeId* children = (NodeId*)arena_alloc(store->arena, sizeof(NodeId) * child_count, 4);
    U64* sums = (U64*)arena_alloc(store->arena, sizeof(U64) * child_count, 8);
    NodeId* old_leaves = nullptr;
    NodeId* old_internals = nullptr;
    U32 old_leaf_count = 0;
    U32 old_internal_count = 0;
    if (has_old) {
        old_leaves = (NodeId*)arena_alloc(store->arena, sizeof(NodeId) * (store->node_count + 1), 4);
        old_internals = (NodeId*)arena_alloc(store->arena, sizeof(NodeId) * (store->node_count + 1), 4);
        collect_piece_leaves(store, old_root, old_leaves, &old_leaf_count);
        collect_piece_internals(store, old_root, old_internals, &old_internal_count);
    }
    for (U32 i = 0; i < child_count; i++) {
        U32 begin = i * leaf_cap;
        U32 n = count - begin;
        if (n > leaf_cap) n = leaf_cap;
        NodeId reused{0xFFFFFFFFu};
        if (has_old) {
            for (U32 k = 0; k < old_leaf_count; k++) {
                if (leaf_matches(store, old_leaves[k], pieces + begin, n)) {
                    reused = old_leaves[k];
                    break;
                }
            }
        }
        children[i] = reused.v != 0xFFFFFFFFu ? reused : make_piece_leaf(store, pieces + begin, n);
        sums[i] = get_u64(node_bytes(store, children[i]) + 8);
    }
    if (child_count == 1) built = children[0];
    else built = reuse_or_build_piece_level(store, children, sums, child_count, old_internals ? old_internals : children, old_internal_count);
    return publish_root(store, built);
}

static void collect_pieces(Store* store, NodeId id, Piece* out, U32* count) {
    U8* n = node_bytes(store, id);
    if (n[0] == 1) {
        for (U32 i = 0; i < n[1]; i++) out[(*count)++] = read_piece(n + 16 + i * 32);
        return;
    }
    if (n[0] != 2) return;
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{get_u32(n + 16 + i * 12)};
        collect_pieces(store, child, out, count);
    }
}

static NodeId make_line_leaf(Store* store, const LineLeaf* lines, U32 count) {
    NodeId id = alloc_node(store);
    U8* n = node_bytes(store, id);
    n[0] = 3;
    n[1] = (U8)count;
    U64 units = 0;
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
    return id;
}

static NodeId build_line_level(Store* store, const NodeId* nodes, const U32* line_sums, const U64* unit_sums, U32 count) {
    const U32 fan = 31;
    if (count <= fan) {
        NodeId id = alloc_node(store);
        U8* n = node_bytes(store, id);
        n[0] = 4;
        n[1] = (U8)count;
        U64 units = 0;
        U32 lines = 0;
        for (U32 i = 0; i < count; i++) {
            U8* e = n + 16 + i * 16;
            set_u32(e + 0, nodes[i].v);
            set_u32(e + 4, line_sums[i]);
            set_u64(e + 8, unit_sums[i]);
            units += unit_sums[i];
            lines += line_sums[i];
        }
        set_u64(n + 8, units);
        set_u32(n + 4, lines);
        return id;
    }
    U32 groups = (count + fan - 1) / fan;
    NodeId* parents = (NodeId*)arena_alloc(store->arena, sizeof(NodeId) * groups, 4);
    U32* pl = (U32*)arena_alloc(store->arena, sizeof(U32) * groups, 4);
    U64* pu = (U64*)arena_alloc(store->arena, sizeof(U64) * groups, 8);
    for (U32 g = 0; g < groups; g++) {
        U32 begin = g * fan;
        U32 n = count - begin;
        if (n > fan) n = fan;
        parents[g] = build_line_level(store, nodes + begin, line_sums + begin, unit_sums + begin, n);
        U8* pn = node_bytes(store, parents[g]);
        pl[g] = get_u32(pn + 4);
        pu[g] = get_u64(pn + 8);
    }
    return build_line_level(store, parents, pl, pu, groups);
}

static void scan_piece_lines(Store* store, const Piece* pieces, U32 piece_count, LineLeaf* lines, U64* line_count, U64* units_out) {
    U64 lc = 1;
    U64 content = 0;
    U64 units = 0;
    U8 pending_cr = 0;
    lines[0] = LineLeaf{0, 0, 0, 0, {0, 0, 0, 0, 0}};
    for (U32 p = 0; p < piece_count; p++) {
        Record* rec = &store->records[pieces[p].record.v];
        U32 i = pieces[p].start.byte;
        U32 end = pieces[p].end.byte;
        while (i < end) {
            U8 c = rec->data[i];
            if (pending_cr) {
                pending_cr = 0;
                if (c == '\n') {
                    lines[lc - 1].eol_len = 2;
                    lines[lc - 1].eol1 = '\n';
                    units += 1;
                    i++;
                    continue;
                }
            }
            if (c == '\r' || c == '\n') {
                lines[lc - 1].content = content;
                lines[lc - 1].eol0 = c;
                lines[lc - 1].eol_len = 1;
                lines[lc - 1].eol1 = 0;
                content = 0;
                units += 1;
                i++;
                if (c == '\r' && i < end && rec->data[i] == '\n') {
                    lines[lc - 1].eol_len = 2;
                    lines[lc - 1].eol1 = '\n';
                    units += 1;
                    i++;
                } else if (c == '\r' && i == end) {
                    pending_cr = 1;
                }
                lines[lc] = LineLeaf{0, 0, 0, 0, {0, 0, 0, 0, 0}};
                lc++;
            } else {
                U32 w = utf8_unit_width(rec->data, i, end);
                U32 len = utf8_is_wtf8_surrogate(rec->data, i, end) ? 3 : utf8_seq_len(c);
                if (i + len > end) len = 1;
                content += w;
                units += w;
                i += len;
            }
        }
    }
    lines[lc - 1].content = content;
    *line_count = lc;
    *units_out = units;
}

static void collect_line_leaves(Store* store, NodeId id, NodeId* out, U32* count) {
    U8* n = node_bytes(store, id);
    if (n[0] == 3) {
        out[(*count)++] = id;
        return;
    }
    if (n[0] != 4) return;
    for (U32 i = 0; i < n[1]; i++) {
        collect_line_leaves(store, NodeId{get_u32(n + 16 + i * 16)}, out, count);
    }
}

static void collect_line_internals(Store* store, NodeId id, NodeId* out, U32* count) {
    U8* n = node_bytes(store, id);
    if (n[0] != 4) return;
    out[(*count)++] = id;
    for (U32 i = 0; i < n[1]; i++) {
        collect_line_internals(store, NodeId{get_u32(n + 16 + i * 16)}, out, count);
    }
}

static bool line_leaf_matches(Store* store, NodeId id, const LineLeaf* lines, U32 count) {
    U8* n = node_bytes(store, id);
    if (n[0] != 3 || n[1] != count) return false;
    for (U32 i = 0; i < count; i++) {
        U8* e = n + 16 + i * 16;
        if (get_u64(e) != lines[i].content || e[8] != lines[i].eol_len || e[9] != lines[i].eol0 || e[10] != lines[i].eol1) return false;
    }
    return true;
}

static bool line_internal_matches(Store* store, NodeId id, const NodeId* children, U32 count) {
    U8* n = node_bytes(store, id);
    if (n[0] != 4 || n[1] != count) return false;
    for (U32 i = 0; i < count; i++) {
        if (get_u32(n + 16 + i * 16) != children[i].v) return false;
    }
    return true;
}

static NodeId reuse_or_build_line_level(Store* store, const NodeId* nodes, const U32* line_sums, const U64* unit_sums, U32 count, NodeId* old_internals, U32 old_count) {
    const U32 fan = 31;
    if (count <= fan) {
        for (U32 i = 0; i < old_count; i++) {
            if (line_internal_matches(store, old_internals[i], nodes, count)) return old_internals[i];
        }
        return build_line_level(store, nodes, line_sums, unit_sums, count);
    }
    U32 groups = (count + fan - 1) / fan;
    NodeId* parents = (NodeId*)arena_alloc(store->arena, sizeof(NodeId) * groups, 4);
    U32* pl = (U32*)arena_alloc(store->arena, sizeof(U32) * groups, 4);
    U64* pu = (U64*)arena_alloc(store->arena, sizeof(U64) * groups, 8);
    for (U32 g = 0; g < groups; g++) {
        U32 begin = g * fan;
        U32 n = count - begin;
        if (n > fan) n = fan;
        parents[g] = reuse_or_build_line_level(store, nodes + begin, line_sums + begin, unit_sums + begin, n, old_internals, old_count);
        U8* pn = node_bytes(store, parents[g]);
        pl[g] = get_u32(pn + 4);
        pu[g] = get_u64(pn + 8);
    }
    return reuse_or_build_line_level(store, parents, pl, pu, groups, old_internals, old_count);
}

static NodeId build_line_tree_from_leaves(Store* store, const LineLeaf* lines, U64 line_count, NodeId old_root, U8 has_old) {
    const U32 leaf_cap = 30;
    NodeId built{0};
    NodeId* old_leaves = nullptr;
    NodeId* old_internals = nullptr;
    U32 old_leaf_count = 0;
    U32 old_internal_count = 0;
    if (has_old) {
        old_leaves = (NodeId*)arena_alloc(store->arena, sizeof(NodeId) * (store->node_count + 1), 4);
        old_internals = (NodeId*)arena_alloc(store->arena, sizeof(NodeId) * (store->node_count + 1), 4);
        collect_line_leaves(store, old_root, old_leaves, &old_leaf_count);
        collect_line_internals(store, old_root, old_internals, &old_internal_count);
    }
    if (line_count <= leaf_cap) {
        NodeId reused{0xFFFFFFFFu};
        if (has_old) {
            for (U32 k = 0; k < old_leaf_count; k++) {
                if (line_leaf_matches(store, old_leaves[k], lines, (U32)line_count)) {
                    reused = old_leaves[k];
                    break;
                }
            }
        }
        built = reused.v != 0xFFFFFFFFu ? reused : make_line_leaf(store, lines, (U32)line_count);
        return publish_root(store, built);
    }
    U32 child_count = (U32)((line_count + leaf_cap - 1) / leaf_cap);
    NodeId* children = (NodeId*)arena_alloc(store->arena, sizeof(NodeId) * child_count, 4);
    U32* line_sums = (U32*)arena_alloc(store->arena, sizeof(U32) * child_count, 4);
    U64* unit_sums = (U64*)arena_alloc(store->arena, sizeof(U64) * child_count, 8);
    for (U32 c = 0; c < child_count; c++) {
        U64 begin = (U64)c * leaf_cap;
        U32 ln = (U32)(line_count - begin);
        if (ln > leaf_cap) ln = leaf_cap;
        NodeId reused{0xFFFFFFFFu};
        if (has_old) {
            for (U32 k = 0; k < old_leaf_count; k++) {
                if (line_leaf_matches(store, old_leaves[k], lines + begin, ln)) {
                    reused = old_leaves[k];
                    break;
                }
            }
        }
        children[c] = reused.v != 0xFFFFFFFFu ? reused : make_line_leaf(store, lines + begin, ln);
        line_sums[c] = ln;
        unit_sums[c] = get_u64(node_bytes(store, children[c]) + 8);
    }
    built = reuse_or_build_line_level(store, children, line_sums, unit_sums, child_count, old_internals ? old_internals : children, old_internal_count);
    return publish_root(store, built);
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

static U64 materialize_pieces(Store* store, const Piece* pieces, U32 count, U8* out, U64 cap) {
    U64 bytes = 0;
    for (U32 i = 0; i < count; i++) {
        Record* rec = &store->records[pieces[i].record.v];
        U64 n = pieces[i].end.byte - pieces[i].start.byte;
        if (bytes + n > cap) n = cap - bytes;
        memcpy(out + bytes, rec->data + pieces[i].start.byte, n);
        bytes += n;
        if (bytes == cap) break;
    }
    return bytes;
}

static U64 ver_piece_count_cap(DocVer* ver) {
    return ver->bytes + ver->line_count + 8;
}

static U32 load_pieces(Store* store, DocVer* ver, Piece* out) {
    U32 count = 0;
    if (ver->form == DocForm::Tree) {
        collect_pieces(store, ver->piece_root, out, &count);
        return count;
    }
    if (ver->form == DocForm::Empty) return 0;
    RecordId rec_id = page_record(store, ver->page);
    Record* rec = &store->records[rec_id.v];
    out[count++] = make_piece(store, rec_id, 0, (U32)rec->bytes);
    return count;
}

static U64 materialize_ver(Store* store, DocVer* ver, U8* out, U64 cap) {
    if (ver->form == DocForm::Empty) return 0;
    if (ver->form == DocForm::Page) {
        Record* rec = &store->records[page_record(store, ver->page).v];
        U64 n = rec->bytes < cap ? rec->bytes : cap;
        memcpy(out, rec->data, n);
        return n;
    }
    Piece* pieces = (Piece*)arena_alloc(temp_arena(store), sizeof(Piece) * (ver_piece_count_cap(ver)), 8);
    U32 count = 0;
    collect_pieces(store, ver->piece_root, pieces, &count);
    return materialize_pieces(store, pieces, count, out, cap);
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

static void retain_ver_records(Store* store, TextDocId doc, DocVer* ver, const Piece* pieces, U32 count) {
    if (ver->form == DocForm::Page || ver->form == DocForm::Empty) {
        if (ver->form == DocForm::Page) retain_page(store, ver->page);
        return;
    }
    for (U32 i = 0; i < count; i++) {
        if (store->records[pieces[i].record.v].doc.v != doc.v) continue;
        retain_record(store, pieces[i].record);
    }
}

static bool publish_text(Store* store, Doc* doc, Version version, const U8* text, U64 bytes, NodeId old_piece, NodeId old_line, U8 has_old, U32 prev_cap) {
    if (bytes > kMaxDocBytes) return false;
    if (doc->ver_count == doc->ver_cap) {
        U32 cap = doc->ver_cap ? doc->ver_cap * 2 : 8;
        DocVer* next = (DocVer*)arena_alloc(store->arena, sizeof(DocVer) * cap, 8);
        if (doc->vers) memcpy(next, doc->vers, sizeof(DocVer) * doc->ver_count);
        doc->vers = next;
        doc->ver_cap = cap;
    }
    DocVer* ver = &doc->vers[doc->ver_count++];
    memset(ver, 0, sizeof(DocVer));
    ver->version = version;
    ver->live = 1;
    ver->bytes = bytes;
    if (bytes == 0) {
        ver->form = DocForm::Empty;
        ver->units = 0;
        ver->line_count = 1;
        return true;
    }
    if (bytes <= 4096) {
        ver->form = DocForm::Page;
        ver->page_cap = page_cap_next(prev_cap, bytes);
        ver->page = alloc_page(store, doc->id, version, text, bytes, ver->page_cap);
        retain_page(store, ver->page);
        RecordId rec = page_record(store, ver->page);
        ver->units = store->records[rec.v].units;
        LineLeaf* lines = (LineLeaf*)arena_alloc(store->arena, sizeof(LineLeaf) * (bytes + 2), 8);
        Piece piece = make_piece(store, rec, 0, (U32)bytes);
        U64 lc = 0;
        U64 units = 0;
        scan_piece_lines(store, &piece, 1, lines, &lc, &units);
        ver->line_count = lc;
        ver->units = units;
        return true;
    }
    ver->form = DocForm::Tree;
    U32 piece_cap = (U32)(bytes / 1024 + 8);
    Piece* pieces = (Piece*)arena_alloc(store->arena, sizeof(Piece) * piece_cap, 8);
    U32 piece_count = 0;
    U64 off = 0;
    while (off < bytes) {
        U64 chunk = bytes - off;
        if (chunk > kSegmentBytes) chunk = kSegmentBytes;
        while (chunk > 0 && off + chunk < bytes) {
            U8 c = text[off + chunk - 1];
            if (c == '\r') break;
            if ((text[off + chunk] & 0xC0) == 0x80) {
                chunk--;
                continue;
            }
            if (c == '\n' || c == '\r') break;
            break;
        }
        if (chunk == 0) chunk = 1;
        RecordId rec = alloc_record(store, doc->id, text + off, chunk, version);
        pieces[piece_count++] = make_piece(store, rec, 0, (U32)chunk);
        off += chunk;
    }
    ver->piece_root = build_piece_tree(store, pieces, piece_count, old_piece, has_old);
    LineLeaf* lines = (LineLeaf*)arena_alloc(store->arena, sizeof(LineLeaf) * (bytes + 2), 8);
    U64 lc = 0;
    U64 units = 0;
    scan_piece_lines(store, pieces, piece_count, lines, &lc, &units);
    ver->line_root = build_line_tree_from_leaves(store, lines, lc, old_line, has_old);
    ver->line_count = lc;
    ver->units = units;
    retain_ver_records(store, doc->id, ver, pieces, piece_count);
    return true;
}

static bool publish_pieces(Store* store, Doc* doc, Version version, Piece* pieces, U32 piece_count, NodeId old_piece, NodeId old_line, U8 has_old, U32 prev_cap) {
    U64 bytes = 0;
    for (U32 i = 0; i < piece_count; i++) bytes += pieces[i].end.byte - pieces[i].start.byte;
    if (bytes > kMaxDocBytes) return false;
    if (bytes <= 4096) {
        U8* flat = (U8*)arena_alloc(store->arena, bytes + 1, 1);
        materialize_pieces(store, pieces, piece_count, flat, bytes + 1);
        return publish_text(store, doc, version, flat, bytes, old_piece, old_line, has_old, prev_cap);
    }
    if (doc->ver_count == doc->ver_cap) {
        U32 cap = doc->ver_cap ? doc->ver_cap * 2 : 8;
        DocVer* next = (DocVer*)arena_alloc(store->arena, sizeof(DocVer) * cap, 8);
        if (doc->vers) memcpy(next, doc->vers, sizeof(DocVer) * doc->ver_count);
        doc->vers = next;
        doc->ver_cap = cap;
    }
    DocVer* ver = &doc->vers[doc->ver_count++];
    memset(ver, 0, sizeof(DocVer));
    ver->version = version;
    ver->live = 1;
    ver->form = DocForm::Tree;
    ver->bytes = bytes;
    ver->piece_root = build_piece_tree(store, pieces, piece_count, old_piece, has_old);
    LineLeaf* lines = (LineLeaf*)arena_alloc(store->arena, sizeof(LineLeaf) * (bytes + 2), 8);
    U64 lc = 0;
    U64 units = 0;
    scan_piece_lines(store, pieces, piece_count, lines, &lc, &units);
    ver->line_root = build_line_tree_from_leaves(store, lines, lc, old_line, has_old);
    ver->line_count = lc;
    ver->units = units;
    retain_ver_records(store, doc->id, ver, pieces, piece_count);
    return true;
}

static I64 clamp_offset_ver(Store* store, DocVer* ver, Position position) {
    if (ver->form != DocForm::Tree) {
        U8* text = (U8*)arena_alloc(temp_arena(store), ver->bytes + 1, 1);
        U64 n = materialize_ver(store, ver, text, ver->bytes + 1);
        LineLeaf* lines = (LineLeaf*)arena_alloc(temp_arena(store), sizeof(LineLeaf) * (n + 2), 8);
        Piece dummy{};
        U64 lc = 1;
        U64 units = 0;
        if (n == 0) {
            lines[0] = LineLeaf{0, 0, 0, 0, {0, 0, 0, 0, 0}};
        } else {
            RecordId tmp = page_record(store, ver->page);
            dummy = make_piece(store, tmp, 0, (U32)n);
            scan_piece_lines(store, &dummy, 1, lines, &lc, &units);
        }
        if (position.line >= (I64)lc) return (I64)ver->units;
        if (position.line < 0) return 0;
        U64 start = 0;
        for (I64 i = 0; i < position.line; i++) start += lines[i].content + lines[i].eol_len;
        if (position.character <= 0) return (I64)start;
        U64 next = start + lines[position.line].content + lines[position.line].eol_len;
        if (position.line + 1 == (I64)lc) next = start + lines[position.line].content;
        U64 offset = start + (U64)position.character;
        if (offset > next) offset = next;
        while (offset > start && offset > start + lines[position.line].content) offset--;
        return (I64)offset;
    }
    U64 lc = line_tree_count(store, ver->line_root);
    if (position.line >= (I64)lc) return (I64)ver->units;
    if (position.line < 0) return 0;
    LineLeaf leaf{};
    U64 start = 0;
    line_leaf_at(store, ver->line_root, (U64)position.line, &leaf, &start);
    if (position.character <= 0) return (I64)start;
    U64 next = start + leaf.content + leaf.eol_len;
    if ((U64)position.line + 1 == lc) next = start + leaf.content;
    U64 offset = start + (U64)position.character;
    if (offset > next) offset = next;
    while (offset > start && offset > start + leaf.content) offset--;
    return (I64)offset;
}

static U32 split_pieces_at(Store* store, Piece* pieces, U32 count, U64 offset, Piece* out) {
    U32 o = 0;
    U64 seen = 0;
    for (U32 i = 0; i < count; i++) {
        if (offset <= seen || offset >= seen + pieces[i].unit_len) {
            out[o++] = pieces[i];
            seen += pieces[i].unit_len;
            continue;
        }
        Record* rec = &store->records[pieces[i].record.v];
        U64 local = offset - seen;
        U32 byte = pieces[i].start.byte + (U32)utf16_to_byte(rec->data + pieces[i].start.byte, pieces[i].end.byte - pieces[i].start.byte, local);
        if (byte > pieces[i].start.byte) out[o++] = make_piece(store, pieces[i].record, pieces[i].start.byte, byte);
        if (byte < pieces[i].end.byte) out[o++] = make_piece(store, pieces[i].record, byte, pieces[i].end.byte);
        seen += pieces[i].unit_len;
    }
    return o;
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
            if (store->docs) memcpy(next, store->docs, sizeof(Doc) * store->doc_count);
            store->docs = next;
            store->doc_cap = cap;
        }
        doc = &store->docs[store->doc_count++];
        memset(doc, 0, sizeof(Doc));
        doc->id = id;
    }
    doc->encoding = encoding;
    doc->open = 1;
    doc->ver_count = 0;
    store->report_count = 0;
    return publish_text(store, doc, version, decoded, n, NodeId{0}, NodeId{0}, 0, 0);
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
    NodeId old_piece = prev->form == DocForm::Tree ? prev->piece_root : NodeId{0};
    NodeId old_line = prev->form == DocForm::Tree ? prev->line_root : NodeId{0};
    U32 prev_cap = prev->form == DocForm::Page ? prev->page_cap : 0;
    return publish_text(store, doc, version, decoded, n, old_piece, old_line, prev->form == DocForm::Tree, prev_cap);
}

bool store_change_range(ArcState* state, TextDocId id, Version version, Range range, const U8* text, U64 bytes) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc) return false;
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
    U8* cur = (U8*)arena_alloc(temp_arena(store), ver->bytes + 1, 1);
    U64 cur_bytes = materialize_ver(store, ver, cur, ver->bytes + 1);
    U64 out_cap = (ver->units + utf16_units(decoded, ins) + 2) * 3 + 4;
    U8* next = (U8*)arena_alloc(store->arena, out_cap, 1);
    U64 next_bytes = utf16_replace_wtf8(cur, cur_bytes, (U64)start_u, (U64)end_u, decoded, ins, next, out_cap);
    add_report(store, EditReport{range, (U64)(end_u - start_u), utf16_units(decoded, ins), 0});
    NodeId old_piece = ver->form == DocForm::Tree ? ver->piece_root : NodeId{0};
    NodeId old_line = ver->form == DocForm::Tree ? ver->line_root : NodeId{0};
    U32 prev_cap = ver->form == DocForm::Page ? ver->page_cap : 0;
    return publish_text(store, doc, version, next, next_bytes, old_piece, old_line, ver->form == DocForm::Tree, prev_cap);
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
    return materialize_ver(store, ver, out, cap);
}

U64 store_get_text_range(ArcState* state, TextDocId id, Range range, U8* out, U64 cap) {
    Store* store = S(state);
    DocVer* ver = current(find_doc(store, id));
    if (!ver) return 0;
    U8* cur = (U8*)arena_alloc(temp_arena(store), ver->bytes + 1, 1);
    U64 cur_bytes = materialize_ver(store, ver, cur, ver->bytes + 1);
    I64 start_u = clamp_offset_ver(store, ver, range.start);
    I64 end_u = clamp_offset_ver(store, ver, range.end);
    if (start_u > end_u) {
        I64 tmp = start_u;
        start_u = end_u;
        end_u = tmp;
    }
    return utf16_encode_wtf8(cur, cur_bytes, (U64)start_u, (U64)end_u, out, cap);
}

Position store_position_at(ArcState* state, TextDocId id, I64 offset) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    Position zero{0, 0};
    if (!doc) return zero;
    DocVer* ver = current(doc);
    if (offset < 0) offset = 0;
    if (offset > (I64)ver->units) offset = (I64)ver->units;
    if (ver->form == DocForm::Tree) {
        U64 line_start = 0;
        U64 line = line_of_offset(store, ver->line_root, (U64)offset, &line_start);
        LineLeaf leaf{};
        U64 start = 0;
        line_leaf_at(store, ver->line_root, line, &leaf, &start);
        U64 adj = (U64)offset;
        while (adj > start && adj > start + leaf.content) adj--;
        return Position{(I64)line, (I64)(adj - start)};
    }
    U8* text = (U8*)arena_alloc(temp_arena(store), ver->bytes + 1, 1);
    U64 n = materialize_ver(store, ver, text, ver->bytes + 1);
    LineLeaf* lines = (LineLeaf*)arena_alloc(temp_arena(store), sizeof(LineLeaf) * (n + 2), 8);
    U64 lc = 1;
    U64 units = 0;
    if (n == 0) lines[0] = LineLeaf{0, 0, 0, 0, {0, 0, 0, 0, 0}};
    else {
        Piece p = make_piece(store, page_record(store, ver->page), 0, (U32)n);
        scan_piece_lines(store, &p, 1, lines, &lc, &units);
    }
    U64 start = 0;
    U64 line = 0;
    for (; line + 1 < lc; line++) {
        U64 next = start + lines[line].content + lines[line].eol_len;
        if ((U64)offset < next) break;
        start = next;
    }
    U64 adj = (U64)offset;
    while (adj > start && adj > start + lines[line].content) adj--;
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
    if (ver->form == DocForm::Tree) {
        U64 lc = ver->line_count;
        if ((U64)line >= lc) line = (I64)lc - 1;
        LineLeaf leaf{};
        U64 start = 0;
        line_leaf_at(store, ver->line_root, (U64)line, &leaf, &start);
        return Range{{line, 0}, {line, (I64)leaf.content}};
    }
    Position a{line, 0};
    if (line >= (I64)ver->line_count) line = (I64)ver->line_count - 1;
    I64 start = store_offset_at(state, id, Position{line, 0});
    Position end = store_position_at(state, id, start);
    LineLeaf leaf{};
    U8* text = (U8*)arena_alloc(temp_arena(store), ver->bytes + 1, 1);
    U64 n = materialize_ver(store, ver, text, ver->bytes + 1);
    LineLeaf* lines = (LineLeaf*)arena_alloc(temp_arena(store), sizeof(LineLeaf) * (n + 2), 8);
    U64 lc = 1;
    U64 units = 0;
    if (n == 0) lines[0] = LineLeaf{0, 0, 0, 0, {0, 0, 0, 0, 0}};
    else {
        Piece p = make_piece(store, page_record(store, ver->page), 0, (U32)n);
        scan_piece_lines(store, &p, 1, lines, &lc, &units);
    }
    if ((U64)line >= lc) line = (I64)lc - 1;
    leaf = lines[line];
    (void)a;
    (void)end;
    return Range{{line, 0}, {line, (I64)leaf.content}};
}

U64 store_eol(ArcState* state, TextDocId id, I64 line, U8* out, U64 cap) {
    Store* store = S(state);
    DocVer* ver = current(find_doc(store, id));
    if (!ver || line < 0 || (U64)line >= ver->line_count) return 0;
    LineLeaf leaf{};
    if (ver->form == DocForm::Tree) {
        U64 start = 0;
        line_leaf_at(store, ver->line_root, (U64)line, &leaf, &start);
    } else {
        U8* text = (U8*)arena_alloc(temp_arena(store), ver->bytes + 1, 1);
        U64 n = materialize_ver(store, ver, text, ver->bytes + 1);
        LineLeaf* lines = (LineLeaf*)arena_alloc(temp_arena(store), sizeof(LineLeaf) * (n + 2), 8);
        U64 lc = 1;
        U64 units = 0;
        if (n == 0) lines[0] = LineLeaf{0, 0, 0, 0, {0, 0, 0, 0, 0}};
        else {
            Piece p = make_piece(store, page_record(store, ver->page), 0, (U32)n);
            scan_piece_lines(store, &p, 1, lines, &lc, &units);
        }
        leaf = lines[line];
    }
    if (leaf.eol_len == 0 || cap < leaf.eol_len) return 0;
    out[0] = leaf.eol0;
    if (leaf.eol_len == 2) out[1] = leaf.eol1;
    return leaf.eol_len;
}

static bool doc_current_is_last(Doc* doc) {
    if (!doc || doc->ver_count == 0) return false;
    U32 live = 0;
    for (U32 i = 0; i < doc->ver_count; i++) {
        if (doc->vers[i].live) live++;
    }
    return live == 1 && doc->vers[doc->ver_count - 1].live;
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
            for (U32 v = 0; v < doc->ver_count; v++) {
                if (!doc->vers[v].live || doc->vers[v].form != DocForm::Tree) continue;
                mark_reachable(store, doc->vers[v].piece_root, old_seen);
                mark_reachable(store, doc->vers[v].line_root, old_seen);
            }
            continue;
        }
        DocVer* cur = &doc->vers[doc->ver_count - 1];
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
        for (U32 v = 0; v < doc->ver_count; v++) {
            if (!doc->vers[v].live || doc->vers[v].form != DocForm::Tree) continue;
            shade_node(store, doc->vers[v].piece_root);
            shade_node(store, doc->vers[v].line_root);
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

// Text records stay immutable and shared. A record is collectible only when
// every live page or piece has dropped its ref. Segments return to the pool
// only after every record in the segment is collectible. Compaction waits for
// a record-id indirection table so piece ids stay stable.
static U32 gc_sweep_records_budget(Store* store, U32 budget) {
    U32 done = 0;
    while (done < budget && store->sweep_record < store->record_count) {
        Record* rec = &store->records[store->sweep_record++];
        if (rec->refs == 0 && rec->segment.v < store->segment_count) {
            Segment* seg = &store->segments[rec->segment.v];
            if (seg->live_records > 0) {
                // live_records is maintained by release_record; keep the sweep
                // as a consistency pass rather than a second decrement.
            }
        }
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

void store_gc_begin(ArcState* state) {
    gc_begin(S(state));
}

U32 store_gc_step(ArcState* state, U32 budget) {
    Store* store = S(state);
    if (budget == 0) budget = 1;
    if (store->gc_phase == GcPhase::Idle) return 0;
    if (store->gc_phase == GcPhase::Mark) return gc_mark_budget(store, budget);
    if (store->gc_phase == GcPhase::SweepNodes) return gc_sweep_nodes_budget(store, budget);
    return gc_sweep_records_budget(store, budget);
}

bool store_gc_pending(ArcState* state) {
    return S(state)->gc_phase != GcPhase::Idle;
}

void store_collect(ArcState* state, TextDocId id, Version version) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc || doc->ver_count == 0) return;
    Version current_ver = doc->vers[doc->ver_count - 1].version;
    I32 limit = version.v;
    if (limit >= current_ver.v) limit = current_ver.v - 1;
    for (U32 i = 0; i + 1 < doc->ver_count; i++) {
        if (doc->vers[i].live && doc->vers[i].version.v <= limit) {
            doc->vers[i].live = 0;
            if (doc->vers[i].form == DocForm::Page) release_page(store, doc->vers[i].page);
            if (doc->vers[i].form == DocForm::Tree) {
                Piece* pieces = (Piece*)arena_alloc(temp_arena(store), sizeof(Piece) * ver_piece_count_cap(&doc->vers[i]), 8);
                U32 count = 0;
                collect_pieces(store, doc->vers[i].piece_root, pieces, &count);
                for (U32 p = 0; p < count; p++) release_record(store, pieces[p].record);
            }
        }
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
    store_collect(state, id, doc->vers[doc->ver_count - 1].version);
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
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    DocVer* ver = find_ver(doc, version);
    if (!ver) return false;
    cursor->v = 0;
    return store_snapshot_next(state, id, version, chunk, cursor);
}

bool store_snapshot_next(ArcState* state, TextDocId id, Version version, Chunk* chunk, PieceId* cursor) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    DocVer* ver = find_ver(doc, version);
    if (!ver) return false;
    Piece* pieces = (Piece*)arena_alloc(temp_arena(store), sizeof(Piece) * ver_piece_count_cap(ver), 8);
    U32 count = load_pieces(store, ver, pieces);
    if (cursor->v >= count) return false;
    Piece p = pieces[cursor->v];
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
    materialize_ver(store, ver, cur, bytes + 1);
    return memcmp(cur, text, bytes) == 0;
}

PageId store_page_id(ArcState* state, TextDocId id, Version version) {
    DocVer* ver = find_ver(find_doc(S(state), id), version);
    if (!ver || ver->form != DocForm::Page) return PageId{0xFFFFFFFFu};
    return ver->page;
}

Version store_page_version(ArcState* state, TextDocId id, Version version) {
    Store* store = S(state);
    DocVer* ver = find_ver(find_doc(store, id), version);
    if (!ver || ver->form != DocForm::Page) return Version{0};
    return store->pages[ver->page.v].version;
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
    stats->page_cap = ver->page_cap;
    stats->bytes = ver->bytes;
    stats->units = ver->units;
    stats->line_count = ver->line_count;
    stats->page = ver->page;
    stats->piece_root = TextRootId{ver->piece_root.v};
    stats->line_root = TextRootId{ver->line_root.v};
    if (ver->form == DocForm::Page) stats->page_version = store->pages[ver->page.v].version;
    U8* text = (U8*)arena_alloc(temp_arena(store), ver->bytes + 1, 1);
    U64 n = materialize_ver(store, ver, text, ver->bytes + 1);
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
    if (ver->form == DocForm::Tree) {
        Piece* pieces = (Piece*)arena_alloc(temp_arena(store), sizeof(Piece) * ver_piece_count_cap(ver), 8);
        U32 count = 0;
        collect_pieces(store, ver->piece_root, pieces, &count);
        stats->piece_count = count;
        stats->piece_units = get_u64(node_bytes(store, ver->piece_root) + 8);
        stats->line_units = get_u64(node_bytes(store, ver->line_root) + 8);
        stats->line_nodes = line_tree_count(store, ver->line_root);
    } else {
        stats->piece_count = ver->form == DocForm::Empty ? 0 : 1;
        stats->piece_units = ver->units;
        stats->line_units = ver->units;
        stats->line_nodes = ver->line_count;
    }
    for (U32 v = 0; v < doc->ver_count; v++) {
        if (doc->vers[v].live) stats->live_versions++;
    }
    stats->record_count = store->record_count;
    for (U32 r = 0; r < store->record_count; r++) {
        if (store->records[r].refs > 0) stats->live_records++;
    }
    stats->segment_count = store->segment_count;
    for (U32 s = 0; s < store->segment_count; s++) {
        if (store->segments[s].live_records == 0) stats->empty_segments++;
    }
    for (U32 r = 0; r < store->record_count; r++) {
        if (store->records[r].refs == 0) stats->collectible_records++;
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

}
