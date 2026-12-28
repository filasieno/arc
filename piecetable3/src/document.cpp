#include "piecetable3/document.hpp"
#include "text_document_system_store.hpp"
#include "line_node_store.hpp"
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

static LineRopeId build_rope_from_slices(TextDocumentSystem* sys, const SliceLink* slices, U32 count) {
    LineRopeId none{};
    if (count == 0) return none;
    if (count <= 3u) return line_rope_leaf_create(sys, (U8)count, slices, count);
    LineRopeId leaves[128];
    U32 leaf_n = 0;
    U32 i = 0;
    while (i < count && leaf_n < 128u) {
        U32 take = 3;
        if (count - i == 4) take = 2;
        if (count - i < take) take = count - i;
        leaves[leaf_n++] = line_rope_leaf_create(sys, (U8)take, slices + i, take);
        if (leaves[leaf_n - 1u].v == 0) return none;
        i += take;
    }
    LineRopeId level[128];
    U32 n = leaf_n;
    for (U32 k = 0; k < n; k++) level[k] = leaves[k];
    while (n > 1u) {
        LineRopeId parents[128];
        U32 parent_n = 0;
        U32 at = 0;
        while (at < n) {
            U32 take = 3;
            if (n - at == 4) take = 2;
            if (n - at < take) take = n - at;
            if (take < 2) take = 2;
            U32 size = 0;
            U32 units = 0;
            for (U32 c = 0; c < take; c++) {
                size += line_rope_size(sys, level[at + c]);
                units += line_rope_units(sys, level[at + c]);
            }
            parents[parent_n++] = line_rope_inner_create(sys, (U8)take, level + at, take, size, units);
            if (parents[parent_n - 1u].v == 0) return none;
            at += take;
        }
        n = parent_n;
        for (U32 k = 0; k < n; k++) level[k] = parents[k];
    }
    return level[0];
}

static LineLink make_line(ArcState* state, TextRecId rec, const U8* text, U32 start, U32 len, U8 eol) {
    if (len == 0) return line_link_empty(eol);
    SliceLink slices[128];
    U32 n = 0;
    U32 off = 0;
    while (off < len && n < 128u) {
        U32 take = len - off;
        if (take > 16u) take = 16u;
        slices[n].rec = rec;
        slices[n].off = start + off;
        slices[n].size = take;
        n += 1u;
        off += take;
    }
    LineRopeId rope = build_rope_from_slices(&state->text, slices, n);
    U32 units = text_utf16_units(text + start, len) + line_eol_units(eol);
    return line_link_make(eol, rope, len, units);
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
    if (state == nullptr) return 0;
    return 4;
}

static U8* node_body(ArcState* state, U32 slot) {
    return segment_record_body(&state->text, slot);
}

static bool line_matches(ArcState* state, LineLink link, const U8* text, U32 start, U32 len, U8 eol) {
    if (line_link_eol(link) != eol) return false;
    if (line_link_size(link) != len) return false;
    U8 buf[2048];
    U32 n = line_rope_emit(&state->text, line_link_rope(link), buf, sizeof(buf));
    if (len == 0) return n == 0;
    if (n != len) return false;
    for (U32 i = 0; i < len; i++) {
        if (buf[i] != text[start + i]) return false;
    }
    return true;
}

static bool build_tree(ArcState* state, TextDocRoot* root, TextDocRoot* old, const U8* text, U64 bytes, U32 version) {
    (void)version;
    if (count_lines(text, bytes) > text_system_max_lines(state)) return false;
    if (bytes == 0) {
        root->tree = 0;
        root->tree_gen = 0;
        root->units = 0;
        root->lines = 1;
        root->bytes = 0;
        root->rec = 0;
        root->rec_gen = 0;
        return true;
    }
    TextRecId rec = text_rec_none();
    if (bytes != 0) {
        rec = text_rec_alloc(state, bytes);
        if (text_rec_is_none(rec)) return false;
        if (text_rec_write(state, rec, 0, text, bytes) != bytes) return false;
    }
    LineLink links[4];
    U32 lines = 0;
    U64 i = 0;
    U32 units = 0;
    while (lines < 4u) {
        U64 start = i;
        while (i < bytes && text[i] != (U8)'\n' && text[i] != (U8)'\r') i += 1u;
        U32 len = (U32)(i - start);
        U8 eol = eol_of(text, bytes, &i);
        bool reused = false;
        if (old != nullptr && old->tree != 0) {
            U8* raw = node_body(state, old->tree);
            if (raw != nullptr && lines < segment_node_count(raw)) {
                const LineLink* old_links = segment_line_vec_leaf_links_c(raw);
                if (line_matches(state, old_links[lines], text, (U32)start, len, eol)) {
                    links[lines] = old_links[lines];
                    reused = true;
                }
            }
        }
        if (!reused) links[lines] = make_line(state, rec, text, (U32)start, len, eol);
        units += links[lines].units;
        lines += 1u;
        if (i >= bytes && eol == LineEolNone) break;
        if (i >= bytes) {
            if (lines >= text_system_max_lines(state)) return false;
            links[lines] = line_link_empty(LineEolNone);
            lines += 1u;
            break;
        }
    }
    if (lines == 0) {
        links[0] = line_link_empty(LineEolNone);
        lines = 1;
    }
    LineVecId tree = line_vec_leaf_from_links(&state->text, links, lines);
    if (tree.v == 0) return false;
    TextNodeHdl hdl = segment_record_hdl(&state->text, tree.v);
    root->tree = hdl.v;
    root->tree_gen = hdl.gen;
    root->units = units;
    root->lines = lines;
    root->bytes = (U32)bytes;
    root->rec = rec.v;
    root->rec_gen = rec.gen;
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
    if (rope.v != 0) {
        U8 buf[2048];
        U32 got = line_rope_emit(&state->text, rope, buf, sizeof(buf));
        append_bytes(out, cap, n, buf, got);
    }
    if (with_eol) append_eol(out, cap, n, line_link_eol(link));
}

static U64 emit_tree(ArcState* state, TextDocRoot* root, U8* out, U64 cap) {
    U64 n = 0;
    if (root == nullptr) return 0;
    if (root->tree == 0) return 0;
    U8* raw = node_body(state, root->tree);
    if (raw == nullptr) return 0;
    const LineLink* links = segment_line_vec_leaf_links_c(raw);
    U32 count = segment_node_count(raw);
    for (U32 i = 0; i < count; i++) emit_line(state, links[i], out, cap, &n, true);
    return n;
}

static bool load_text(ArcState* state, TextDocRoot* root, U8** text, U64* bytes) {
    U64 need = root->bytes + 1u;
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

TextDocId text_system_open(ArcState* state, const U8* text, U64 bytes, U32 version) {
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
    const U8* src = text == nullptr ? (const U8*)"" : text;
    if (!build_tree(state, root, nullptr, src, bytes, root->version)) {
        text_doc_free(state, id);
        return none;
    }
    return id;
}

bool text_system_close(ArcState* state, TextDocId id) {
    return text_doc_free(state, id);
}

bool text_system_change_full(ArcState* state, TextDocId id, const U8* text, U64 bytes, U32 version) {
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
    return build_tree(state, root, old, src, bytes, root->version);
}

static I64 offset_of(ArcState* state, TextDocRoot* root, TextPos pos) {
    if (root == nullptr || root->tree == 0) return 0;
    U8* raw = node_body(state, root->tree);
    if (raw == nullptr) return 0;
    const LineLink* links = segment_line_vec_leaf_links_c(raw);
    U32 count = segment_node_count(raw);
    if (pos.line < 0) return 0;
    if (count == 0 || pos.line >= (I64)count) {
        I64 total = 0;
        for (U32 i = 0; i < count; i++) total += links[i].units;
        return total;
    }
    I64 line = pos.line;
    I64 units = 0;
    for (I64 i = 0; i < line; i++) units += links[i].units;
    U32 content = links[line].units - line_eol_units(line_link_eol(links[line]));
    I64 ch = clamp_i64(pos.character, 0, content);
    return units + ch;
}

bool text_system_change_range(ArcState* state, TextDocId id, TextRange range, const U8* text, U64 bytes, U32 version) {
    TextDocRoot* root = current_root(state, id);
    if (root == nullptr) return false;
    U8* cur = nullptr;
    U64 cur_bytes = 0;
    if (!load_text(state, root, &cur, &cur_bytes)) return false;
    I64 start_u = offset_of(state, root, TextPos{range.start_line, range.start_char});
    I64 end_u = offset_of(state, root, TextPos{range.end_line, range.end_char});
    if (start_u > end_u) {
        I64 tmp = start_u;
        start_u = end_u;
        end_u = tmp;
    }
    U64 start_b = 0;
    U64 end_b = 0;
    U32 seen = 0;
    U64 i = 0;
    while (i < cur_bytes && seen < (U32)start_u) {
        U32 need = 1;
        U8 c = cur[i];
        if (c >= 0xF0u) need = 4;
        else if (c >= 0xE0u) need = 3;
        else if (c >= 0xC0u) need = 2;
        if (i + need > cur_bytes) need = 1;
        U32 add = text_utf16_units(cur + i, need);
        if (seen + add > (U32)start_u) break;
        seen += add;
        i += need;
    }
    start_b = i;
    seen = 0;
    i = 0;
    while (i < cur_bytes && seen < (U32)end_u) {
        U32 need = 1;
        U8 c = cur[i];
        if (c >= 0xF0u) need = 4;
        else if (c >= 0xE0u) need = 3;
        else if (c >= 0xC0u) need = 2;
        if (i + need > cur_bytes) need = 1;
        U32 add = text_utf16_units(cur + i, need);
        if (seen + add > (U32)end_u) break;
        seen += add;
        i += need;
    }
    end_b = i;
    U64 ins = text == nullptr ? 0 : bytes;
    U64 next_bytes = start_b + ins + (cur_bytes - end_b);
    if (!scratch_reserve(state, cur_bytes + next_bytes + 8u)) return false;
    U8* next = state->text.scratch.ptr + cur_bytes + 1u;
    pe::mem_copy(next, state->text.scratch.ptr, start_b);
    if (ins != 0) pe::mem_copy(next + start_b, text, ins);
    pe::mem_copy(next + start_b + ins, state->text.scratch.ptr + end_b, cur_bytes - end_b);
    return text_system_change_full(state, id, next, next_bytes, version);
}

bool text_system_commit(ArcState* state, TextDocId id) {
    TextDocRoot* root = current_root(state, id);
    if (root == nullptr) return false;
    root->committed = 1;
    return true;
}

bool text_system_has(ArcState* state, TextDocId id) {
    return text_doc_live(state, id);
}

U32 text_system_lsp_version(ArcState* state, TextDocId id) {
    TextDocRoot* root = current_root(state, id);
    return root == nullptr ? 0 : root->reserved[0];
}

U32 text_system_line_count(ArcState* state, TextDocId id) {
    TextDocRoot* root = current_root(state, id);
    return root == nullptr ? 0 : root->lines;
}

U32 text_system_units(ArcState* state, TextDocId id) {
    TextDocRoot* root = current_root(state, id);
    return root == nullptr ? 0 : root->units;
}

U64 text_system_bytes(ArcState* state, TextDocId id) {
    TextDocRoot* root = current_root(state, id);
    return root == nullptr ? 0 : root->bytes;
}

U64 text_system_get_text(ArcState* state, TextDocId id, U8* out, U64 cap) {
    return emit_tree(state, current_root(state, id), out, cap);
}

U64 text_system_get_text_version(ArcState* state, TextDocId id, U32 version, U8* out, U64 cap) {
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

TextRecId text_system_record(ArcState* state, TextDocId id) {
    TextDocRoot* root = current_root(state, id);
    TextRecId rec = text_rec_none();
    if (root == nullptr) return rec;
    rec.v = root->rec;
    rec.gen = root->rec_gen;
    return rec;
}

U64 text_system_get_range(ArcState* state, TextDocId id, TextRange range, U8* out, U64 cap) {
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
    U32 seen = 0;
    U64 i = 0;
    U64 start_b = 0;
    while (i < cur_bytes && seen < (U32)start_u) {
        U32 need = 1;
        if (cur[i] >= 0xF0u) need = 4;
        else if (cur[i] >= 0xE0u) need = 3;
        else if (cur[i] >= 0xC0u) need = 2;
        if (i + need > cur_bytes) need = 1;
        seen += text_utf16_units(cur + i, need);
        i += need;
    }
    start_b = i;
    seen = 0;
    i = 0;
    while (i < cur_bytes && seen < (U32)end_u) {
        U32 need = 1;
        if (cur[i] >= 0xF0u) need = 4;
        else if (cur[i] >= 0xE0u) need = 3;
        else if (cur[i] >= 0xC0u) need = 2;
        if (i + need > cur_bytes) need = 1;
        seen += text_utf16_units(cur + i, need);
        i += need;
    }
    U64 n = i - start_b;
    if (out != nullptr) {
        U64 copy = n < cap ? n : cap;
        pe::mem_copy(out, cur + start_b, copy);
    }
    return n;
}

TextPos text_system_position_at(ArcState* state, TextDocId id, I64 offset) {
    TextPos pos{0, 0};
    TextDocRoot* root = current_root(state, id);
    if (root == nullptr || root->tree == 0) return pos;
    if (offset < 0) offset = 0;
    U8* raw = node_body(state, root->tree);
    if (raw == nullptr) return pos;
    const LineLink* links = segment_line_vec_leaf_links_c(raw);
    U32 count = segment_node_count(raw);
    I64 left = offset;
    for (U32 i = 0; i < count; i++) {
        U32 content = links[i].units - line_eol_units(line_link_eol(links[i]));
        if (left <= (I64)content) {
            pos.line = i;
            pos.character = left;
            return pos;
        }
        if (left < (I64)links[i].units) {
            pos.line = i;
            pos.character = content;
            return pos;
        }
        left -= links[i].units;
        pos.line = i;
        pos.character = content;
    }
    return pos;
}

I64 text_system_offset_at(ArcState* state, TextDocId id, TextPos pos) {
    return offset_of(state, current_root(state, id), pos);
}

TextRange text_system_line_range(ArcState* state, TextDocId id, I64 line) {
    TextRange range{};
    TextDocRoot* root = current_root(state, id);
    if (root == nullptr || root->tree == 0) return range;
    U8* raw = node_body(state, root->tree);
    if (raw == nullptr) return range;
    const LineLink* links = segment_line_vec_leaf_links_c(raw);
    U32 count = segment_node_count(raw);
    if (line < 0) line = 0;
    if (count == 0) return range;
    if (line >= (I64)count) line = count - 1;
    range.start_line = line;
    range.start_char = 0;
    range.end_line = line;
    range.end_char = links[line].units - line_eol_units(line_link_eol(links[line]));
    return range;
}

U32 text_system_eol(ArcState* state, TextDocId id, I64 line, U8* out, U32 cap) {
    TextDocRoot* root = current_root(state, id);
    if (root == nullptr || root->tree == 0 || out == nullptr) return 0;
    U8* raw = node_body(state, root->tree);
    if (raw == nullptr) return 0;
    const LineLink* links = segment_line_vec_leaf_links_c(raw);
    U32 count = segment_node_count(raw);
    if (line < 0 || line >= (I64)count) return 0;
    U8 eol = line_link_eol(links[line]);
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

TextNodeHdl text_system_tree(ArcState* state, TextDocId id) {
    TextNodeHdl none{};
    TextDocRoot* root = current_root(state, id);
    if (root == nullptr || root->tree == 0) return none;
    none.v = root->tree;
    none.gen = root->tree_gen;
    return none;
}

bool text_system_tree_check(ArcState* state, TextDocId id, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    TextDocRoot* root = current_root(state, id);
    if (root == nullptr) return false;
    if (root->tree == 0) {
        if (root->bytes != 0 || root->units != 0 || root->tree_gen != 0 || root->lines != 1) return false;
        return true;
    }
    if (root->bytes == 0) return false;
    TextNodeHdl tree = text_system_tree(state, id);
    if (text_node_hdl_is_none(tree)) return false;
    U8* raw = segment_record_body(&state->text, tree.v);
    if (raw == nullptr) return false;
    SegmentRecord kind = segment_record_kind(raw);
    bool vec = (kind >= SegmentRecordLineVecLeaf2 && kind <= SegmentRecordLineVecLeaf16) || (kind >= SegmentRecordLineVecInner2 && kind <= SegmentRecordLineVecInner16);
    if (!vec) return false;
    return line_tree_check(&state->text, tree, err, err_cap);
}

bool text_system_drop_old_versions(ArcState* state, TextDocId id) {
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
        if (prev_root != nullptr) prev_root->next = next;
        if (next_root != nullptr) next_root->prev = old->prev;
        text_doc_root_free(&state->text.root_table, prev);
        prev = next_prev;
    }
    root->prev = current;
    root->next = current;
    docs[slot].versions = 1;
    return true;
}

}
