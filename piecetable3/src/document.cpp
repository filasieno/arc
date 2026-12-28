#include "piecetable3/document.hpp"
#include "text_document_system_store.hpp"
#include "line_node_store.hpp"
#include "line_node.hpp"
#include "text_rec.hpp"
#include "text_doc.hpp"
#include "text_doc_store.hpp"
#include "text_rec_store.hpp"

#include "ecs/arena.hpp"
#include "pe/mem.hpp"

namespace piecetable3 {

static void emit_line(ArcState* state, LineLink link, U8* out, U64 cap, U64* n, bool with_eol);
static U8* node_raw(ArcState* state, U32 slot);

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

static LineLink rope_child(ArcState* state, TextNodeHdl hdl) {
    LineLink link = line_link_from_node(state, state->text.segs, state->text.hdls, hdl, LineEolNone);
    link.eol = 0;
    link.lines = 0;
    link.units = line_node_units(state, state->text.segs, state->text.hdls, hdl);
    return link;
}

static TextNodeHdl build_rope_level(ArcState* state, LineLink* items, U32 count, U32 version, bool leaves) {
    TextNodeHdl none{};
    if (count == 0) return none;
    if (count == 1) {
        TextNodeHdl hdl = text_node_hdl_from_slot(state->text.hdls, items[0].target);
        return hdl;
    }
    LineLink parents[256];
    U32 parent_count = 0;
    U32 i = 0;
    while (i < count) {
        U32 take = 3;
        if (count - i == 4) take = 2;
        if (count - i < take) take = count - i;
        if (take < 2) take = 2;
        TextNodeHdl node = leaves ? text_leaf_create(state, state->text.segs, state->text.hdls, items + i, take, version) : text_internal_create(state, state->text.segs, state->text.hdls, items + i, take, version);
        if (text_node_hdl_is_none(node)) return none;
        parents[parent_count++] = rope_child(state, node);
        i += take;
    }
    if (parent_count == 1) return text_node_hdl_from_slot(state->text.hdls, parents[0].target);
    return build_rope_level(state, parents, parent_count, version, false);
}

static LineLink make_line(ArcState* state, TextRecId rec, const U8* text, U32 start, U32 len, U8 eol, U32 version) {
    if (len == 0) return line_link_empty(eol);
    if (len <= 16u) {
        TextNodeHdl inl = text_inline_create(state, state->text.segs, state->text.hdls, text + start, (U8)len, eol, version);
        return line_link_from_node(state, state->text.segs, state->text.hdls, inl, eol);
    }
    U32 chunks = (len + 15u) / 16u;
    if (chunks == 1u) {
        TextNodeHdl slice = text_slice_create(state, state->text.segs, state->text.hdls, rec, start, len, eol, version);
        return line_link_from_node(state, state->text.segs, state->text.hdls, slice, eol);
    }
    LineLink kids[128];
    U32 n = 0;
    U32 off = 0;
    while (off < len && n < 128u) {
        U32 take = len - off;
        if (take > 16u) take = 16u;
        TextNodeHdl slice = text_slice_create(state, state->text.segs, state->text.hdls, rec, start + off, take, LineEolNone, version);
        kids[n++] = rope_child(state, slice);
        off += take;
    }
    TextNodeHdl rope = build_rope_level(state, kids, n, version, true);
    return line_link_from_node(state, state->text.segs, state->text.hdls, rope, eol);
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

static bool line_matches(ArcState* state, LineLink link, const U8* text, U32 start, U32 len, U8 eol) {
    if (link.eol != eol) return false;
    U8 buf[2048];
    U64 n = 0;
    emit_line(state, link, buf, sizeof(buf), &n, false);
    if (n != len) return false;
    for (U32 i = 0; i < len; i++) {
        if (buf[i] != text[start + i]) return false;
    }
    return true;
}

static bool build_tree(ArcState* state, TextDocRoot* root, TextDocRoot* old, const U8* text, U64 bytes, U32 version) {
    if (count_lines(text, bytes) > text_system_max_lines(state)) return false;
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
            U8* raw = node_raw(state, old->tree);
            if (raw != nullptr && lines < raw[13]) {
                LineLink* old_links = (LineLink*)(raw + 28);
                if (line_matches(state, old_links[lines], text, (U32)start, len, eol)) {
                    links[lines] = old_links[lines];
                    reused = true;
                }
            }
        }
        if (!reused) links[lines] = make_line(state, rec, text, (U32)start, len, eol, version);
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
    TextNodeHdl tree = line_vec_leaf_create(state, state->text.segs, state->text.hdls, links, lines, version);
    if (text_node_hdl_is_none(tree)) return false;
    root->tree = tree.v;
    root->tree_gen = tree.gen;
    root->units = units;
    root->lines = lines;
    root->bytes = (U32)bytes;
    root->rec = rec.v;
    root->rec_gen = rec.gen;
    return true;
}

static U8* node_raw(ArcState* state, U32 slot) {
    TextNodeHdl hdl = text_node_hdl_from_slot(state->text.hdls, slot);
    if (text_node_hdl_is_none(hdl)) return nullptr;
    return segment_pool_at(state->text.segs, text_node_hdl_segment(state->text.hdls, hdl), text_node_hdl_offset(state->text.hdls, hdl));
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

static void emit_slice(ArcState* state, U8* raw, U8* out, U64 cap, U64* n) {
    TextSlice* slice = (TextSlice*)raw;
    U8 buf[64];
    U32 seen = 0;
    while (seen < slice->size) {
        U32 chunk = slice->size - seen;
        if (chunk > 64u) chunk = 64u;
        U64 got = text_rec_read(state, slice->rec, slice->offset + seen, buf, chunk);
        append_bytes(out, cap, n, buf, got);
        seen += chunk;
    }
}

static void emit_rope(ArcState* state, U32 slot, U8* out, U64 cap, U64* n) {
    U8* raw = node_raw(state, slot);
    if (raw == nullptr) return;
    TextNodeType type = text_node_header_type((TextNodeHeader*)raw);
    if (type == TextNodeInline) {
        TextInline* inl = (TextInline*)raw;
        append_bytes(out, cap, n, inl->bytes, inl->len);
        return;
    }
    if (type == TextNodeSlice) {
        emit_slice(state, raw, out, cap, n);
        return;
    }
    if (type == TextNode2 || type == TextNode3) {
        TextLeafNode* node = (TextLeafNode*)raw;
        U32 count = type == TextNode2 ? 2u : 3u;
        for (U32 i = 0; i < count; i++) emit_rope(state, node->child[i].target, out, cap, n);
    }
}

static void emit_line(ArcState* state, LineLink link, U8* out, U64 cap, U64* n, bool with_eol) {
    if (link.kind == LineLinkInline || link.kind == LineLinkSlice || link.kind == LineLinkNode2 || link.kind == LineLinkNode3) {
        emit_rope(state, link.target, out, cap, n);
    }
    if (with_eol) append_eol(out, cap, n, link.eol);
}

static U64 emit_tree(ArcState* state, TextDocRoot* root, U8* out, U64 cap) {
    U64 n = 0;
    if (root == nullptr) return 0;
    if (root->tree == 0) return 0;
    U8* raw = node_raw(state, root->tree);
    if (raw == nullptr) return 0;
    LineLink* links = (LineLink*)(raw + 28);
    U8 count = raw[13];
    for (U8 i = 0; i < count; i++) emit_line(state, links[i], out, cap, &n, true);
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
    U8* raw = node_raw(state, root->tree);
    if (raw == nullptr) return 0;
    LineLink* links = (LineLink*)(raw + 28);
    U8 count = raw[13];
    if (pos.line < 0) return 0;
    if (count == 0 || pos.line >= count) {
        I64 total = 0;
        for (U8 i = 0; i < count; i++) total += links[i].units;
        return total;
    }
    I64 line = pos.line;
    I64 units = 0;
    for (I64 i = 0; i < line; i++) units += links[i].units;
    U32 content = links[line].units - line_eol_units(links[line].eol);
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
    U8* raw = node_raw(state, root->tree);
    if (raw == nullptr) return pos;
    LineLink* links = (LineLink*)(raw + 28);
    U8 count = raw[13];
    I64 left = offset;
    for (U8 i = 0; i < count; i++) {
        U32 content = links[i].units - line_eol_units(links[i].eol);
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
    U8* raw = node_raw(state, root->tree);
    if (raw == nullptr) return range;
    LineLink* links = (LineLink*)(raw + 28);
    U8 count = raw[13];
    if (line < 0) line = 0;
    if (count == 0) return range;
    if (line >= count) line = count - 1;
    range.start_line = line;
    range.start_char = 0;
    range.end_line = line;
    range.end_char = links[line].units - line_eol_units(links[line].eol);
    return range;
}

U32 text_system_eol(ArcState* state, TextDocId id, I64 line, U8* out, U32 cap) {
    TextDocRoot* root = current_root(state, id);
    if (root == nullptr || root->tree == 0 || out == nullptr) return 0;
    U8* raw = node_raw(state, root->tree);
    if (raw == nullptr) return 0;
    LineLink* links = (LineLink*)(raw + 28);
    U8 count = raw[13];
    if (line < 0 || line >= count) return 0;
    U8 eol = links[line].eol;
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
    TextNodeHdl tree = text_system_tree(state, id);
    if (text_node_hdl_is_none(tree)) return false;
    return line_tree_check(state, state->text.segs, state->text.hdls, tree, err, err_cap);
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
