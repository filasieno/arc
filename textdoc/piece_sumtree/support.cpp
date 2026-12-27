#include "piece_sumtree/sum_internal.hpp"

#include <string.h>
#include <stdio.h>
#include "textdoc/invariants.hpp"

namespace textdoc {

Store* S(ArcState* state) { return arc_state_store(state); }
Arena* temp_arena(Store* store) { return arc_state_scratch(store->state); }

U8* sum_node_bytes(Store* store, NodeId id) { return store->nodes + (U64)id.v * kSumNodeBytes; }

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

NodeId sum_alloc_node(Store* store) {
    NodeId id{0};
    if (store->node_free_count > 0) {
        id.v = store->node_free[--store->node_free_count];
    } else {
        if (store->node_count == store->node_cap) {
            U32 cap = store->node_cap ? store->node_cap * 2 : 64;
            U8* next = (U8*)arena_alloc(store->arena, (U64)cap * kSumNodeBytes, 64);
            if (store->nodes) memcpy(next, store->nodes, (U64)store->node_count * kSumNodeBytes);
            store->nodes = next;
            store->node_cap = cap;
        }
        id.v = store->node_count++;
    }
    memset(sum_node_bytes(store, id), 0, kSumNodeBytes);
    ensure_node_gc(store, store->node_count);
    store->node_mutable[id.v] = 1;
    if (store->node_version_cap < store->node_count) {
        U32 cap = store->node_version_cap ? store->node_version_cap : 64;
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
    NodeId id = sum_alloc_node(store);
    memcpy(sum_node_bytes(store, id), sum_node_bytes(store, src), kSumNodeBytes);
    retain_leaf_bufs(store, id);
    return id;
}

NodeId sum_writable(Store* store, NodeId id) {
    if (!store->persist) {
        if (id.v < store->node_version_cap) store->node_version[id.v] = store->write_gen;
        if (store->node_mutable && id.v < store->node_color_cap) store->node_mutable[id.v] = 1;
        return id;
    }
    if (id.v < store->node_version_cap && store->node_version[id.v] == store->write_gen) return id;
    return copy_node(store, id);
}

void sum_path_writable(Store* store, SumPath* path) {
    for (U32 i = 0; i < path->depth; i++) {
        path->frames[i].node = sum_writable(store, path->frames[i].node);
        if (i > 0) internal_set_child(store, path->frames[i - 1].node, path->frames[i - 1].child, path->frames[i].node);
    }
}

static U32 count_buffer_lines(const U8* data, U64 bytes, U64* units) {
    U32 lines = 1;
    U64 seen = 0;
    U64 i = 0;
    while (i < bytes) {
        if (data[i] == '\r' || data[i] == '\n') {
            if (data[i] == '\r' && i + 1 < bytes && data[i + 1] == '\n') {
                seen += 2;
                i += 2;
            } else {
                seen += 1;
                i += 1;
            }
            lines++;
        } else {
            U32 len = utf8_is_wtf8_surrogate(data, i, bytes) ? 3 : utf8_seq_len(data[i]);
            if (i + len > bytes) len = 1;
            seen += utf8_unit_width(data, i, bytes);
            i += len;
        }
    }
    if (units) *units = seen;
    return lines;
}

void fill_line_starts(Store* store, TextBuf* buf) {
    U64 units = 0;
    U32 lines = count_buffer_lines(buf->data, buf->bytes, &units);
    buf->line_starts = (U32*)arena_alloc(store->arena, sizeof(U32) * lines, 4);
    buf->line_units = (U32*)arena_alloc(store->arena, sizeof(U32) * lines, 4);
    buf->line_starts[0] = 0;
    buf->line_units[0] = 0;
    buf->line_count = 1;
    buf->units = units;
    U64 i = 0;
    U64 seen = 0;
    while (i < buf->bytes) {
        if (buf->data[i] == '\r' || buf->data[i] == '\n') {
            U32 len = (buf->data[i] == '\r' && i + 1 < buf->bytes && buf->data[i + 1] == '\n') ? 2 : 1;
            i += len;
            seen += len;
            buf->line_starts[buf->line_count] = (U32)i;
            buf->line_units[buf->line_count] = (U32)seen;
            buf->line_count++;
        } else {
            U32 len = utf8_is_wtf8_surrogate(buf->data, i, buf->bytes) ? 3 : utf8_seq_len(buf->data[i]);
            if (i + len > buf->bytes) len = 1;
            seen += utf8_unit_width(buf->data, i, buf->bytes);
            i += len;
        }
    }
}

U8 utf8_needs_replace(const U8* text, U64 bytes) {
    U64 i = 0;
    while (i < bytes) {
        U8 c = text[i];
        if (c < 0x80) {
            i++;
            continue;
        }
        U32 need = 0;
        U32 cp = 0;
        if ((c & 0xE0) == 0xC0) {
            cp = c & 0x1F;
            need = 1;
        } else if ((c & 0xF0) == 0xE0) {
            cp = c & 0x0F;
            need = 2;
        } else if ((c & 0xF8) == 0xF0) {
            cp = c & 0x07;
            need = 3;
        } else {
            return 1;
        }
        if (i + need >= bytes) return 1;
        for (U32 k = 1; k <= need; k++) {
            U8 cc = text[i + k];
            if ((cc & 0xC0) != 0x80) return 1;
            cp = (cp << 6) | (cc & 0x3F);
        }
        if ((need == 1 && cp < 0x80) || (need == 2 && cp < 0x800) || (need == 3 && cp < 0x10000) || cp > 0x10FFFF) return 1;
        i += need + 1;
    }
    return 0;
}

U64 buf_units_at_byte(Store* store, U32 buf, U32 byte) {
    TextBuf* b = &store->bufs[buf];
    if (byte >= b->bytes) return b->units;
    U32 lo = 0;
    U32 hi = b->line_count;
    while (lo + 1 < hi) {
        U32 mid = lo + (hi - lo) / 2;
        if (b->line_starts[mid] <= byte) lo = mid;
        else hi = mid;
    }
    U32 line_byte = b->line_starts[lo];
    return (U64)b->line_units[lo] + utf16_units(b->data + line_byte, byte - line_byte);
}

static U8 piece_break_len_at(const U8* data, U32 next) {
    if (next >= 2 && data[next - 1] == '\n' && data[next - 2] == '\r') return 2;
    return 1;
}

static U8 piece_leading_split(Store* store, const SumPiece& piece) {
    if (piece.embed_len || piece.start == 0 || piece.end <= piece.start) return 0;
    TextBuf* buf = &store->bufs[piece.buf];
    return (U8)(piece.start < buf->bytes && buf->data[piece.start] == '\n' && buf->data[piece.start - 1] == '\r');
}

static U8 piece_trailing_split(Store* store, const SumPiece& piece) {
    if (piece.embed_len || piece.end <= piece.start) return 0;
    TextBuf* buf = &store->bufs[piece.buf];
    return (U8)(piece.end < buf->bytes && buf->data[piece.end - 1] == '\r' && buf->data[piece.end] == '\n');
}

static U32 first_line_start_after(TextBuf* buf, U32 byte) {
    U32 lo = 0;
    U32 hi = buf->line_count;
    while (lo < hi) {
        U32 mid = lo + (hi - lo) / 2;
        if (buf->line_starts[mid] <= byte) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

U32 sum_piece_break_count(Store* store, const SumPiece& piece) {
    U64 bytes = 0;
    const U8* text = sum_piece_text(store, piece, &bytes);
    if (piece.embed_len) return text_mark(text, bytes).breaks;
    TextBuf* buf = &store->bufs[piece.buf];
    U32 count = piece_leading_split(store, piece) ? 1 : 0;
    U32 i = first_line_start_after(buf, piece.start);
    while (i < buf->line_count && buf->line_starts[i] <= piece.end) {
        U32 next = buf->line_starts[i];
        U8 len = piece_break_len_at(buf->data, next);
        if (next >= len && next - len >= piece.start) count++;
        i++;
    }
    if (piece_trailing_split(store, piece)) count++;
    return count;
}

U8 sum_piece_break_at(Store* store, const SumPiece& piece, U32 index, U64* local_units, U8* eol_len, U8* eol0, U8* eol1) {
    U64 bytes = 0;
    const U8* text = sum_piece_text(store, piece, &bytes);
    if (piece.embed_len) {
        U32 seen = 0;
        U64 i = 0;
        while (i < bytes) {
            if (text[i] == '\r' || text[i] == '\n') {
                U8 len = (text[i] == '\r' && i + 1 < bytes && text[i + 1] == '\n') ? 2 : 1;
                if (seen == index) {
                    *local_units = utf16_units(text, i);
                    *eol_len = len;
                    *eol0 = text[i];
                    *eol1 = len == 2 ? text[i + 1] : 0;
                    return 1;
                }
                seen++;
                i += len;
            } else {
                i += utf8_is_wtf8_surrogate(text, i, bytes) ? 3 : utf8_seq_len(text[i]);
            }
        }
        return 0;
    }
    TextBuf* buf = &store->bufs[piece.buf];
    U32 seen = 0;
    if (piece_leading_split(store, piece)) {
        if (index == 0) {
            *local_units = 0;
            *eol_len = 1;
            *eol0 = '\n';
            *eol1 = 0;
            return 1;
        }
        seen = 1;
    }
    U64 base_units = buf_units_at_byte(store, piece.buf, piece.start);
    U32 i = first_line_start_after(buf, piece.start);
    while (i < buf->line_count && buf->line_starts[i] <= piece.end) {
        U32 next = buf->line_starts[i];
        U8 len = piece_break_len_at(buf->data, next);
        U32 start = next - len;
        if (start >= piece.start) {
            if (seen == index) {
                *local_units = (U64)buf->line_units[i] - len - base_units;
                *eol_len = len;
                *eol0 = buf->data[start];
                *eol1 = len == 2 ? buf->data[start + 1] : 0;
                return 1;
            }
            seen++;
        }
        i++;
    }
    if (piece_trailing_split(store, piece) && seen == index) {
        *local_units = piece.units ? piece.units - 1 : 0;
        *eol_len = 1;
        *eol0 = '\r';
        *eol1 = 0;
        return 1;
    }
    return 0;
}

U32 buf_alloc(Store* store, TextDocId doc, const U8* data, U64 bytes, Version version) {
    if (store->buf_count == store->buf_cap) {
        U32 cap = store->buf_cap ? store->buf_cap * 2 : 32;
        TextBuf* next = (TextBuf*)arena_alloc(store->arena, sizeof(TextBuf) * cap, 16);
        if (store->bufs) memcpy(next, store->bufs, sizeof(TextBuf) * store->buf_count);
        store->bufs = next;
        store->buf_cap = cap;
    }
    U32 id = store->buf_count++;
    TextBuf* buf = &store->bufs[id];
    memset(buf, 0, sizeof(TextBuf));
    buf->data = (U8*)arena_alloc(store->arena, bytes ? bytes : 1, 1);
    if (bytes) memcpy(buf->data, data, bytes);
    buf->bytes = bytes;
    buf->refs = 0;
    buf->version = version;
    buf->doc = doc;
    fill_line_starts(store, buf);
    buf->indexed = 1;
    return id;
}

U32 buf_alloc_empty(Store* store, TextDocId doc, U64 bytes, Version version) {
    if (store->buf_count == store->buf_cap) {
        U32 cap = store->buf_cap ? store->buf_cap * 2 : 32;
        TextBuf* next = (TextBuf*)arena_alloc(store->arena, sizeof(TextBuf) * cap, 16);
        if (store->bufs) memcpy(next, store->bufs, sizeof(TextBuf) * store->buf_count);
        store->bufs = next;
        store->buf_cap = cap;
    }
    U32 id = store->buf_count++;
    TextBuf* buf = &store->bufs[id];
    memset(buf, 0, sizeof(TextBuf));
    buf->data = (U8*)arena_alloc(store->arena, bytes ? bytes : 1, 1);
    if (bytes) memset(buf->data, 0, bytes);
    buf->bytes = bytes;
    buf->refs = 1;
    buf->version = version;
    buf->doc = doc;
    buf->indexed = 0;
    return id;
}

void buf_index(Store* store, U32 id) {
    if (id >= store->buf_count) return;
    TextBuf* buf = &store->bufs[id];
    if (buf->indexed) return;
    fill_line_starts(store, buf);
    buf->indexed = 1;
}

void buf_retain(Store* store, U32 id) {
    if (id < store->buf_count) store->bufs[id].refs++;
}

void buf_release(Store* store, U32 id) {
    if (id < store->buf_count && store->bufs[id].refs > 0) store->bufs[id].refs--;
}

const U8* buf_bytes(Store* store, U32 id, U64* bytes) {
    if (id >= store->buf_count) {
        *bytes = 0;
        return nullptr;
    }
    *bytes = store->bufs[id].bytes;
    return store->bufs[id].data;
}

SumPiece make_buf_piece(Store* store, U32 buf, U32 start, U32 end) {
    SumPiece p{};
    p.buf = buf;
    p.start = start;
    p.end = end;
    p.units = (U32)(buf_units_at_byte(store, buf, end) - buf_units_at_byte(store, buf, start));
    return p;
}

SumPiece make_embed_piece(const U8* text, U32 bytes) {
    SumPiece p{};
    if (bytes > 9) bytes = 9;
    p.embed_len = (U8)bytes;
    if (bytes) memcpy(p.embed, text, bytes);
    p.buf = 0xFFFFFFFFu;
    p.end = bytes;
    p.units = (U32)utf16_units(p.embed, bytes);
    return p;
}

const U8* sum_piece_text(Store* store, const SumPiece& piece, U64* bytes) {
    if (piece.embed_len) {
        *bytes = piece.embed_len;
        return piece.embed;
    }
    TextBuf* buf = &store->bufs[piece.buf];
    *bytes = piece.end >= piece.start ? piece.end - piece.start : 0;
    return buf->data + piece.start;
}

SumPiece slice_sum_piece(Store* store, SumPiece piece, U32 start, U32 end) {
    if (piece.embed_len) return make_embed_piece(piece.embed + start, end - start);
    return make_buf_piece(store, piece.buf, piece.start + start, piece.start + end);
}

static SumPiece piece_from_bytes(Store* store, TextDocId doc, Version version, const U8* text, U32 bytes) {
    if (bytes > 0 && bytes <= kSumEmbedMax) return make_embed_piece(text, bytes);
    U32 buf = buf_alloc(store, doc, text, bytes, version);
    return make_buf_piece(store, buf, 0, bytes);
}

SumPiece piece_prefix_units(Store* store, TextDocId doc, Version version, SumPiece piece, U64 units) {
    U64 src_n = 0;
    const U8* src = sum_piece_text(store, piece, &src_n);
    U32 byte = (U32)utf16_to_byte(src, src_n, units);
    if (utf16_units(src, byte) == units) return slice_sum_piece(store, piece, 0, byte);
    U8* text = (U8*)arena_alloc(temp_arena(store), src_n + 4, 1);
    U64 n = utf16_encode_wtf8(src, src_n, 0, units, text, src_n + 4);
    return piece_from_bytes(store, doc, version, text, (U32)n);
}

SumPiece piece_suffix_units(Store* store, TextDocId doc, Version version, SumPiece piece, U64 units) {
    U64 src_n = 0;
    const U8* src = sum_piece_text(store, piece, &src_n);
    U32 byte = (U32)utf16_to_byte(src, src_n, units);
    if (utf16_units(src, byte) == units) return slice_sum_piece(store, piece, byte, (U32)src_n);
    U8* text = (U8*)arena_alloc(temp_arena(store), src_n + 4, 1);
    U64 n = utf16_encode_wtf8(src, src_n, units, piece.units, text, src_n + 4);
    return piece_from_bytes(store, doc, version, text, (U32)n);
}

U32 merge_embed_pieces(Store* store, TextDocId doc, Version version, const SumPiece* pieces, U32 count, SumPiece* out) {
    U32 n = 0;
    U32 i = 0;
    while (i < count) {
        if (!pieces[i].embed_len) {
            out[n++] = pieces[i++];
            continue;
        }
        U32 run = 0;
        U32 bytes = 0;
        while (i + run < count && pieces[i + run].embed_len) {
            bytes += pieces[i + run].embed_len;
            run++;
        }
        if (run == 1) {
            out[n++] = pieces[i];
        } else if (bytes <= kSumEmbedMax) {
            U8 text[9];
            U32 used = 0;
            for (U32 k = 0; k < run; k++) {
                memcpy(text + used, pieces[i + k].embed, pieces[i + k].embed_len);
                used += pieces[i + k].embed_len;
            }
            out[n++] = make_embed_piece(text, used);
        } else {
            U8* text = (U8*)arena_alloc(temp_arena(store), bytes, 1);
            U32 used = 0;
            for (U32 k = 0; k < run; k++) {
                memcpy(text + used, pieces[i + k].embed, pieces[i + k].embed_len);
                used += pieces[i + k].embed_len;
            }
            U32 buf = buf_alloc(store, doc, text, bytes, version);
            out[n++] = make_buf_piece(store, buf, 0, bytes);
        }
        i += run;
    }
    return n;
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
    return root;
}

static void free_root(Store* store, Root* root) {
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

void clear_roots(Store* store, Doc* doc) {
    Root* r = doc_head(doc);
    while (r) {
        Root* next = r->next == &doc->sentinel ? nullptr : r->next;
        free_root(store, r);
        r = next;
    }
    doc_init_roots(doc);
}

bool doc_current_is_last(Doc* doc) {
    if (!doc || doc->ver_count == 0) return false;
    U32 live = 0;
    for (Root* r = doc_head(doc); r; r = r->next == &doc->sentinel ? nullptr : r->next) {
        if (r->ver.live) live++;
    }
    DocVer* cur = current(doc);
    return live == 1 && cur && cur->live;
}

U32 page_cap_for(U64 bytes) {
    if (bytes == 0) return 0;
    const U32 caps[] = {128, 256, 512, 1024, 2048, 4096};
    for (U32 i = 0; i < 6; i++) {
        if (bytes <= caps[i]) return caps[i];
    }
    return 4096;
}

PageId alloc_page(Store* store, TextDocId doc, Version version, const U8* text, U64 bytes) {
    if (store->page_count == store->page_cap) {
        U32 cap = store->page_cap ? store->page_cap * 2 : 16;
        PageSlot* next = (PageSlot*)arena_alloc(store->arena, sizeof(PageSlot) * cap, 8);
        if (store->pages) memcpy(next, store->pages, sizeof(PageSlot) * store->page_count);
        store->pages = next;
        store->page_cap = cap;
    }
    PageId id{store->page_count++};
    PageSlot* page = &store->pages[id.v];
    page->version = version;
    page->cap = page_cap_for(bytes);
    page->bytes = bytes;
    page->buf = buf_alloc(store, doc, text, bytes, version);
    page->refs = 0;
    page->live = 1;
    return id;
}

void retain_page(Store* store, PageId id) {
    if (id.v >= store->page_count) return;
    store->pages[id.v].refs++;
    buf_retain(store, store->pages[id.v].buf);
}

void release_page(Store* store, PageId id) {
    if (id.v >= store->page_count) return;
    PageSlot* page = &store->pages[id.v];
    if (page->refs > 0) page->refs--;
    buf_release(store, page->buf);
    if (page->refs == 0) page->live = 0;
}

const U8* page_bytes(Store* store, DocVer* ver, U64* bytes) {
    if (!ver || ver->form != DocForm::Page || ver->page.v >= store->page_count) {
        *bytes = 0;
        return nullptr;
    }
    return buf_bytes(store, store->pages[ver->page.v].buf, bytes);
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

static void retain_tree_walk(Store* store, NodeId root) {
    if (root.v >= store->node_count) return;
    U8* n = sum_node_bytes(store, root);
    if (n[0] == 1) {
        retain_leaf_bufs(store, root);
        return;
    }
    if (n[0] != 2) return;
    for (U32 i = 0; i < n[1]; i++) retain_tree_walk(store, NodeId{internal_child_id(store, root, i)});
}

void retain_tree_bufs(Store* store, NodeId root) { retain_tree_walk(store, root); }

#ifdef TEXTDOC_DEBUG_SLOW
void debug_slow_check(ArcState* state, TextDocId id, const char* when) {
    char err[160];
    err[0] = 0;
    U8 text_ok = store_check_invariants(state, id, err, 160);
    U8 tree_ok = store_check_tree_invariants(state, id, err, 160);
    if (!text_ok || !tree_ok) {
        fprintf(stderr, "debug_slow %s: %s\n", when, err);
        __builtin_trap();
    }
}
#endif

}
