#include "piecetable3/document.hpp"
#include "text_document_system_store.hpp"
#include "line_node_store.hpp"
#include "text_rope_store.hpp"
#include "line_node.hpp"
#include "segment_pool.hpp"
#include "segment_record.hpp"
#include "text_node_hdl_pool.hpp"
#include "text_rec.hpp"
#include "text_doc.hpp"
#include "text_doc_store.hpp"
#include "text_rec_store.hpp"

#include "ecs/arena.hpp"
#include "pe/mem.hpp"

#include <stdio.h>

#ifdef PIECETABLE3_COVERAGE
extern "C" int __llvm_profile_write_file(void);
#endif

namespace piecetable3 {

static TextDocRoot* current_root(ArcState* state, TextDocId id) {
    U32 slot = text_doc_slot(state, id);
    if (slot == text_doc_none_index()) return nullptr;
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    return text_doc_root_ptr(&state->text.root_table, docs[slot].root);
}

static bool scratch_reserve(ArcState* state, U64 need) {
    if (need <= state->text.scratch.cap) return true;
    U64 cap = state->text.scratch.cap;
    while (cap < need) cap += 4096u;
    if (pe::ecs_arena_resize(&state->text.scratch, cap) != pe::Status::Ok) return false;
    return true;
}

static U8 eol_of(const U8* text, U64 n, U64* i) {
    if (*i >= n) return LineEolNone;
    if (text[*i] == (U8)'\n') {
        *i += 1u;
        return LineEolLf;
    }
    if (text[*i] == (U8)'\r') {
        if (*i + 1u < n && text[*i + 1u] == (U8)'\n') {
            *i += 2u;
            return LineEolCrLf;
        }
        *i += 1u;
        return LineEolCr;
    }
    return LineEolNone;
}

static bool utf8_next(const U8* s, U32 n, U32 i, U32* bytes, U32* units, U32* cp) {
    if (s == nullptr || bytes == nullptr || units == nullptr || cp == nullptr || i >= n) return false;
    U8 c = s[i];
    *bytes = 1;
    *units = 1;
    *cp = c;
    if (c < 0x80u) return true;
    U32 need = 0;
    U32 value = 0;
    if ((c & 0xE0u) == 0xC0u) {
        need = 1;
        value = c & 0x1Fu;
    } else if ((c & 0xF0u) == 0xE0u) {
        need = 2;
        value = c & 0x0Fu;
    } else if ((c & 0xF8u) == 0xF0u) {
        need = 3;
        value = c & 0x07u;
    } else {
        return true;
    }
    if (i + need >= n) return true;
    bool bad = false;
    for (U32 k = 1; k <= need; k++) {
        U8 cc = s[i + k];
        if ((cc & 0xC0u) != 0x80u) {
            bad = true;
            break;
        }
        value = (value << 6) | (cc & 0x3Fu);
    }
    if (c == 0xEDu && need == 2 && s[i + 1] >= 0xA0u && s[i + 1] <= 0xBFu && (s[i + 2] & 0xC0u) == 0x80u) {
        *bytes = 3;
        *units = 1;
        *cp = 0xD800u + (((s[i + 1] & 0x3Fu) - 0x20u) << 6) + (s[i + 2] & 0x3Fu);
        return true;
    }
    if (bad || (need == 1 && value < 0x80u) || (need == 2 && value < 0x800u) || (need == 3 && value < 0x10000u) || value > 0x10FFFFu) return true;
    *bytes = need + 1u;
    *units = value >= 0x10000u ? 2u : 1u;
    *cp = value;
    return true;
}

static U32 write_utf8_bytes(U8* out, U32 cap, U32 o, const U8* src, U32 n) {
    if (out != nullptr) {
        for (U32 i = 0; i < n; i++) {
            if (o + i < cap) out[o + i] = src[i];
        }
    }
    return o + n;
}

static U32 write_wtf8_unit(U32 unit, U8* out, U32 cap, U32 o) {
    U8 buf[3];
    buf[0] = 0xEDu;
    buf[1] = (U8)(0x80u | ((unit >> 6) & 0x3Fu));
    buf[2] = (U8)(0x80u | (unit & 0x3Fu));
    return write_utf8_bytes(out, cap, o, buf, 3);
}

static U32 encode_utf16_units(const U8* s, U32 n, U32 start_u, U32 end_u, U8* out, U32 cap) {
    if (s == nullptr || start_u >= end_u) return 0;
    U32 i = 0;
    U32 seen = 0;
    U32 o = 0;
    while (i < n && seen < end_u) {
        U32 bytes = 0;
        U32 units = 0;
        U32 cp = 0;
        if (!utf8_next(s, n, i, &bytes, &units, &cp)) break;
        U32 u0 = seen;
        U32 u1 = seen + units;
        if (u1 > start_u && u0 < end_u) {
            if (units == 2u) {
                bool hi = u0 >= start_u && u0 < end_u;
                bool lo = (u0 + 1u) >= start_u && (u0 + 1u) < end_u;
                if (hi && lo) {
                    o = write_utf8_bytes(out, cap, o, s + i, bytes);
                } else if (hi) {
                    o = write_wtf8_unit(0xD800u + ((cp - 0x10000u) >> 10), out, cap, o);
                } else if (lo) {
                    o = write_wtf8_unit(0xDC00u + ((cp - 0x10000u) & 0x3FFu), out, cap, o);
                }
            } else {
                o = write_utf8_bytes(out, cap, o, s + i, bytes);
            }
        }
        seen = u1;
        i += bytes;
    }
    return o;
}

static U32 utf8_need(U8 c) {
    if (c < 0x80u) return 1;
    if ((c & 0xE0u) == 0xC0u) return 2;
    if ((c & 0xF0u) == 0xE0u) return 3;
    if ((c & 0xF8u) == 0xF0u) return 4;
    return 1;
}

static U32 slice_take(const U8* text, U32 start, U32 len) {
    U32 max = len < kLineSliceBytes ? len : kLineSliceBytes;
    U32 off = 0;
    while (off < len) {
        U32 need = utf8_need(text[start + off]);
        if (need > 1u) {
            if (off + need > len) need = 1;
            else {
                for (U32 k = 1; k < need; k++) {
                    if ((text[start + off + k] & 0xC0u) != 0x80u) {
                        need = 1;
                        break;
                    }
                }
            }
        }
        if (off + need > max) break;
        off += need;
    }
    if (off == 0) return len == 0 ? 0 : 1;
    return off;
}

static LineLink make_line_at(ArcState* state, TextRecId rec, const U8* text, U32 rec_off, U32 len, U8 eol) {
    if (len == 0) return line_link_empty(eol);
    SliceLink slices[kLineRopeMaxSlices];
    U32 n = 0;
    U32 off = 0;
    while (off < len && n < kLineRopeMaxSlices) {
        U32 take = slice_take(text, off, len - off);
        slices[n].rec = rec;
        slices[n].off = rec_off + off;
        slices[n].size = take;
        slices[n].code_point_size = text_utf16_units(text + off, take);
        slices[n].pad = 0;
        n += 1u;
        off += take;
    }
    if (off < len) return line_link_none();
    LineRopeId rope = line_rope_build(&state->text, slices, n);
    if (rope.v == 0) return line_link_none();
    U32 units = text_utf16_units(text, len) + line_eol_units(eol);
    return line_link_make(eol, rope, len, units);
}

static LineLink make_line(ArcState* state, TextRecId rec, const U8* text, U32 start, U32 len, U8 eol) {
    return make_line_at(state, rec, text + start, start, len, eol);
}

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

U32 text_system_max_lines(ArcState* state) {
    text_system_debug_check(state, "before");
    U32 n = state == nullptr ? 0 : 16384;
    text_system_debug_check(state, "after");
    return n;
}

static LineVecId root_vec(TextDocRoot* root) {
    LineVecId id{};
    if (root != nullptr) id.v = root->tree;
    return id;
}

static bool rec_same(TextRecId a, TextRecId b) {
    return a.v == b.v && a.gen == b.gen;
}

static bool rec_seen(const TextRecId* ids, U32 n, TextRecId rec) {
    for (U32 i = 0; i < n; i++) {
        if (rec_same(ids[i], rec)) return true;
    }
    return false;
}

static bool push_root_rec(ArcState* state, TextRecId rec, U32* n) {
    if (text_rec_is_none(rec) || text_rec_refcount(state, rec) == 0) return true;
    U64 need = ((U64)*n + 1u) * sizeof(TextRecId);
    if (!scratch_reserve(state, need)) return false;
    TextRecId* ids = (TextRecId*)state->text.scratch.ptr;
    if (rec_seen(ids, *n, rec)) return true;
    ids[*n] = rec;
    *n += 1u;
    return true;
}

static bool collect_rope_recs(ArcState* state, LineRopeId rope, U32* n) {
    if (rope.v == 0) return true;
    U32 stack_id[kLineTreeMaxDepth];
    U32 stack_i[kLineTreeMaxDepth];
    U32 sp = 0;
    stack_id[sp] = rope.v;
    stack_i[sp] = 0;
    sp += 1u;
    while (sp > 0) {
        U32 cur = stack_id[sp - 1u];
        U8* body = segment_record_body(&state->text, cur);
        if (body == nullptr) return false;
        SegmentRecord kind = segment_record_kind(body);
        if (kind >= SegmentRecordSealedLine && kind <= SegmentRecordLineRopeLeaf3) {
            U32 count = segment_node_count(body);
            const SliceLink* links = segment_line_rope_leaf_links_c(body);
            for (U32 i = 0; i < count; i++) {
                if (!push_root_rec(state, links[i].rec, n)) return false;
            }
            sp -= 1u;
            continue;
        }
        if (kind != SegmentRecordLineRopeInner2 && kind != SegmentRecordLineRopeInner3) return false;
        U32 count = segment_node_count(body);
        const U32* kids = segment_line_rope_inner_kids_c(body);
        if (stack_i[sp - 1u] >= count) {
            sp -= 1u;
            continue;
        }
        U32 child = kids[stack_i[sp - 1u]];
        stack_i[sp - 1u] += 1u;
        if (sp >= kLineTreeMaxDepth) return false;
        stack_id[sp] = child;
        stack_i[sp] = 0;
        sp += 1u;
    }
    return true;
}

static bool collect_root_recs(ArcState* state, TextDocRoot* root, U32* n) {
    *n = 0;
    if (root == nullptr) return true;
    if (root->rec != 0) {
        TextRecId rec{};
        rec.v = root->rec;
        rec.gen = root->rec_gen;
        if (!push_root_rec(state, rec, n)) return false;
    }
    if (root->tree == 0) return true;
    U32 lines = line_vec_lines(&state->text, root_vec(root));
    for (U32 i = 0; i < lines; i++) {
        LineLink link{};
        if (!line_vec_line_at(&state->text, root_vec(root), i, &link, nullptr)) return false;
        if (!collect_rope_recs(state, line_link_rope(link), n)) return false;
    }
    return true;
}

static bool hold_root_recs(ArcState* state, TextDocRoot* root, TextRecId fresh) {
    U32 n = 0;
    if (!collect_root_recs(state, root, &n)) return false;
    TextRecId* ids = (TextRecId*)state->text.scratch.ptr;
    for (U32 i = 0; i < n; i++) {
        if (rec_same(ids[i], fresh)) continue;
        if (!text_rec_retain(state, ids[i])) return false;
    }
    return true;
}

static bool drop_root_recs(ArcState* state, TextDocRoot* root) {
    U32 n = 0;
    if (!collect_root_recs(state, root, &n)) return false;
    TextRecId held[64];
    U32 held_n = n < 64u ? n : 64u;
    TextRecId* ids = (TextRecId*)state->text.scratch.ptr;
    if (n > 64u) {
        for (U32 i = 0; i < n; i++) {
            if (!text_rec_free(state, ids[i])) return false;
        }
        return true;
    }
    for (U32 i = 0; i < held_n; i++) held[i] = ids[i];
    for (U32 i = 0; i < held_n; i++) {
        if (!text_rec_free(state, held[i])) return false;
    }
    return true;
}

static bool drop_doc_recs(ArcState* state, TextDocId id) {
    U32 slot = text_doc_slot(state, id);
    if (slot == text_doc_none_index()) return false;
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 walk = docs[slot].root;
    U32 versions = docs[slot].versions;
    for (U32 i = 0; i < versions; i++) {
        TextDocRoot* root = text_doc_root_ptr(&state->text.root_table, walk);
        if (root == nullptr) return false;
        if (!drop_root_recs(state, root)) return false;
        walk = root->prev;
    }
    return true;
}

static bool line_matches(ArcState* state, LineLink link, const U8* text, U32 start, U32 len, U8 eol) {
    if (line_link_eol(link) != eol) return false;
    if (line_link_size(link) != len) return false;
    if (len == 0) return line_link_rope(link).v == 0;
    U32 off = 0;
    while (off < len) {
        U8 buf[64];
        U32 take = len - off;
        if (take > 64u) take = 64u;
        U32 got = line_rope_read(&state->text, line_link_rope(link), off, buf, take);
        if (got != take) return false;
        for (U32 i = 0; i < take; i++) {
            if (buf[i] != text[start + off + i]) return false;
        }
        off += take;
    }
    return true;
}

static bool fill_links(ArcState* state, TextRecId rec, const U8* text, U64 bytes, LineLink* links, U32 cap, U32* lines_out, U32* units_out, TextDocRoot* old) {
    U32 lines = 0;
    U64 i = 0;
    U32 units = 0;
    if (bytes == 0) {
        if (cap < 1u) return false;
        links[0] = line_link_empty(LineEolNone);
        *lines_out = 1;
        *units_out = 0;
        return true;
    }
    while (i < bytes || (lines == 0 && bytes == 0)) {
        if (lines >= cap) return false;
        U64 start = i;
        while (i < bytes && text[i] != (U8)'\n' && text[i] != (U8)'\r') i += 1u;
        U32 len = (U32)(i - start);
        U8 eol = eol_of(text, bytes, &i);
        bool reused = false;
        if (old != nullptr && old->tree != 0 && lines < old->lines) {
            LineLink prev{};
            if (line_vec_line_at(&state->text, root_vec(old), lines, &prev, nullptr) && line_matches(state, prev, text, (U32)start, len, eol)) {
                links[lines] = prev;
                reused = true;
            }
        }
        if (!reused) {
            links[lines] = make_line(state, rec, text, (U32)start, len, eol);
            if (line_link_is_none(links[lines]) && !(len == 0 && eol == LineEolNone)) return false;
        }
        units += links[lines].code_point_size;
        lines += 1u;
        if (i >= bytes && eol == LineEolNone) break;
        if (i >= bytes) {
            if (lines >= cap) return false;
            links[lines] = line_link_empty(LineEolNone);
            lines += 1u;
            break;
        }
    }
    if (lines == 0) {
        links[0] = line_link_empty(LineEolNone);
        lines = 1;
    }
    *lines_out = lines;
    *units_out = units;
    return true;
}

static void set_empty_root(TextDocRoot* root) {
    root->tree = 0;
    root->tree_gen = 0;
    root->code_point_size = 0;
    root->lines = 1;
    root->size = 0;
    root->rec = 0;
    root->rec_gen = 0;
}

static bool set_tree_root(ArcState* state, TextDocRoot* root, TextRecId rec, LineVecId tree, U32 units, U32 lines, U64 bytes) {
    if (tree.v == 0) return false;
    TextNodeHdl hdl = segment_record_hdl(&state->text, tree.v);
    root->tree = hdl.v;
    root->tree_gen = hdl.gen;
    root->code_point_size = units;
    root->lines = lines;
    root->size = (U32)bytes;
    root->rec = rec.v;
    root->rec_gen = rec.gen;
    return true;
}

struct RecScan {
    ArcState* state;
    TextRecId rec;
    U64 bytes;
    U64 base;
    U8 buf[4096];
    U32 n;
    U32 i;
};

static U64 scan_pos(const RecScan* scan) {
    return scan->base - scan->n + scan->i;
}

static bool scan_fill(RecScan* scan) {
    if (scan->i < scan->n) return true;
    if (scan->base >= scan->bytes) return false;
    U64 left = scan->bytes - scan->base;
    U32 take = left > sizeof(scan->buf) ? (U32)sizeof(scan->buf) : (U32)left;
    if (text_rec_read(scan->state, scan->rec, scan->base, scan->buf, take) != take) return false;
    scan->base += take;
    scan->n = take;
    scan->i = 0;
    return true;
}

static bool scan_peek(RecScan* scan, U8* out) {
    if (!scan_fill(scan)) return false;
    *out = scan->buf[scan->i];
    return true;
}

static bool scan_get(RecScan* scan, U8* out) {
    if (!scan_peek(scan, out)) return false;
    scan->i += 1u;
    return true;
}

static bool flush_leaf(ArcState* state, LineVecBulk* bulk, const LineLink* links, U32 count, bool only_leaf) {
    LineVecId leaf = only_leaf ? line_vec_leaf_from_links(&state->text, links, count) : line_vec_leaf_create(&state->text, 16, links, count);
    if (leaf.v == 0) return false;
    return line_vec_bulk_push(&state->text, bulk, leaf);
}

static bool build_open_tree(ArcState* state, TextDocRoot* root, TextRecId rec, U64 bytes) {
    RecScan scan{};
    scan.state = state;
    scan.rec = rec;
    scan.bytes = bytes;
    LineVecBulk bulk{};
    line_vec_bulk_init(&bulk);
    LineLink batch[16];
    U32 batch_n = 0;
    U32 lines = 0;
    U32 units = 0;
    U8 line_buf[kLineRopeMaxSlices * kLineSliceBytes];
    while (scan_pos(&scan) < bytes || lines == 0) {
        U64 start = scan_pos(&scan);
        U8 c = 0;
        while (scan_peek(&scan, &c) && c != (U8)'\n' && c != (U8)'\r') {
            scan_get(&scan, &c);
        }
        U64 end = scan_pos(&scan);
        if (end - start > sizeof(line_buf) || end > 0xffffffffull) {
            line_vec_bulk_drop(&state->text, &bulk);
            return false;
        }
        U32 len = (U32)(end - start);
        if (len != 0 && text_rec_read(state, rec, start, line_buf, len) != len) {
            line_vec_bulk_drop(&state->text, &bulk);
            return false;
        }
        U8 eol = LineEolNone;
        if (scan_peek(&scan, &c)) {
            if (c == (U8)'\n') {
                scan_get(&scan, &c);
                eol = LineEolLf;
            } else if (c == (U8)'\r') {
                scan_get(&scan, &c);
                eol = LineEolCr;
                if (scan_peek(&scan, &c) && c == (U8)'\n') {
                    scan_get(&scan, &c);
                    eol = LineEolCrLf;
                }
            }
        }
        if (lines >= kLineVecMaxLines || batch_n >= 16u) {
            line_vec_bulk_drop(&state->text, &bulk);
            return false;
        }
        batch[batch_n] = make_line_at(state, rec, line_buf, (U32)start, len, eol);
        if (line_link_is_none(batch[batch_n]) && !(len == 0 && eol == LineEolNone)) {
            line_vec_bulk_drop(&state->text, &bulk);
            return false;
        }
        units += batch[batch_n].code_point_size;
        batch_n += 1u;
        lines += 1u;
        if (batch_n == 16u) {
            bool only_leaf = scan_pos(&scan) >= bytes && eol == LineEolNone;
            if (!flush_leaf(state, &bulk, batch, batch_n, only_leaf && bulk.count == 0)) {
                line_vec_bulk_drop(&state->text, &bulk);
                return false;
            }
            batch_n = 0;
        }
        if (scan_pos(&scan) >= bytes && eol == LineEolNone) break;
        if (scan_pos(&scan) >= bytes) {
            if (lines >= kLineVecMaxLines || batch_n >= 16u) {
                line_vec_bulk_drop(&state->text, &bulk);
                return false;
            }
            batch[batch_n] = line_link_empty(LineEolNone);
            units += batch[batch_n].code_point_size;
            batch_n += 1u;
            lines += 1u;
            if (batch_n == 16u) {
                if (!flush_leaf(state, &bulk, batch, batch_n, bulk.count == 0)) {
                    line_vec_bulk_drop(&state->text, &bulk);
                    return false;
                }
                batch_n = 0;
            }
            break;
        }
    }
    if (lines == 0) {
        batch[0] = line_link_empty(LineEolNone);
        batch_n = 1;
        lines = 1;
    }
    if (batch_n != 0) {
        if (!flush_leaf(state, &bulk, batch, batch_n, bulk.count == 0)) {
            line_vec_bulk_drop(&state->text, &bulk);
            return false;
        }
    }
    LineVecId tree = line_vec_bulk_root(&state->text, &bulk);
    if (tree.v == 0) {
        line_vec_bulk_drop(&state->text, &bulk);
        return false;
    }
    return set_tree_root(state, root, rec, tree, units, lines, bytes);
}

static bool build_tree(ArcState* state, TextDocRoot* root, TextDocRoot* old, const U8* text, U64 bytes, U32 version) {
    (void)version;
    if (count_lines(text, bytes) > text_system_max_lines(state)) return false;
    if (bytes == 0) {
        set_empty_root(root);
        return true;
    }
    TextRecId rec = text_rec_alloc(state, bytes);
    if (text_rec_is_none(rec)) return false;
    if (text_rec_write(state, rec, 0, text, bytes) != bytes) {
        text_rec_free(state, rec);
        return false;
    }
    if (old == nullptr) {
        if (!build_open_tree(state, root, rec, bytes)) {
            text_rec_free(state, rec);
            return false;
        }
        return true;
    }
    U32 cap = count_lines(text, bytes);
    if (!scratch_reserve(state, (U64)cap * sizeof(LineLink) + 16u)) {
        text_rec_free(state, rec);
        return false;
    }
    LineLink* links = (LineLink*)state->text.scratch.ptr;
    U32 lines = 0;
    U32 units = 0;
    if (!fill_links(state, rec, text, bytes, links, cap, &lines, &units, old)) {
        text_rec_free(state, rec);
        return false;
    }
    LineVecId tree = line_vec_build(&state->text, links, lines);
    if (!set_tree_root(state, root, rec, tree, units, lines, bytes)) {
        text_rec_free(state, rec);
        return false;
    }
    return true;
}

static U64 append_bytes(U8* out, U64 cap, U64* n, const U8* src, U64 len) {
    for (U64 i = 0; i < len; i++) {
        if (*n < cap && out != nullptr) out[*n] = src[i];
        *n += 1u;
    }
    return len;
}

static void append_eol(U8* out, U64 cap, U64* n, U8 eol) {
    if (eol == LineEolLf) append_bytes(out, cap, n, (const U8*)"\n", 1);
    else if (eol == LineEolCr) append_bytes(out, cap, n, (const U8*)"\r", 1);
    else if (eol == LineEolCrLf) append_bytes(out, cap, n, (const U8*)"\r\n", 2);
}

static void emit_line(ArcState* state, LineLink link, U8* out, U64 cap, U64* n, bool with_eol) {
    LineRopeId rope = line_link_rope(link);
    U32 size = line_link_size(link);
    U32 off = 0;
    while (off < size) {
        U8 buf[64];
        U32 take = size - off;
        if (take > 64u) take = 64u;
        U32 got = rope.v == 0 ? 0 : line_rope_read(&state->text, rope, off, buf, take);
        append_bytes(out, cap, n, buf, got);
        if (got == 0) break;
        off += got;
    }
    if (with_eol) append_eol(out, cap, n, line_link_eol(link));
}

static U64 emit_tree(ArcState* state, TextDocRoot* root, U8* out, U64 cap) {
    U64 n = 0;
    if (root == nullptr) return 0;
    if (root->tree == 0) return 0;
    for (U32 i = 0; i < root->lines; i++) {
        LineLink link{};
        if (!line_vec_line_at(&state->text, root_vec(root), i, &link, nullptr)) break;
        emit_line(state, link, out, cap, &n, true);
    }
    return n;
}

static bool load_text(ArcState* state, TextDocRoot* root, U8** text, U64* bytes) {
    U64 need = root->size + 1u;
    if (!scratch_reserve(state, need + 8u)) return false;
    *text = state->text.scratch.ptr;
    *bytes = emit_tree(state, root, *text, need);
    return true;
}

static I64 clamp_i64(I64 v, I64 lo, I64 hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static bool line_at_or_empty(ArcState* state, TextDocRoot* root, U32 line, LineLink* out, U32* start_units) {
    if (root == nullptr || root->tree == 0) {
        *out = line_link_empty(LineEolNone);
        if (start_units != nullptr) *start_units = 0;
        return line == 0;
    }
    return line_vec_line_at(&state->text, root_vec(root), line, out, start_units);
}

static U32 read_line_bytes(ArcState* state, LineLink link, U8* out, U32 cap) {
    U32 size = line_link_size(link);
    if (size == 0 || out == nullptr) return 0;
    if (size > cap) size = cap;
    return line_rope_read(&state->text, line_link_rope(link), 0, out, size);
}

static LineLink line_with_eol(LineLink link, U8 eol) {
    U32 content = link.code_point_size - line_eol_units(line_link_eol(link));
    return line_link_make(eol, line_link_rope(link), line_link_size(link), content + line_eol_units(eol));
}

static void shift_right(U8* buf, U64 n, U32 by) {
    U64 i = n;
    while (i > 0) {
        i -= 1u;
        buf[i + by] = buf[i];
    }
}

static bool byte_at_units(ArcState* state, TextDocRoot* root, U32 units, U8* scratch, U32 scratch_cap, U8* out) {
    if (root->tree == 0 || units >= root->code_point_size) return false;
    U32 base = 0;
    U32 line = line_vec_line_of_units(&state->text, root_vec(root), units, &base);
    LineLink link{};
    if (!line_vec_line_at(&state->text, root_vec(root), line, &link, nullptr)) return false;
    U32 col = units - base;
    U8 eol = line_link_eol(link);
    U32 content_u = link.code_point_size - line_eol_units(eol);
    if (col < content_u) {
        U32 size = line_link_size(link);
        if (size > scratch_cap) return false;
        U32 got = read_line_bytes(state, link, scratch, size);
        U32 b = encode_utf16_units(scratch, got, col, col + 1u, scratch + got, scratch_cap - got);
        if (b == 0) return false;
        *out = scratch[got];
        return true;
    }
    if (eol == LineEolLf && col == content_u) {
        *out = (U8)'\n';
        return true;
    }
    return false;
}

static void err_set(char* err, U32 err_cap, const char* msg) {
    if (err == nullptr || err_cap == 0) return;
    U32 i = 0;
    while (msg[i] != 0 && i + 1u < err_cap) {
        err[i] = msg[i];
        i += 1u;
    }
    err[i] = 0;
}

static bool check_fail(char* err, U32 err_cap, const char* msg) {
    err_set(err, err_cap, msg);
    return false;
}

static bool check_root_version(ArcState* state, TextDocRoot* root, char* err, U32 err_cap) {
    if (root == nullptr) return check_fail(err, err_cap, "root");
    if (root->tree == 0) {
        if (root->size != 0 || root->code_point_size != 0 || root->tree_gen != 0 || root->lines != 1) return check_fail(err, err_cap, "empty root");
        if (root->rec != 0 || root->rec_gen != 0) return check_fail(err, err_cap, "empty rec");
        return true;
    }
    TextNodeHdl tree{};
    tree.v = root->tree;
    tree.gen = root->tree_gen;
    if (text_node_hdl_is_none(tree) || !text_node_hdl_live(state->text.hdls, tree)) return check_fail(err, err_cap, "tree handle");
    U8* raw = segment_record_body(&state->text, tree.v);
    if (raw == nullptr) return check_fail(err, err_cap, "tree body");
    SegmentRecord kind = segment_record_kind(raw);
    bool vec = (kind >= SegmentRecordLineVecLeaf2 && kind <= SegmentRecordLineVecLeaf16) || (kind >= SegmentRecordLineVecInner2 && kind <= SegmentRecordLineVecInner16);
    if (!vec) return check_fail(err, err_cap, "tree kind");
    if (!line_tree_check(&state->text, tree, err, err_cap)) return false;
    LineVecId id{};
    id.v = tree.v;
    if (root->lines != line_vec_lines(&state->text, id)) return check_fail(err, err_cap, "root lines");
    if (root->code_point_size != line_vec_code_point_size(&state->text, id)) return check_fail(err, err_cap, "root units");
    U32 content = line_vec_size(&state->text, id);
    U32 eol_bytes = 0;
    for (U32 i = 0; i < root->lines; i++) {
        LineLink link{};
        if (!line_vec_line_at(&state->text, id, i, &link, nullptr)) return check_fail(err, err_cap, "root line");
        U8 eol = line_link_eol(link);
        if (eol == LineEolLf || eol == LineEolCr) eol_bytes += 1u;
        if (eol == LineEolCrLf) eol_bytes += 2u;
    }
    if (root->size != content + eol_bytes) return check_fail(err, err_cap, "root bytes");
    if (root->rec != 0) {
        TextRecId rec{};
        rec.v = root->rec;
        rec.gen = root->rec_gen;
        if (text_rec_is_none(rec) || text_rec_refcount(state, rec) == 0) return check_fail(err, err_cap, "root rec");
    }
    return true;
}

bool text_system_check_invariants(ArcState* state, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (state == nullptr || state->text.ready == 0) return check_fail(err, err_cap, "null");
    if (!text_rec_check_invariants(state, err, err_cap)) return false;
    if (!text_doc_check_invariants(state, err, err_cap)) return false;
    if (!text_doc_table_check_invariants(state, err, err_cap)) return false;
    if (!text_doc_root_table_check_invariants(state, err, err_cap)) return false;
    if (!text_rope_table_check_invariants(state, err, err_cap)) return false;
    if (!text_rope_ver_table_check_invariants(state, err, err_cap)) return false;
    if (!segment_check(&state->text, err, err_cap)) return false;
    if (!text_node_hdl_pool_check(&state->text, err, err_cap)) return false;
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    for (U32 slot = 1; slot < state->text.doc_table.slots; slot++) {
        if (docs[slot].live == 0) continue;
        U32 cur = docs[slot].root;
        for (U32 i = 0; i < docs[slot].versions; i++) {
            TextDocRoot* root = text_doc_root_ptr(&state->text.root_table, cur);
            if (!check_root_version(state, root, err, err_cap)) return false;
            cur = root->prev;
        }
    }
    return true;
}

void text_system_debug_check(ArcState* state, const char* when) {
#ifdef TEXTDOC_DEBUG_SLOW
    if (state == nullptr || state->text.ready == 0) return;
    char err[80];
    err[0] = 0;
    if (!text_system_check_invariants(state, err, 80)) {
        fprintf(stderr, "TEXTDOC_DEBUG_SLOW %s: %s\n", when, err);
#ifdef PIECETABLE3_COVERAGE
        __llvm_profile_write_file();
#endif
        __builtin_trap();
    }
#else
    (void)state;
    (void)when;
#endif
}

static I64 offset_of(ArcState* state, TextDocRoot* root, TextPos pos) {
    if (root == nullptr) return 0;
    if (pos.line < 0) return 0;
    if (root->tree == 0) return 0;
    U32 lines = root->lines;
    if (lines == 0 || pos.line >= (I64)lines) return (I64)root->code_point_size;
    LineLink link{};
    U32 start = 0;
    if (!line_vec_line_at(&state->text, root_vec(root), (U32)pos.line, &link, &start)) return 0;
    U32 content = link.code_point_size - line_eol_units(line_link_eol(link));
    I64 ch = clamp_i64(pos.character, 0, content);
    return (I64)start + ch;
}

static TextDocId open_doc(ArcState* state, const U8* text, U64 bytes, U32 version) {
    TextDocId none = text_doc_none();
    if (state == nullptr || state->text.ready == 0) return none;
    if (text == nullptr && bytes != 0) return none;
    if (count_lines(text, bytes) > text_system_max_lines(state)) return none;
    TextDocId id = text_doc_alloc(state);
    if (text_doc_is_none(id)) return none;
    TextDocRoot* root = current_root(state, id);
    if (root == nullptr) {
        text_doc_free(state, id);
        return none;
    }
    root->reserved[0] = version;
    state->text.write_version = root->version;
    const U8* src = text == nullptr ? (const U8*)"" : text;
    if (!build_tree(state, root, nullptr, src, bytes, root->version)) {
        text_doc_free(state, id);
        return none;
    }
    TextRecId fresh{};
    fresh.v = root->rec;
    fresh.gen = root->rec_gen;
    if (!hold_root_recs(state, root, fresh)) {
        drop_root_recs(state, root);
        text_doc_free(state, id);
        return none;
    }
    return id;
}

TextDocId text_system_open(ArcState* state, const U8* text, U64 bytes, U32 version) {
    text_system_debug_check(state, "before");
    TextDocId id = open_doc(state, text, bytes, version);
    text_system_debug_check(state, "after");
    return id;
}

bool text_system_close(ArcState* state, TextDocId id) {
    text_system_debug_check(state, "before");
    bool ok = false;
    if (state != nullptr && text_doc_live(state, id) && drop_doc_recs(state, id)) ok = text_doc_free(state, id);
    text_system_debug_check(state, "after");
    return ok;
}

static bool change_full_doc(ArcState* state, TextDocId id, const U8* text, U64 bytes, U32 version) {
    if (state == nullptr || !text_doc_live(state, id)) return false;
    if (text == nullptr && bytes != 0) return false;
    if (count_lines(text, bytes) > text_system_max_lines(state)) return false;
    if (!text_doc_add_version(state, id)) return false;
    TextDocRoot* root = current_root(state, id);
    if (root == nullptr) return false;
    root->reserved[0] = version;
    const U8* src = text == nullptr ? (const U8*)"" : text;
    TextDocRoot* old = text_doc_root_ptr(&state->text.root_table, root->prev);
    state->text.write_version = root->version;
    if (!build_tree(state, root, old, src, bytes, root->version)) return false;
    TextRecId fresh{};
    fresh.v = root->rec;
    fresh.gen = root->rec_gen;
    return hold_root_recs(state, root, fresh);
}

bool text_system_change_full(ArcState* state, TextDocId id, const U8* text, U64 bytes, U32 version) {
    text_system_debug_check(state, "before");
    bool ok = change_full_doc(state, id, text, bytes, version);
    text_system_debug_check(state, "after");
    return ok;
}

static bool text_has_break(const U8* text, U64 n) {
    if (text == nullptr) return false;
    for (U64 i = 0; i < n; i++) {
        if (text[i] == (U8)'\n' || text[i] == (U8)'\r') return true;
    }
    return false;
}

static bool line_byte_of_units(ArcState* state, LineLink link, U32 units, U32* byte) {
    if (byte == nullptr) return false;
    U32 size = line_link_size(link);
    if (units == 0) {
        *byte = 0;
        return true;
    }
    if (size == 0) return false;
    if (!scratch_reserve(state, size)) return false;
    U8* buf = state->text.scratch.ptr;
    if (read_line_bytes(state, link, buf, size) != size) return false;
    U32 i = 0;
    U32 seen = 0;
    while (i < size && seen < units) {
        U32 take = 0;
        U32 step = 0;
        U32 cp = 0;
        if (!utf8_next(buf, size, i, &take, &step, &cp)) return false;
        if (seen + step > units) return false;
        seen += step;
        i += take;
    }
    if (seen != units) return false;
    *byte = i;
    return true;
}

static bool finish_tree_root(ArcState* state, TextDocId id, TextDocRoot* root, TextDocRoot* old, LineVecId tree, TextRecId rec) {
    if (tree.v == 0) return false;
    TextNodeHdl hdl = segment_record_hdl(&state->text, tree.v);
    root->tree = hdl.v;
    root->tree_gen = hdl.gen;
    root->lines = line_vec_lines(&state->text, tree);
    root->code_point_size = line_vec_code_point_size(&state->text, tree);
    U32 content_bytes = line_vec_size(&state->text, tree);
    U32 eol_bytes = 0;
    for (U32 li = 0; li < root->lines; li++) {
        LineLink link{};
        if (!line_vec_line_at(&state->text, tree, li, &link, nullptr)) return false;
        U8 eol = line_link_eol(link);
        if (eol == LineEolLf || eol == LineEolCr) eol_bytes += 1u;
        if (eol == LineEolCrLf) eol_bytes += 2u;
    }
    root->size = content_bytes + eol_bytes;
    if (!text_rec_is_none(rec)) {
        root->rec = rec.v;
        root->rec_gen = rec.gen;
    } else if (old != nullptr) {
        root->rec = old->rec;
        root->rec_gen = old->rec_gen;
    }
    if (!hold_root_recs(state, root, rec)) {
        if (!text_rec_is_none(rec)) text_rec_free(state, rec);
        return false;
    }
    char err[80];
    return text_system_tree_check(state, id, err, 80);
}

static bool change_same_line_doc(ArcState* state, TextDocId id, U32 line, LineLink start_link, U32 prefix_b, U32 end_b, const U8* text, U64 ins, U32 version) {
    if (!text_doc_add_version(state, id)) return false;
    TextDocRoot* root = current_root(state, id);
    if (root == nullptr) return false;
    root->reserved[0] = version;
    state->text.write_version = root->version;
    TextDocRoot* old = text_doc_root_ptr(&state->text.root_table, root->prev);
    LineRopeId rope = line_link_rope(start_link);
    U32 old_size = line_link_size(start_link);
    if (end_b > prefix_b) {
        if (rope.v == 0 || prefix_b > old_size || end_b > old_size) return false;
        if (prefix_b == 0 && end_b == old_size) rope = LineRopeId{};
        else {
            rope = line_rope_delete(&state->text, rope, prefix_b, end_b - prefix_b);
            if (rope.v == 0) return false;
        }
    }
    TextRecId rec = text_rec_none();
    if (ins != 0) {
        rec = text_rec_alloc(state, ins);
        if (text_rec_is_none(rec)) return false;
        if (text_rec_write(state, rec, 0, text, ins) != ins) {
            text_rec_free(state, rec);
            return false;
        }
        SliceLink slice{};
        slice.rec = rec;
        slice.off = 0;
        slice.size = (U32)ins;
        slice.code_point_size = text_utf16_units(text, (U32)ins);
        rope = line_rope_insert(&state->text, rope, prefix_b, slice);
        if (rope.v == 0) {
            text_rec_free(state, rec);
            return false;
        }
    }
    U8 eol = line_link_eol(start_link);
    U32 size = (rope.v == 0) ? 0 : line_rope_size(&state->text, rope);
    U32 units = ((rope.v == 0) ? 0 : line_rope_code_point_size(&state->text, rope)) + line_eol_units(eol);
    LineLink repl = size == 0 ? line_link_empty(eol) : line_link_make(eol, rope, size, units);
    LineVecId tree = line_vec_replace_span(&state->text, root_vec(old), line, line, &repl, 1);
    return finish_tree_root(state, id, root, old, tree, rec);
}

static bool change_range_doc(ArcState* state, TextDocId id, TextRange range, const U8* text, U64 bytes, U32 version) {
    if (state == nullptr || !text_doc_live(state, id)) return false;
    TextDocRoot* old = current_root(state, id);
    if (old == nullptr) return false;
    I64 start_u = offset_of(state, old, TextPos{range.start_line, range.start_char});
    I64 end_u = offset_of(state, old, TextPos{range.end_line, range.end_char});
    if (start_u > end_u) {
        I64 tmp = start_u;
        start_u = end_u;
        end_u = tmp;
    }
    U32 start_base = 0;
    U32 end_base = 0;
    U32 start_line = 0;
    U32 end_line = 0;
    if (old->tree != 0) {
        start_line = line_vec_line_of_units(&state->text, root_vec(old), (U32)start_u, &start_base);
        end_line = line_vec_line_of_units(&state->text, root_vec(old), (U32)end_u, &end_base);
    }
    LineLink start_link{};
    LineLink end_link{};
    if (!line_at_or_empty(state, old, start_line, &start_link, nullptr)) return false;
    if (!line_at_or_empty(state, old, end_line, &end_link, nullptr)) return false;
    U32 start_content_u = start_link.code_point_size - line_eol_units(line_link_eol(start_link));
    U32 end_content_u = end_link.code_point_size - line_eol_units(line_link_eol(end_link));
    U32 prefix_u = (U32)start_u - start_base;
    if (prefix_u > start_content_u) prefix_u = start_content_u;
    U32 end_col = (U32)end_u - end_base;
    if (end_col > end_content_u) end_col = end_content_u;
    U64 ins_try = text == nullptr ? 0 : bytes;
    bool start_in_content = (U32)start_u <= start_base + start_content_u;
    bool end_in_content = (U32)end_u <= end_base + end_content_u;
    LineLink prev_link{};
    bool prev_cr = start_line > 0 && line_at_or_empty(state, old, start_line - 1u, &prev_link, nullptr) && line_link_eol(prev_link) == LineEolCr;
    bool empties_lf_after_cr = prev_cr && prefix_u == 0 && end_col == start_content_u && ins_try == 0 && line_link_eol(start_link) == LineEolLf;
    if (old->tree != 0 && start_line == end_line && start_in_content && end_in_content && !text_has_break(text, ins_try) && !empties_lf_after_cr) {
        U32 prefix_b = 0;
        U32 end_b = 0;
        if (line_byte_of_units(state, start_link, prefix_u, &prefix_b) && line_byte_of_units(state, start_link, end_col, &end_b)) {
            return change_same_line_doc(state, id, start_line, start_link, prefix_b, end_b, text, ins_try, version);
        }
    }
    U32 start_size = line_link_size(start_link);
    U32 end_size = line_link_size(end_link);
    U64 ins = text == nullptr ? 0 : bytes;
    U32 prev_size = 0;
    if (start_line > 0 && line_at_or_empty(state, old, start_line - 1u, &prev_link, nullptr)) {
        prev_size = line_link_size(prev_link);
        prev_cr = line_link_eol(prev_link) == LineEolCr;
    }
    U32 end_line_size = end_size;
    U64 src_n = (U64)start_size + (start_line == end_line ? 0u : (U64)end_size) + (U64)prev_size;
    U64 out_cap = (U64)start_size + (U64)end_size + (U64)prev_size + ins + 32u;
    if (!scratch_reserve(state, src_n + out_cap + (U64)end_line_size + 16u + (U64)text_system_max_lines(state) * sizeof(LineLink))) return false;
    U8* scratch = state->text.scratch.ptr;
    U8* src_start = scratch + out_cap;
    U8* src_end = src_start + start_size;
    U8* src_prev = src_end + (start_line == end_line ? 0u : end_size);
    U32 got_start = read_line_bytes(state, start_link, src_start, start_size);
    U32 got_end = start_line == end_line ? got_start : read_line_bytes(state, end_link, src_end, end_size);
    if (start_line == end_line) src_end = src_start;
    U32 got_prev = prev_size == 0 ? 0 : read_line_bytes(state, prev_link, src_prev, prev_size);
    U32 end_content_bytes = got_end;
    U32 prefix_b = encode_utf16_units(src_start, got_start, 0, prefix_u, scratch, (U32)out_cap);
    if (ins != 0) pe::mem_copy(scratch + prefix_b, text, ins);
    U32 suffix_b = encode_utf16_units(src_end, end_content_bytes, end_col, end_content_u, scratch + prefix_b + (U32)ins, (U32)(out_cap - prefix_b - ins));
    U64 mid = (U64)prefix_b + ins + (U64)suffix_b;
    U8* buf = scratch;
    U8 end_eol = line_link_eol(end_link);
    if (prev_cr && prefix_u == 0 && mid > 0 && buf[0] == (U8)'\n') {
        U32 lead = got_prev + 1u;
        if (mid + lead > out_cap) return false;
        shift_right(buf, mid, lead);
        if (got_prev != 0) pe::mem_copy(buf, src_prev, got_prev);
        buf[got_prev] = (U8)'\r';
        mid += lead;
        start_line -= 1u;
    }
    U8 next_byte = 0;
    bool have_next = byte_at_units(state, old, (U32)end_u, scratch + out_cap + src_n, end_line_size + 8u, &next_byte);
    bool join_delete = mid == 0 && prev_cr && prefix_u == 0 && start_line > 0 && have_next && next_byte == (U8)'\n';
    if (join_delete) start_line -= 1u;
    U32 new_lines_est = count_lines(buf, mid);
    U32 keep_before = start_line;
    U32 keep_after = old->tree == 0 ? 0 : (old->lines > end_line + 1u ? old->lines - end_line - 1u : 0);
    U32 total_est = keep_before + new_lines_est + keep_after;
    if (old->tree == 0 && mid == 0) total_est = 1;
    if (total_est > text_system_max_lines(state)) return false;
    if (!text_doc_add_version(state, id)) return false;
    TextDocRoot* root = current_root(state, id);
    if (root == nullptr) return false;
    root->reserved[0] = version;
    state->text.write_version = root->version;
    old = text_doc_root_ptr(&state->text.root_table, root->prev);
    if (mid == 0 && keep_before == 0 && keep_after == 0) {
        root->tree = 0;
        root->tree_gen = 0;
        root->code_point_size = 0;
        root->lines = 1;
        root->size = 0;
        root->rec = 0;
        root->rec_gen = 0;
        return hold_root_recs(state, root, text_rec_none());
    }
    TextRecId rec = text_rec_none();
    if (mid != 0) {
        rec = text_rec_alloc(state, mid);
        if (text_rec_is_none(rec)) return false;
        if (text_rec_write(state, rec, 0, buf, mid) != mid) {
            text_rec_free(state, rec);
            return false;
        }
    }
    U64 link_off = (src_n + out_cap + 8u + 7u) & ~7ull;
    LineLink* repl = (LineLink*)(scratch + link_off);
    U32 repl_cap = text_system_max_lines(state);
    U32 repl_n = 0;
    U64 i = 0;
    if (join_delete) {
        repl[0] = line_with_eol(prev_link, LineEolCrLf);
        repl_n = 1;
    } else if (mid == 0) {
        repl[0] = line_link_make(end_eol, LineRopeId{}, 0, line_eol_units(end_eol));
        repl_n = 1;
    } else {
        while (i < mid && repl_n < repl_cap) {
            U64 start = i;
            while (i < mid && buf[i] != (U8)'\n' && buf[i] != (U8)'\r') i += 1u;
            U32 len = (U32)(i - start);
            U8 eol = eol_of(buf, mid, &i);
            if (i >= mid && eol == LineEolNone) eol = end_eol;
            repl[repl_n++] = make_line(state, rec, buf, (U32)start, len, eol);
        }
        if (i >= mid && repl_n > 0 && buf[mid - 1u] != (U8)'\n' && buf[mid - 1u] != (U8)'\r') {
            // last line already stored with end_eol
        } else if (i >= mid && mid > 0 && (buf[mid - 1u] == (U8)'\n' || buf[mid - 1u] == (U8)'\r')) {
            if (repl_n >= repl_cap) return false;
            repl[repl_n++] = line_link_make(end_eol, LineRopeId{}, 0, line_eol_units(end_eol));
        }
        if (repl_n >= 2u && buf[mid - 1u] == (U8)'\r' && end_eol == LineEolLf && line_link_eol(repl[repl_n - 2u]) == LineEolCr && line_link_size(repl[repl_n - 1u]) == 0 && line_link_eol(repl[repl_n - 1u]) == LineEolLf) {
            repl[repl_n - 2u] = line_with_eol(repl[repl_n - 2u], LineEolCrLf);
            repl_n -= 1u;
        }
    }
    LineVecId tree{};
    if (old->tree == 0) {
        tree = line_vec_build(&state->text, repl, repl_n);
    } else {
        tree = line_vec_replace_span(&state->text, root_vec(old), start_line, end_line, repl, repl_n);
    }
    return finish_tree_root(state, id, root, old, tree, rec);
}

bool text_system_change_range(ArcState* state, TextDocId id, TextRange range, const U8* text, U64 bytes, U32 version) {
    text_system_debug_check(state, "before");
    bool ok = change_range_doc(state, id, range, text, bytes, version);
    text_system_debug_check(state, "after");
    return ok;
}

bool text_system_commit(ArcState* state, TextDocId id) {
    text_system_debug_check(state, "before");
    TextDocRoot* root = current_root(state, id);
    bool ok = false;
    if (root != nullptr) {
        root->committed = 1;
        ok = true;
    }
    text_system_debug_check(state, "after");
    return ok;
}

bool text_system_has(ArcState* state, TextDocId id) {
    text_system_debug_check(state, "before");
    bool ok = text_doc_live(state, id);
    text_system_debug_check(state, "after");
    return ok;
}

U32 text_system_lsp_version(ArcState* state, TextDocId id) {
    text_system_debug_check(state, "before");
    TextDocRoot* root = current_root(state, id);
    U32 version = root == nullptr ? 0 : root->reserved[0];
    text_system_debug_check(state, "after");
    return version;
}

U32 text_system_line_count(ArcState* state, TextDocId id) {
    text_system_debug_check(state, "before");
    TextDocRoot* root = current_root(state, id);
    U32 lines = root == nullptr ? 0 : root->lines;
    text_system_debug_check(state, "after");
    return lines;
}

U32 text_system_units(ArcState* state, TextDocId id) {
    text_system_debug_check(state, "before");
    TextDocRoot* root = current_root(state, id);
    U32 units = root == nullptr ? 0 : root->code_point_size;
    text_system_debug_check(state, "after");
    return units;
}

U64 text_system_bytes(ArcState* state, TextDocId id) {
    text_system_debug_check(state, "before");
    TextDocRoot* root = current_root(state, id);
    U64 bytes = root == nullptr ? 0 : root->size;
    text_system_debug_check(state, "after");
    return bytes;
}

U64 text_system_get_text(ArcState* state, TextDocId id, U8* out, U64 cap) {
    text_system_debug_check(state, "before");
    U64 n = emit_tree(state, current_root(state, id), out, cap);
    text_system_debug_check(state, "after");
    return n;
}

static U64 get_text_version_doc(ArcState* state, TextDocId id, U32 version, U8* out, U64 cap) {
    U32 slot = text_doc_slot(state, id);
    if (slot == text_doc_none_index()) return 0;
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 cur = docs[slot].root;
    for (U32 i = 0; i < docs[slot].versions; i++) {
        TextDocRoot* root = text_doc_root_ptr(&state->text.root_table, cur);
        if (root != nullptr && root->reserved[0] == version) return emit_tree(state, root, out, cap);
        cur = root == nullptr ? cur : root->prev;
    }
    return 0;
}

U64 text_system_get_text_version(ArcState* state, TextDocId id, U32 version, U8* out, U64 cap) {
    text_system_debug_check(state, "before");
    U64 n = get_text_version_doc(state, id, version, out, cap);
    text_system_debug_check(state, "after");
    return n;
}

TextRecId text_system_record(ArcState* state, TextDocId id) {
    text_system_debug_check(state, "before");
    TextDocRoot* root = current_root(state, id);
    TextRecId rec = text_rec_none();
    if (root != nullptr) {
        rec.v = root->rec;
        rec.gen = root->rec_gen;
    }
    text_system_debug_check(state, "after");
    return rec;
}

static U64 get_range_doc(ArcState* state, TextDocId id, TextRange range, U8* out, U64 cap) {
    TextDocRoot* root = current_root(state, id);
    if (root == nullptr) return 0;
    U8* cur = nullptr;
    U64 cur_bytes = 0;
    if (!load_text(state, root, &cur, &cur_bytes)) return 0;
    TextPos a{range.start_line, range.start_char};
    TextPos b{range.end_line, range.end_char};
    I64 start_u = offset_of(state, root, a);
    I64 end_u = offset_of(state, root, b);
    if (start_u > end_u) {
        I64 tmp = start_u;
        start_u = end_u;
        end_u = tmp;
    }
    if (cur_bytes > 0xffffffffu) return 0;
    return encode_utf16_units(cur, (U32)cur_bytes, (U32)start_u, (U32)end_u, out, cap > 0xffffffffu ? 0xffffffffu : (U32)cap);
}

U64 text_system_get_range(ArcState* state, TextDocId id, TextRange range, U8* out, U64 cap) {
    text_system_debug_check(state, "before");
    U64 n = get_range_doc(state, id, range, out, cap);
    text_system_debug_check(state, "after");
    return n;
}

static TextPos position_at_doc(ArcState* state, TextDocId id, I64 offset) {
    TextPos pos{0, 0};
    TextDocRoot* root = current_root(state, id);
    if (root == nullptr || root->tree == 0) return pos;
    if (offset < 0) offset = 0;
    I64 left = offset;
    for (U32 i = 0; i < root->lines; i++) {
        LineLink link{};
        if (!line_vec_line_at(&state->text, root_vec(root), i, &link, nullptr)) break;
        U32 content = link.code_point_size - line_eol_units(line_link_eol(link));
        if (left <= (I64)content) {
            pos.line = i;
            pos.character = left;
            return pos;
        }
        if (left < (I64)link.code_point_size) {
            pos.line = i;
            pos.character = content;
            return pos;
        }
        left -= link.code_point_size;
        pos.line = i;
        pos.character = content;
    }
    return pos;
}

TextPos text_system_position_at(ArcState* state, TextDocId id, I64 offset) {
    text_system_debug_check(state, "before");
    TextPos pos = position_at_doc(state, id, offset);
    text_system_debug_check(state, "after");
    return pos;
}

I64 text_system_offset_at(ArcState* state, TextDocId id, TextPos pos) {
    text_system_debug_check(state, "before");
    I64 off = offset_of(state, current_root(state, id), pos);
    text_system_debug_check(state, "after");
    return off;
}

static TextRange line_range_doc(ArcState* state, TextDocId id, I64 line) {
    TextRange range{};
    TextDocRoot* root = current_root(state, id);
    if (root == nullptr) return range;
    if (line < 0) line = 0;
    if (root->lines == 0) return range;
    if (line >= (I64)root->lines) line = root->lines - 1;
    LineLink link{};
    if (!line_at_or_empty(state, root, (U32)line, &link, nullptr)) return range;
    range.start_line = line;
    range.start_char = 0;
    range.end_line = line;
    range.end_char = link.code_point_size - line_eol_units(line_link_eol(link));
    return range;
}

TextRange text_system_line_range(ArcState* state, TextDocId id, I64 line) {
    text_system_debug_check(state, "before");
    TextRange range = line_range_doc(state, id, line);
    text_system_debug_check(state, "after");
    return range;
}

static U32 eol_doc(ArcState* state, TextDocId id, I64 line, U8* out, U32 cap) {
    TextDocRoot* root = current_root(state, id);
    if (root == nullptr || out == nullptr) return 0;
    if (line < 0 || line >= (I64)root->lines) return 0;
    LineLink link{};
    if (!line_at_or_empty(state, root, (U32)line, &link, nullptr)) return 0;
    U8 eol = line_link_eol(link);
    if (eol == LineEolLf && cap >= 1) {
        out[0] = (U8)'\n';
        return 1;
    }
    if (eol == LineEolCr && cap >= 1) {
        out[0] = (U8)'\r';
        return 1;
    }
    if (eol == LineEolCrLf && cap >= 2) {
        out[0] = (U8)'\r';
        out[1] = (U8)'\n';
        return 2;
    }
    return 0;
}

U32 text_system_eol(ArcState* state, TextDocId id, I64 line, U8* out, U32 cap) {
    text_system_debug_check(state, "before");
    U32 n = eol_doc(state, id, line, out, cap);
    text_system_debug_check(state, "after");
    return n;
}

TextNodeHdl text_system_tree(ArcState* state, TextDocId id) {
    text_system_debug_check(state, "before");
    TextNodeHdl none{};
    TextDocRoot* root = current_root(state, id);
    if (root != nullptr && root->tree != 0) {
        none.v = root->tree;
        none.gen = root->tree_gen;
    }
    text_system_debug_check(state, "after");
    return none;
}

static bool tree_check_doc(ArcState* state, TextDocId id, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    TextDocRoot* root = current_root(state, id);
    if (root == nullptr) return false;
    if (root->tree == 0) {
        if (root->size != 0 || root->code_point_size != 0 || root->tree_gen != 0 || root->lines != 1) return false;
        return true;
    }
    if (root->size == 0) return false;
    TextNodeHdl tree{};
    tree.v = root->tree;
    tree.gen = root->tree_gen;
    if (text_node_hdl_is_none(tree)) return false;
    U8* raw = segment_record_body(&state->text, tree.v);
    if (raw == nullptr) return false;
    SegmentRecord kind = segment_record_kind(raw);
    bool vec = (kind >= SegmentRecordLineVecLeaf2 && kind <= SegmentRecordLineVecLeaf16) || (kind >= SegmentRecordLineVecInner2 && kind <= SegmentRecordLineVecInner16);
    if (!vec) return false;
    return line_tree_check(&state->text, tree, err, err_cap);
}

bool text_system_tree_check(ArcState* state, TextDocId id, char* err, U32 err_cap) {
    text_system_debug_check(state, "before");
    bool ok = tree_check_doc(state, id, err, err_cap);
    text_system_debug_check(state, "after");
    return ok;
}

static bool drop_old_versions_doc(ArcState* state, TextDocId id) {
    U32 slot = text_doc_slot(state, id);
    if (slot == text_doc_none_index()) return false;
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    U32 current = docs[slot].root;
    U32 versions = docs[slot].versions;
    if (versions <= 1u) return true;
    TextDocRoot* root = text_doc_root_ptr(&state->text.root_table, current);
    U32 prev = root->prev;
    for (U32 i = 1; i < versions; i++) {
        TextDocRoot* old = text_doc_root_ptr(&state->text.root_table, prev);
        U32 next_prev = old->prev;
        U32 next = old->next;
        TextDocRoot* prev_root = text_doc_root_ptr(&state->text.root_table, old->prev);
        TextDocRoot* next_root = text_doc_root_ptr(&state->text.root_table, old->next);
        if (!drop_root_recs(state, old)) return false;
        if (prev_root != nullptr) prev_root->next = next;
        if (next_root != nullptr) next_root->prev = old->prev;
        text_doc_root_free(&state->text.root_table, prev);
        prev = next_prev;
    }
    root->prev = current;
    root->next = current;
    root->version = 1;
    docs[slot].versions = 1;
    return true;
}

bool text_system_drop_old_versions(ArcState* state, TextDocId id) {
    text_system_debug_check(state, "before");
    bool ok = drop_old_versions_doc(state, id);
    text_system_debug_check(state, "after");
    return ok;
}

}
