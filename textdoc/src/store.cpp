#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"

#include <string.h>

namespace textdoc {

struct Piece {
    RecordId record;
    U32 start;
    U32 bytes;
    U32 units;
};

struct LineLeaf {
    U32 content;
    U8 eol_len;
    U8 eol0;
    U8 eol1;
    U8 pad;
};

struct Node {
    U8 bytes[kNodeBytes];
};

struct Record {
    U8* data;
    U32 bytes;
    U32 units;
    U32 refs;
    Version version;
    SegmentId segment;
};

struct Segment {
    U8* data;
    U32 used;
    U32 live_records;
};

struct DocVer {
    Version version;
    NodeId piece_root;
    NodeId line_root;
    U32 units;
    U32 bytes;
    U8 live;
};

struct Doc {
    TextDocId id;
    Encoding encoding;
    U32 ver_count;
    U32 ver_cap;
    DocVer* vers;
    U8 open;
};

struct Store {
    Arena* arena;
    Node* nodes;
    U32 node_count;
    U32 node_cap;
    Record* records;
    U32 record_count;
    U32 record_cap;
    Segment* segments;
    U32 segment_count;
    U32 segment_cap;
    Doc docs[64];
    U32 doc_count;
};

static U8* node_bytes(Store* store, NodeId id) {
    return store->nodes[id.v].bytes;
}

static NodeId alloc_node(Store* store) {
    if (store->node_count == store->node_cap) {
        U32 cap = store->node_cap ? store->node_cap * 2 : 64;
        Node* next = (Node*)arena_alloc(store->arena, sizeof(Node) * cap, 64);
        if (store->nodes) memcpy(next, store->nodes, sizeof(Node) * store->node_count);
        store->nodes = next;
        store->node_cap = cap;
    }
    NodeId id{store->node_count++};
    memset(store->nodes[id.v].bytes, 0, kNodeBytes);
    return id;
}

static SegmentId alloc_segment(Store* store) {
    if (store->segment_count == store->segment_cap) {
        U32 cap = store->segment_cap ? store->segment_cap * 2 : 8;
        Segment* next = (Segment*)arena_alloc(store->arena, sizeof(Segment) * cap, 8);
        if (store->segments) memcpy(next, store->segments, sizeof(Segment) * store->segment_count);
        store->segments = next;
        store->segment_cap = cap;
    }
    SegmentId id{store->segment_count++};
    store->segments[id.v].data = (U8*)arena_alloc(store->arena, kSegmentBytes, 64);
    store->segments[id.v].used = 0;
    store->segments[id.v].live_records = 0;
    return id;
}

static U8* segment_take(Store* store, U32 bytes, SegmentId* segment) {
    U32 need = bytes ? bytes : 1;
    if (need > kSegmentBytes) {
        *segment = alloc_segment(store);
        store->segments[segment->v].used = need;
        U8* big = (U8*)arena_alloc(store->arena, need, 1);
        store->segments[segment->v].data = big;
        return big;
    }
    if (store->segment_count == 0 || store->segments[store->segment_count - 1].used + need > kSegmentBytes) {
        alloc_segment(store);
    }
    *segment = SegmentId{store->segment_count - 1};
    Segment* seg = &store->segments[segment->v];
    U8* out = seg->data + seg->used;
    seg->used += need;
    return out;
}

static RecordId alloc_record(Store* store, const U8* data, U32 bytes, Version version) {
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
    rec->units = (U32)utf16_units(data, bytes);
    rec->refs = 1;
    rec->version = version;
    store->segments[rec->segment.v].live_records++;
    return id;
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

static void set_u32(U8* p, U32 v) { memcpy(p, &v, 4); }
static U32 get_u32(const U8* p) { U32 v; memcpy(&v, p, 4); return v; }

static NodeId build_piece_tree(Store* store, const Piece* pieces, U32 count) {
    const U32 leaf_cap = 30;
    if (count <= leaf_cap) {
        NodeId id = alloc_node(store);
        U8* n = node_bytes(store, id);
        n[0] = 1;
        n[1] = (U8)count;
        U32 units = 0;
        for (U32 i = 0; i < count; i++) {
            U8* e = n + 16 + i * 16;
            set_u32(e + 0, pieces[i].record.v);
            set_u32(e + 4, pieces[i].start);
            set_u32(e + 8, pieces[i].bytes);
            set_u32(e + 12, pieces[i].units);
            units += pieces[i].units;
        }
        set_u32(n + 4, units);
        return id;
    }
    U32 child_count = (count + leaf_cap - 1) / leaf_cap;
    NodeId* children = (NodeId*)arena_alloc(store->arena, sizeof(NodeId) * child_count, 4);
    U32* sums = (U32*)arena_alloc(store->arena, sizeof(U32) * child_count, 4);
    for (U32 i = 0; i < child_count; i++) {
        U32 begin = i * leaf_cap;
        U32 n = count - begin;
        if (n > leaf_cap) n = leaf_cap;
        children[i] = build_piece_tree(store, pieces + begin, n);
        sums[i] = get_u32(node_bytes(store, children[i]) + 4);
    }
    NodeId id = alloc_node(store);
    U8* n = node_bytes(store, id);
    n[0] = 2;
    n[1] = (U8)child_count;
    U32 units = 0;
    for (U32 i = 0; i < child_count; i++) {
        U8* e = n + 16 + i * 8;
        set_u32(e + 0, children[i].v);
        set_u32(e + 4, sums[i]);
        units += sums[i];
    }
    set_u32(n + 4, units);
    return id;
}

static void collect_pieces(Store* store, NodeId id, Piece* out, U32* count) {
    U8* n = node_bytes(store, id);
    if (n[0] == 1) {
        for (U32 i = 0; i < n[1]; i++) {
            U8* e = n + 16 + i * 16;
            Piece p;
            p.record.v = get_u32(e + 0);
            p.start = get_u32(e + 4);
            p.bytes = get_u32(e + 8);
            p.units = get_u32(e + 12);
            out[(*count)++] = p;
        }
        return;
    }
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{get_u32(n + 16 + i * 8)};
        collect_pieces(store, child, out, count);
    }
}

static U32 materialize(Store* store, DocVer* ver, U8* out, U32 cap) {
    Piece pieces[4096];
    U32 count = 0;
    if (ver->piece_root.v != 0xFFFFFFFFu) collect_pieces(store, ver->piece_root, pieces, &count);
    U32 bytes = 0;
    for (U32 i = 0; i < count; i++) {
        Record* rec = &store->records[pieces[i].record.v];
        if (bytes + pieces[i].bytes > cap) break;
        memcpy(out + bytes, rec->data + pieces[i].start, pieces[i].bytes);
        bytes += pieces[i].bytes;
    }
    return bytes;
}

static bool is_eol(U8 c) { return c == '\n' || c == '\r'; }

static NodeId make_line_leaf(Store* store, const LineLeaf* lines, U32 line_count) {
    NodeId id = alloc_node(store);
    U8* n = node_bytes(store, id);
    n[0] = 3;
    n[1] = (U8)line_count;
    U32 units = 0;
    for (U32 li = 0; li < line_count; li++) {
        U8* e = n + 16 + li * 8;
        set_u32(e, lines[li].content);
        e[4] = lines[li].eol_len;
        e[5] = lines[li].eol0;
        e[6] = lines[li].eol1;
        units += lines[li].content + lines[li].eol_len;
    }
    set_u32(n + 4, units);
    set_u32(n + 8, line_count);
    return id;
}

static NodeId build_line_level(Store* store, const NodeId* nodes, const U32* line_sums, const U32* unit_sums, U32 count) {
    const U32 fan = 40;
    if (count <= fan) {
        NodeId id = alloc_node(store);
        U8* n = node_bytes(store, id);
        n[0] = 4;
        n[1] = (U8)count;
        U32 units = 0;
        U32 lines_sum = 0;
        for (U32 i = 0; i < count; i++) {
            U8* e = n + 16 + i * 12;
            set_u32(e + 0, nodes[i].v);
            set_u32(e + 4, line_sums[i]);
            set_u32(e + 8, unit_sums[i]);
            units += unit_sums[i];
            lines_sum += line_sums[i];
        }
        set_u32(n + 4, units);
        set_u32(n + 8, lines_sum);
        return id;
    }
    U32 groups = (count + fan - 1) / fan;
    NodeId* parents = (NodeId*)arena_alloc(store->arena, sizeof(NodeId) * groups, 4);
    U32* plines = (U32*)arena_alloc(store->arena, sizeof(U32) * groups, 4);
    U32* punits = (U32*)arena_alloc(store->arena, sizeof(U32) * groups, 4);
    for (U32 g = 0; g < groups; g++) {
        U32 begin = g * fan;
        U32 n = count - begin;
        if (n > fan) n = fan;
        parents[g] = build_line_level(store, nodes + begin, line_sums + begin, unit_sums + begin, n);
        U8* pn = node_bytes(store, parents[g]);
        plines[g] = get_u32(pn + 8);
        punits[g] = get_u32(pn + 4);
    }
    return build_line_level(store, parents, plines, punits, groups);
}

static NodeId build_line_tree(Store* store, const U8* text, U32 bytes) {
    U32 cap = bytes + 2;
    LineLeaf* lines = (LineLeaf*)arena_alloc(store->arena, sizeof(LineLeaf) * cap, 8);
    U32 line_count = 1;
    U32 content = 0;
    U32 i = 0;
    lines[0] = LineLeaf{0, 0, 0, 0, 0};
    while (i < bytes) {
        if (is_eol(text[i])) {
            U8 eol0 = text[i];
            U8 eol1 = 0;
            U8 eol_len = 1;
            if (text[i] == '\r' && i + 1 < bytes && text[i + 1] == '\n') {
                eol1 = '\n';
                eol_len = 2;
                i += 2;
            } else {
                i += 1;
            }
            lines[line_count - 1].content = content;
            lines[line_count - 1].eol_len = eol_len;
            lines[line_count - 1].eol0 = eol0;
            lines[line_count - 1].eol1 = eol1;
            content = 0;
            lines[line_count] = LineLeaf{0, 0, 0, 0, 0};
            line_count++;
        } else {
            U32 len = 1;
            if (text[i] >= 0xF0) len = 4;
            else if (text[i] >= 0xE0) len = 3;
            else if (text[i] >= 0xC0) len = 2;
            content += (len == 4) ? 2 : 1;
            i += len;
        }
    }
    lines[line_count - 1].content = content;

    const U32 leaf_cap = 60;
    if (line_count <= leaf_cap) return make_line_leaf(store, lines, line_count);
    U32 child_count = (line_count + leaf_cap - 1) / leaf_cap;
    NodeId* children = (NodeId*)arena_alloc(store->arena, sizeof(NodeId) * child_count, 4);
    U32* line_sums = (U32*)arena_alloc(store->arena, sizeof(U32) * child_count, 4);
    U32* unit_sums = (U32*)arena_alloc(store->arena, sizeof(U32) * child_count, 4);
    for (U32 c = 0; c < child_count; c++) {
        U32 begin = c * leaf_cap;
        U32 ln = line_count - begin;
        if (ln > leaf_cap) ln = leaf_cap;
        children[c] = make_line_leaf(store, lines + begin, ln);
        line_sums[c] = ln;
        unit_sums[c] = get_u32(node_bytes(store, children[c]) + 4);
    }
    return build_line_level(store, children, line_sums, unit_sums, child_count);
}

static void collect_lines(Store* store, NodeId id, LineLeaf* out, U32* count) {
    U8* n = node_bytes(store, id);
    if (n[0] == 3) {
        for (U32 i = 0; i < n[1]; i++) {
            U8* e = n + 16 + i * 8;
            LineLeaf line;
            line.content = get_u32(e);
            line.eol_len = e[4];
            line.eol0 = e[5];
            line.eol1 = e[6];
            out[(*count)++] = line;
        }
        return;
    }
    for (U32 i = 0; i < n[1]; i++) {
        NodeId child{get_u32(n + 16 + i * 12)};
        collect_lines(store, child, out, count);
    }
}

static void line_starts(Store* store, DocVer* ver, U32* starts, U32* line_count, LineLeaf* lines) {
    *line_count = 0;
    collect_lines(store, ver->line_root, lines, line_count);
    U32 off = 0;
    for (U32 i = 0; i < *line_count; i++) {
        starts[i] = off;
        off += lines[i].content + lines[i].eol_len;
    }
}

static U32 ensure_before_eol(U32 offset, U32 line_offset, const LineLeaf* lines, const U32* starts, U32 line_count, U32 line) {
    (void)starts;
    (void)line_count;
    U32 line_end = line_offset + lines[line].content + lines[line].eol_len;
    if (line + 1 == line_count) line_end = line_offset + lines[line].content;
    while (offset > line_offset && offset > line_offset + lines[line].content) offset--;
    (void)line_end;
    return offset;
}

static bool publish(Store* store, Doc* doc, Version version, const U8* text, U32 bytes) {
    if ((U64)bytes > kMaxDocBytes) return false;
    RecordId rec = alloc_record(store, text, bytes, version);
    Piece piece{rec, 0, bytes, (U32)utf16_units(text, bytes)};
    NodeId piece_root = build_piece_tree(store, &piece, bytes || true ? 1 : 1);
    if (bytes == 0) {
        Piece empty{rec, 0, 0, 0};
        piece_root = build_piece_tree(store, &empty, 1);
    }
    NodeId line_root = build_line_tree(store, text, bytes);
    if (doc->ver_count == doc->ver_cap) {
        U32 cap = doc->ver_cap ? doc->ver_cap * 2 : 8;
        DocVer* next = (DocVer*)arena_alloc(store->arena, sizeof(DocVer) * cap, 8);
        if (doc->vers) memcpy(next, doc->vers, sizeof(DocVer) * doc->ver_count);
        doc->vers = next;
        doc->ver_cap = cap;
    }
    DocVer* ver = &doc->vers[doc->ver_count++];
    ver->version = version;
    ver->piece_root = piece_root;
    ver->line_root = line_root;
    ver->units = piece.units;
    ver->bytes = bytes;
    ver->live = 1;
    return true;
}

Store* store_create(Arena* arena) {
    Store* store = (Store*)arena_alloc(arena, sizeof(Store), 16);
    memset(store, 0, sizeof(Store));
    store->arena = arena;
    return store;
}

bool store_open(Store* store, TextDocId id, Version version, Encoding encoding, const U8* text, U64 bytes, U64 declared_size) {
    if (encoding != Encoding::Utf16) return false;
    if (declared_size > kMaxDocBytes || bytes > kMaxDocBytes) return false;
    U8* decoded = (U8*)arena_alloc(store->arena, bytes * 3 + 4, 1);
    U64 n = utf8_decode_replace(text, bytes, decoded, bytes * 3 + 4);
    Doc* doc = find_doc(store, id);
    if (!doc) {
        if (store->doc_count >= 64) return false;
        doc = &store->docs[store->doc_count++];
        memset(doc, 0, sizeof(Doc));
        doc->id = id;
    }
    doc->encoding = encoding;
    doc->open = 1;
    doc->ver_count = 0;
    return publish(store, doc, version, decoded, (U32)n);
}

bool store_change_full(Store* store, TextDocId id, Version version, const U8* text, U64 bytes) {
    Doc* doc = find_doc(store, id);
    if (!doc) return false;
    if (bytes > kMaxDocBytes) return false;
    U8* decoded = (U8*)arena_alloc(store->arena, bytes * 3 + 4, 1);
    U64 n = utf8_decode_replace(text, bytes, decoded, bytes * 3 + 4);
    return publish(store, doc, version, decoded, (U32)n);
}

static I64 clamp_offset_at(Store* store, DocVer* ver, Position position) {
    U32 cap = ver->bytes + 2;
    LineLeaf* lines = (LineLeaf*)arena_alloc(store->arena, sizeof(LineLeaf) * cap, 8);
    U32* starts = (U32*)arena_alloc(store->arena, sizeof(U32) * cap, 4);
    U32 line_count = 0;
    line_starts(store, ver, starts, &line_count, lines);
    if (position.line >= (I64)line_count) return ver->units;
    if (position.line < 0) return 0;
    U32 line = (U32)position.line;
    U32 line_offset = starts[line];
    if (position.character <= 0) return line_offset;
    U32 next = (line + 1 < line_count) ? starts[line + 1] : ver->units;
    U32 offset = line_offset + (U32)position.character;
    if (offset > next) offset = next;
    return ensure_before_eol(offset, line_offset, lines, starts, line_count, line);
}

bool store_change_range(Store* store, TextDocId id, Version version, Range range, const U8* text, U64 bytes) {
    Doc* doc = find_doc(store, id);
    if (!doc) return false;
    DocVer* ver = current(doc);
    U8* cur = (U8*)arena_alloc(store->arena, ver->bytes + 1, 1);
    U32 cur_bytes = materialize(store, ver, cur, ver->bytes + 1);
    I64 start_u = clamp_offset_at(store, ver, range.start);
    I64 end_u = clamp_offset_at(store, ver, range.end);
    if (start_u > end_u) {
        I64 tmp = start_u;
        start_u = end_u;
        end_u = tmp;
    }
    U32 start_b = (U32)utf16_to_byte(cur, cur_bytes, (U64)start_u);
    U32 end_b = (U32)utf16_to_byte(cur, cur_bytes, (U64)end_u);
    U8* decoded = (U8*)arena_alloc(store->arena, bytes * 3 + 4, 1);
    U64 ins = utf8_decode_replace(text, bytes, decoded, bytes * 3 + 4);
    U32 next_bytes = start_b + (U32)ins + (cur_bytes - end_b);
    if ((U64)next_bytes > kMaxDocBytes) return false;
    U8* next = (U8*)arena_alloc(store->arena, next_bytes + 1, 1);
    memcpy(next, cur, start_b);
    memcpy(next + start_b, decoded, ins);
    memcpy(next + start_b + ins, cur + end_b, cur_bytes - end_b);
    return publish(store, doc, version, next, next_bytes);
}

bool store_close(Store* store, TextDocId id) {
    Doc* doc = find_doc(store, id);
    if (!doc) return false;
    doc->open = 0;
    return true;
}

bool store_has(Store* store, TextDocId id) { return find_doc(store, id) != nullptr; }

Version store_version(Store* store, TextDocId id) {
    DocVer* ver = current(find_doc(store, id));
    return ver ? ver->version : Version{0};
}

U64 store_line_count(Store* store, TextDocId id) {
    Doc* doc = find_doc(store, id);
    if (!doc) return 0;
    DocVer* ver = current(doc);
    LineLeaf* lines = (LineLeaf*)arena_alloc(store->arena, sizeof(LineLeaf) * (ver->bytes + 2), 8);
    U32 count = 0;
    collect_lines(store, ver->line_root, lines, &count);
    return count;
}

U64 store_get_text(Store* store, TextDocId id, U8* out, U64 cap) {
    Doc* doc = find_doc(store, id);
    if (!doc) return 0;
    return materialize(store, current(doc), out, (U32)cap);
}

U64 store_get_text_range(Store* store, TextDocId id, Range range, U8* out, U64 cap) {
    Doc* doc = find_doc(store, id);
    if (!doc) return 0;
    DocVer* ver = current(doc);
    U8* cur = (U8*)arena_alloc(store->arena, ver->bytes + 1, 1);
    U32 cur_bytes = materialize(store, ver, cur, ver->bytes + 1);
    I64 start_u = clamp_offset_at(store, ver, range.start);
    I64 end_u = clamp_offset_at(store, ver, range.end);
    if (start_u > end_u) {
        I64 tmp = start_u;
        start_u = end_u;
        end_u = tmp;
    }
    U32 start_b = (U32)utf16_to_byte(cur, cur_bytes, (U64)start_u);
    U32 end_b = (U32)utf16_to_byte(cur, cur_bytes, (U64)end_u);
    U32 n = end_b - start_b;
    if (n > cap) n = (U32)cap;
    memcpy(out, cur + start_b, n);
    return n;
}

Position store_position_at(Store* store, TextDocId id, I64 offset) {
    Doc* doc = find_doc(store, id);
    Position zero{0, 0};
    if (!doc) return zero;
    DocVer* ver = current(doc);
    if (offset < 0) offset = 0;
    if (offset > (I64)ver->units) offset = ver->units;
    U32 cap = ver->bytes + 2;
    LineLeaf* lines = (LineLeaf*)arena_alloc(store->arena, sizeof(LineLeaf) * cap, 8);
    U32* starts = (U32*)arena_alloc(store->arena, sizeof(U32) * cap, 4);
    U32 line_count = 0;
    line_starts(store, ver, starts, &line_count, lines);
    U32 line = 0;
    while (line + 1 < line_count && starts[line + 1] <= (U32)offset) line++;
    U32 adj = ensure_before_eol((U32)offset, starts[line], lines, starts, line_count, line);
    return Position{(I64)line, (I64)(adj - starts[line])};
}

I64 store_offset_at(Store* store, TextDocId id, Position position) {
    Doc* doc = find_doc(store, id);
    if (!doc) return 0;
    return clamp_offset_at(store, current(doc), position);
}

Range store_line_range(Store* store, TextDocId id, I64 line) {
    Range empty{{0, 0}, {0, 0}};
    Doc* doc = find_doc(store, id);
    if (!doc) return empty;
    DocVer* ver = current(doc);
    U32 cap = ver->bytes + 2;
    LineLeaf* lines = (LineLeaf*)arena_alloc(store->arena, sizeof(LineLeaf) * cap, 8);
    U32* starts = (U32*)arena_alloc(store->arena, sizeof(U32) * cap, 4);
    U32 line_count = 0;
    line_starts(store, ver, starts, &line_count, lines);
    if (line < 0) return empty;
    if (line >= (I64)line_count) {
        U32 last = line_count - 1;
        return Range{{(I64)last, 0}, {(I64)last, (I64)lines[last].content}};
    }
    return Range{{line, 0}, {line, (I64)lines[line].content}};
}

U64 store_eol(Store* store, TextDocId id, I64 line, U8* out, U64 cap) {
    Doc* doc = find_doc(store, id);
    if (!doc) return 0;
    DocVer* ver = current(doc);
    LineLeaf* lines = (LineLeaf*)arena_alloc(store->arena, sizeof(LineLeaf) * (ver->bytes + 2), 8);
    U32 count = 0;
    collect_lines(store, ver->line_root, lines, &count);
    if (line < 0 || line >= (I64)count) return 0;
    LineLeaf leaf = lines[line];
    if (leaf.eol_len == 0 || cap < leaf.eol_len) return 0;
    out[0] = leaf.eol0;
    if (leaf.eol_len == 2) out[1] = leaf.eol1;
    return leaf.eol_len;
}

void store_collect(Store* store, TextDocId id, Version version) {
    Doc* doc = find_doc(store, id);
    if (!doc) return;
    for (U32 i = 0; i + 1 < doc->ver_count; i++) {
        if (doc->vers[i].live && doc->vers[i].version.v <= version.v) {
            doc->vers[i].live = 0;
            Piece pieces[4096];
            U32 count = 0;
            collect_pieces(store, doc->vers[i].piece_root, pieces, &count);
            for (U32 p = 0; p < count; p++) {
                Record* rec = &store->records[pieces[p].record.v];
                if (rec->refs > 0) rec->refs--;
                if (rec->refs == 0 && store->segments[rec->segment.v].live_records > 0) {
                    store->segments[rec->segment.v].live_records--;
                }
            }
        }
    }
}

void store_collect_all(Store* store, TextDocId id) {
    Doc* doc = find_doc(store, id);
    if (!doc || doc->ver_count == 0) return;
    store_collect(store, id, Version{doc->vers[doc->ver_count - 1].version.v - 1});
}

}
