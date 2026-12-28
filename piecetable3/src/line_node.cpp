#include "line_node.hpp"
#include "text_rec.hpp"
#include "line_node_store.hpp"
#include "segment_pool_store.hpp"

#include "pe/mem.hpp"

namespace piecetable3 {

static void err_set(char* err, U32 err_cap, const char* msg) {
    if (err == nullptr || err_cap == 0) return;
    U32 i = 0;
    while (msg[i] != 0 && i + 1u < err_cap) {
        err[i] = msg[i];
        i += 1u;
    }
    err[i] = 0;
}

static bool fail(char* err, U32 err_cap, const char* msg) {
    err_set(err, err_cap, msg);
    return false;
}

static U8* node_bytes(SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl) {
    if (segs == nullptr || hdls == nullptr || !text_node_hdl_live(hdls, hdl)) return nullptr;
    return segment_pool_at(segs, text_node_hdl_segment(hdls, hdl), text_node_hdl_offset(hdls, hdl));
}

static bool header_ok(SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl, U8 type, U32 bytes, char* err, U32 err_cap) {
    U8* raw = node_bytes(segs, hdls, hdl);
    if (raw == nullptr) return fail(err, err_cap, "node");
    TextNodeHeader* header = (TextNodeHeader*)raw;
    if (text_node_header_type(header) != type) return fail(err, err_cap, "type");
    if (text_node_header_bytes(header) != bytes) return fail(err, err_cap, "bytes");
    if (text_node_header_self(header) != hdl.v) return fail(err, err_cap, "self");
    if (text_node_hdl_bytes(hdls, hdl) != bytes) return fail(err, err_cap, "size class");
    U32 off = text_node_hdl_offset(hdls, hdl);
    if (off < kSegmentHeaderBytes || off + bytes > kSegmentBytes) return fail(err, err_cap, "segment barrier");
    return true;
}

static U32 utf16_units_of(const U8* s, U32 n) {
    U32 i = 0;
    U32 units = 0;
    while (i < n) {
        U8 c = s[i];
        if (c < 0x80u) {
            units += 1u;
            i += 1u;
            continue;
        }
        U32 need = 0;
        U32 cp = 0;
        if ((c & 0xE0u) == 0xC0u) {
            need = 1;
            cp = c & 0x1Fu;
        } else if ((c & 0xF0u) == 0xE0u) {
            need = 2;
            cp = c & 0x0Fu;
        } else if ((c & 0xF8u) == 0xF0u) {
            need = 3;
            cp = c & 0x07u;
        } else {
            units += 1u;
            i += 1u;
            continue;
        }
        if (i + need >= n) {
            units += 1u;
            i += 1u;
            continue;
        }
        bool bad = false;
        for (U32 k = 1; k <= need; k++) {
            U8 cc = s[i + k];
            if ((cc & 0xC0u) != 0x80u) {
                bad = true;
                break;
            }
            cp = (cp << 6) | (cc & 0x3Fu);
        }
        if (c == 0xEDu && need == 2 && s[i + 1] >= 0xA0u && s[i + 1] <= 0xBFu && (s[i + 2] & 0xC0u) == 0x80u) {
            units += 1u;
            i += 3u;
            continue;
        }
        if (bad || (need == 1 && cp < 0x80u) || (need == 2 && cp < 0x800u) || (need == 3 && cp < 0x10000u) || cp > 0x10FFFFu) {
            units += 1u;
            i += 1u;
            continue;
        }
        units += cp >= 0x10000u ? 2u : 1u;
        i += need + 1u;
    }
    return units;
}

static bool span_has_break(const U8* s, U32 n) {
    for (U32 i = 0; i < n; i++) {
        if (s[i] == (U8)'\n' || s[i] == (U8)'\r') return true;
    }
    return false;
}

static bool read_span(ArcState* state, TextRecId rec, U32 offset, U32 size, U8* out) {
    if (state == nullptr || out == nullptr) return false;
    U64 got = text_rec_read(state, rec, offset, out, size);
    return got == size;
}

static U32 utf8_need(U8 c) {
    if (c < 0x80u) return 1;
    if ((c & 0xE0u) == 0xC0u) return 2;
    if ((c & 0xF0u) == 0xE0u) return 3;
    if ((c & 0xF8u) == 0xF0u) return 4;
    return 1;
}

static bool scan_slice_bytes(ArcState* state, TextRecId rec, U32 offset, U32 size, U32* units, char* err, U32 err_cap) {
    U8 buf[260];
    U32 seen = 0;
    U32 total = 0;
    U32 carry = 0;
    while (seen < size) {
        U32 chunk = size - seen;
        if (chunk > 256u) chunk = 256u;
        if (!read_span(state, rec, offset + seen, chunk, buf + carry)) return fail(err, err_cap, "slice read");
        U32 have = carry + chunk;
        U32 keep = 0;
        if (seen + chunk < size && have > 0) {
            U32 start = have - 1u;
            while (start > 0 && (buf[start] & 0xC0u) == 0x80u) start -= 1u;
            U32 need = utf8_need(buf[start]);
            if (have - start < need) keep = have - start;
        }
        U32 scan = have - keep;
        if (span_has_break(buf, scan)) return fail(err, err_cap, "slice newline");
        total += utf16_units_of(buf, scan);
        for (U32 i = 0; i < keep; i++) buf[i] = buf[scan + i];
        carry = keep;
        seen += chunk;
    }
    if (carry != 0) {
        if (span_has_break(buf, carry)) return fail(err, err_cap, "slice newline");
        total += utf16_units_of(buf, carry);
    }
    *units = total;
    return true;
}

static bool link_zero(LineLink link) {
    return link.kind == 0 && link.eol == 0 && link.aux == 0 && link.units == 0 && link.lines == 0 && link.target == 0;
}

static U8 vec_class_for_count(U32 count) {
    if (count >= 1u && count <= 4u) return 4;
    if (count <= 8u) return 8;
    if (count <= 16u) return 16;
    return 0;
}

static U32 vec_bytes_for_class(U8 cls) {
    if (cls == 4) return kLineVec4Bytes;
    if (cls == 8) return kLineVec8Bytes;
    if (cls == 16) return kLineVec16Bytes;
    return 0;
}

static TextNodeType vec_leaf_type(U8 cls) {
    if (cls == 4) return TextNodeLeaf4;
    if (cls == 8) return TextNodeLeaf8;
    if (cls == 16) return TextNodeLeaf16;
    return TextNodeNone;
}

static TextNodeType vec_inner_type(U8 cls) {
    if (cls == 4) return TextNodeInner4;
    if (cls == 8) return TextNodeInner8;
    if (cls == 16) return TextNodeInner16;
    return TextNodeNone;
}

static U8 class_of_type(TextNodeType type) {
    if (type == TextNodeLeaf4 || type == TextNodeInner4) return 4;
    if (type == TextNodeLeaf8 || type == TextNodeInner8) return 8;
    if (type == TextNodeLeaf16 || type == TextNodeInner16) return 16;
    return 0;
}

static bool is_leaf_vec(TextNodeType type) {
    return type == TextNodeLeaf4 || type == TextNodeLeaf8 || type == TextNodeLeaf16;
}

static bool is_inner_vec(TextNodeType type) {
    return type == TextNodeInner4 || type == TextNodeInner8 || type == TextNodeInner16;
}

static bool is_rope_node(TextNodeType type) {
    return type == TextNode2 || type == TextNode3;
}

static LineLink* vec_links(U8* raw) {
    return (LineLink*)(raw + 28);
}

static U8 vec_count(U8* raw) {
    return raw[13];
}

static U8 vec_cls(U8* raw) {
    return raw[12];
}

static U32 vec_units(U8* raw) {
    return *(U32*)(raw + 16);
}

static U32 vec_lines(U8* raw) {
    return *(U32*)(raw + 20);
}

static void vec_set_sums(U8* raw, U32 units, U32 lines) {
    *(U32*)(raw + 16) = units;
    *(U32*)(raw + 20) = lines;
}

LineLink line_link_none() {
    LineLink link{};
    return link;
}

U32 text_utf16_units(const U8* s, U32 n) {
    if (s == nullptr) return 0;
    return utf16_units_of(s, n);
}

U32 line_eol_units(U8 eol) {
    if (eol == LineEolNone) return 0;
    if (eol == LineEolLf || eol == LineEolCr) return 1;
    if (eol == LineEolCrLf) return 2;
    return 0xffffffffu;
}

LineLink line_link_empty(U8 eol) {
    LineLink link{};
    if (line_eol_units(eol) == 0xffffffffu) return link;
    link.kind = LineLinkEmpty;
    link.eol = eol;
    link.units = line_eol_units(eol);
    link.lines = 1;
    link.target = 0;
    return link;
}

bool line_link_is_none(LineLink link) {
    return link_zero(link);
}

static TextNodeHdl resolve_target(TextNodeHdlPool* hdls, U32 target) {
    return text_node_hdl_from_slot(hdls, target);
}

TextNodeHdl text_slice_create(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextRecId rec, U32 offset, U32 size, U8 eol, U32 version) {
    TextNodeHdl none{};
    if (state == nullptr || segs == nullptr || hdls == nullptr) return none;
    if (text_rec_is_none(rec) || text_rec_refcount(state, rec) == 0) return none;
    if (size == 0 || line_eol_units(eol) == 0xffffffffu) return none;
    U64 rec_size = text_rec_size(state, rec);
    if ((U64)offset + (U64)size > rec_size) return none;
    U32 units = 0;
    char err[8];
    if (!scan_slice_bytes(state, rec, offset, size, &units, err, 8)) return none;
    TextNodeHdl hdl = text_node_create(segs, hdls, TextNodeSlice, kTextSliceBytes, version);
    if (text_node_hdl_is_none(hdl)) return none;
    TextSlice* node = (TextSlice*)node_bytes(segs, hdls, hdl);
    if (node == nullptr) return none;
    node->rec = rec;
    node->offset = offset;
    node->size = size;
    node->units = units;
    node->eol = eol;
    text_node_header_set_flags(&node->header, 0);
    node->refs = 1;
    return hdl;
}

TextNodeHdl text_inline_create(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, const U8* bytes, U8 len, U8 eol, U32 version) {
    TextNodeHdl none{};
    if (state == nullptr || segs == nullptr || hdls == nullptr || bytes == nullptr) return none;
    if (len < 1u || len > 16u || line_eol_units(eol) == 0xffffffffu) return none;
    if (span_has_break(bytes, len)) return none;
    TextNodeHdl hdl = text_node_create(segs, hdls, TextNodeInline, kTextInlineBytes, version);
    if (text_node_hdl_is_none(hdl)) return none;
    TextInline* node = (TextInline*)node_bytes(segs, hdls, hdl);
    if (node == nullptr) return none;
    node->eol = eol;
    node->len = len;
    node->units = (U16)utf16_units_of(bytes, len);
    pe::mem_copy(node->bytes, bytes, len);
    node->refs = 1;
    return hdl;
}

static bool rope_child_ok_leaf(SegmentPool* segs, TextNodeHdlPool* hdls, LineLink child) {
    if (child.eol != 0 || child.lines != 0 || child.target == 0) return false;
    if (child.kind != LineLinkInline && child.kind != LineLinkSlice) return false;
    TextNodeHdl hdl = resolve_target(hdls, child.target);
    if (text_node_hdl_is_none(hdl)) return false;
    TextNodeType type = text_node_hdl_type(hdls, segs, hdl);
    if (child.kind == LineLinkInline) {
        if (type != TextNodeInline) return false;
        TextInline* node = (TextInline*)node_bytes(segs, hdls, hdl);
        return node != nullptr && node->eol == 0;
    }
    if (type != TextNodeSlice) return false;
    TextSlice* node = (TextSlice*)node_bytes(segs, hdls, hdl);
    return node != nullptr && node->eol == 0;
}

static U32 rope_node_height(SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl) {
    U8* raw = node_bytes(segs, hdls, hdl);
    if (raw == nullptr) return 0;
    TextNodeType type = text_node_header_type((TextNodeHeader*)raw);
    if (type == TextNodeInline || type == TextNodeSlice) return 0;
    if (type != TextNode2 && type != TextNode3) return 0;
    LineHeightFrame stack[kLineTreeMaxDepth];
    U32 sp = 0;
    U32 height = 0;
    stack[sp++] = LineHeightFrame{hdl, 1};
    while (sp > 0) {
        LineHeightFrame frame = stack[--sp];
        U8* node = node_bytes(segs, hdls, frame.node);
        if (node == nullptr) return 0;
        TextNodeType node_type = text_node_header_type((TextNodeHeader*)node);
        if (node_type != TextNode2 && node_type != TextNode3) return 0;
        if (frame.depth > kLineTreeMaxDepth) return 0;
        if (frame.depth > height) height = frame.depth;
        TextLeafNode* rope = (TextLeafNode*)node;
        U32 count = node_type == TextNode2 ? 2u : 3u;
        for (U32 i = 0; i < count; i++) {
            TextNodeHdl child = resolve_target(hdls, rope->child[i].target);
            U8* child_raw = node_bytes(segs, hdls, child);
            if (child_raw == nullptr) return 0;
            TextNodeType child_type = text_node_header_type((TextNodeHeader*)child_raw);
            if (child_type == TextNodeInline || child_type == TextNodeSlice) continue;
            if (child_type != TextNode2 && child_type != TextNode3) return 0;
            if (sp >= kLineTreeMaxDepth) return 0;
            stack[sp++] = LineHeightFrame{child, frame.depth + 1u};
        }
    }
    return height;
}

static U32 rope_child_height(SegmentPool* segs, TextNodeHdlPool* hdls, LineLink child) {
    return rope_node_height(segs, hdls, resolve_target(hdls, child.target));
}

static bool fill_rope(SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl, const LineLink* children, U32 count, bool leaf) {
    U8* raw = node_bytes(segs, hdls, hdl);
    if (raw == nullptr || children == nullptr) return false;
    TextLeafNode* node = (TextLeafNode*)raw;
    text_node_header_set_flags(&node->header, leaf ? kTextRopeLeafFlag : 0);
    U32 units = 0;
    for (U32 i = 0; i < count; i++) {
        node->child[i] = children[i];
        units += children[i].units;
    }
    node->units = units;
    return true;
}

TextNodeHdl text_leaf_create(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, const LineLink* children, U32 count, U32 version) {
    TextNodeHdl none{};
    if (state == nullptr || segs == nullptr || hdls == nullptr || children == nullptr) return none;
    if (count != 2u && count != 3u) return none;
    for (U32 i = 0; i < count; i++) {
        if (!rope_child_ok_leaf(segs, hdls, children[i])) return none;
    }
    TextNodeType type = count == 2u ? TextNode2 : TextNode3;
    TextNodeHdl hdl = text_node_create(segs, hdls, type, kTextRopeBytes, version);
    if (text_node_hdl_is_none(hdl)) return none;
    if (!fill_rope(segs, hdls, hdl, children, count, true)) return none;
    return hdl;
}

TextNodeHdl text_internal_create(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, const LineLink* children, U32 count, U32 version) {
    TextNodeHdl none{};
    if (state == nullptr || segs == nullptr || hdls == nullptr || children == nullptr) return none;
    if (count != 2u && count != 3u) return none;
    U32 height = 0;
    for (U32 i = 0; i < count; i++) {
        if (children[i].eol != 0 || children[i].lines != 0 || children[i].target == 0) return none;
        if (children[i].kind != LineLinkNode2 && children[i].kind != LineLinkNode3) return none;
        TextNodeHdl child = resolve_target(hdls, children[i].target);
        if (text_node_hdl_is_none(child)) return none;
        TextNodeType type = text_node_hdl_type(hdls, segs, child);
        if (!is_rope_node(type)) return none;
        U32 h = rope_child_height(segs, hdls, children[i]);
        if (h == 0) return none;
        if (i == 0) height = h;
        else if (h != height) return none;
    }
    TextNodeType type = count == 2u ? TextNode2 : TextNode3;
    TextNodeHdl hdl = text_node_create(segs, hdls, type, kTextRopeBytes, version);
    if (text_node_hdl_is_none(hdl)) return none;
    if (!fill_rope(segs, hdls, hdl, children, count, false)) return none;
    return hdl;
}

static bool line_payload_link(LineLink link) {
    return link.kind == LineLinkEmpty || link.kind == LineLinkInline || link.kind == LineLinkSlice || link.kind == LineLinkNode2 || link.kind == LineLinkNode3;
}

static bool inner_child_link(LineLink link) {
    return link.kind == LineLinkLeaf4 || link.kind == LineLinkLeaf8 || link.kind == LineLinkLeaf16 || link.kind == LineLinkInner4 || link.kind == LineLinkInner8 || link.kind == LineLinkInner16;
}

static TextNodeHdl vec_create(SegmentPool* segs, TextNodeHdlPool* hdls, const LineLink* links, U32 count, U32 version, bool leaf) {
    TextNodeHdl none{};
    if (segs == nullptr || hdls == nullptr || links == nullptr) return none;
    U8 cls = vec_class_for_count(count);
    if (cls == 0) return none;
    for (U32 i = 0; i < count; i++) {
        if (leaf) {
            if (!line_payload_link(links[i]) || links[i].lines != 1u) return none;
        } else if (!inner_child_link(links[i]) || links[i].target == 0 || links[i].lines == 0) {
            return none;
        }
    }
    TextNodeType type = leaf ? vec_leaf_type(cls) : vec_inner_type(cls);
    TextNodeHdl hdl = text_node_create(segs, hdls, type, vec_bytes_for_class(cls), version);
    if (text_node_hdl_is_none(hdl)) return none;
    U8* raw = node_bytes(segs, hdls, hdl);
    if (raw == nullptr) return none;
    raw[12] = cls;
    raw[13] = (U8)count;
    U32 units = 0;
    U32 lines = 0;
    LineLink* slot = vec_links(raw);
    for (U32 i = 0; i < count; i++) {
        slot[i] = links[i];
        units += links[i].units;
        lines += links[i].lines;
    }
    vec_set_sums(raw, units, lines);
    return hdl;
}

TextNodeHdl line_vec_leaf_create(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, const LineLink* links, U32 count, U32 version) {
    TextNodeHdl none{};
    if (state == nullptr) return none;
    return vec_create(segs, hdls, links, count, version, true);
}

TextNodeHdl line_vec_inner_create(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, const LineLink* links, U32 count, U32 version) {
    TextNodeHdl none{};
    if (state == nullptr) return none;
    return vec_create(segs, hdls, links, count, version, false);
}

LineLink line_link_from_node(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl, U8 eol) {
    LineLink link{};
    if (state == nullptr) return link;
    U8* raw = node_bytes(segs, hdls, hdl);
    if (raw == nullptr || line_eol_units(eol) == 0xffffffffu) return link;
    TextNodeType type = text_node_header_type((TextNodeHeader*)raw);
    link.eol = eol;
    link.target = hdl.v;
    link.lines = 1;
    if (type == TextNodeInline) {
        TextInline* node = (TextInline*)raw;
        link.kind = LineLinkInline;
        link.units = (U32)node->units + line_eol_units(eol);
        return link;
    }
    if (type == TextNodeSlice) {
        TextSlice* node = (TextSlice*)raw;
        link.kind = LineLinkSlice;
        link.units = node->units + line_eol_units(eol);
        return link;
    }
    if (type == TextNode2 || type == TextNode3) {
        TextLeafNode* node = (TextLeafNode*)raw;
        link.kind = type == TextNode2 ? LineLinkNode2 : LineLinkNode3;
        link.units = node->units + line_eol_units(eol);
        return link;
    }
    if (is_leaf_vec(type)) {
        link.kind = type == TextNodeLeaf4 ? LineLinkLeaf4 : type == TextNodeLeaf8 ? LineLinkLeaf8 : LineLinkLeaf16;
        link.eol = 0;
        link.units = vec_units(raw);
        link.lines = vec_lines(raw);
        return link;
    }
    if (is_inner_vec(type)) {
        link.kind = type == TextNodeInner4 ? LineLinkInner4 : type == TextNodeInner8 ? LineLinkInner8 : LineLinkInner16;
        link.eol = 0;
        link.units = vec_units(raw);
        link.lines = vec_lines(raw);
        return link;
    }
    return line_link_none();
}

U32 line_node_units(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl) {
    if (state == nullptr) return 0;
    U8* raw = node_bytes(segs, hdls, hdl);
    if (raw == nullptr) return 0;
    TextNodeType type = text_node_header_type((TextNodeHeader*)raw);
    if (type == TextNodeInline) return ((TextInline*)raw)->units;
    if (type == TextNodeSlice) return ((TextSlice*)raw)->units;
    if (type == TextNode2 || type == TextNode3) return ((TextLeafNode*)raw)->units;
    if (is_leaf_vec(type) || is_inner_vec(type)) return vec_units(raw);
    return 0;
}

U32 line_node_lines(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl) {
    if (state == nullptr) return 0;
    U8* raw = node_bytes(segs, hdls, hdl);
    if (raw == nullptr) return 0;
    TextNodeType type = text_node_header_type((TextNodeHeader*)raw);
    if (is_leaf_vec(type) || is_inner_vec(type)) return vec_lines(raw);
    return 0;
}

U32 line_node_count(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl) {
    if (state == nullptr) return 0;
    U8* raw = node_bytes(segs, hdls, hdl);
    if (raw == nullptr) return 0;
    TextNodeType type = text_node_header_type((TextNodeHeader*)raw);
    if (type == TextNode2) return 2;
    if (type == TextNode3) return 3;
    if (is_leaf_vec(type) || is_inner_vec(type)) return vec_count(raw);
    return 0;
}

U8 line_node_class(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl) {
    if (state == nullptr) return 0;
    U8* raw = node_bytes(segs, hdls, hdl);
    if (raw == nullptr) return 0;
    TextNodeType type = text_node_header_type((TextNodeHeader*)raw);
    if (is_leaf_vec(type) || is_inner_vec(type)) return vec_cls(raw);
    return 0;
}

bool text_slice_check(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (state == nullptr || segs == nullptr || hdls == nullptr) return fail(err, err_cap, "null");
    if (!header_ok(segs, hdls, hdl, TextNodeSlice, kTextSliceBytes, err, err_cap)) return false;
    TextSlice* node = (TextSlice*)node_bytes(segs, hdls, hdl);
    if (text_rec_is_none(node->rec) || text_rec_refcount(state, node->rec) == 0) return fail(err, err_cap, "slice record");
    if (node->size == 0) return fail(err, err_cap, "slice size");
    U64 rec_size = text_rec_size(state, node->rec);
    if ((U64)node->offset + (U64)node->size > rec_size) return fail(err, err_cap, "slice span");
    if (line_eol_units(node->eol) == 0xffffffffu) return fail(err, err_cap, "slice eol");
    U32 units = 0;
    if (!scan_slice_bytes(state, node->rec, node->offset, node->size, &units, err, err_cap)) return false;
    if (units != node->units) return fail(err, err_cap, "slice units");
    if (text_node_header_gc_next(&node->header) != 0) return fail(err, err_cap, "gc next");
    if (node->pad0 != 0 || node->pad1 != 0) return fail(err, err_cap, "slice pad");
    return true;
}

bool text_inline_check(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (state == nullptr || segs == nullptr || hdls == nullptr) return fail(err, err_cap, "null");
    if (!header_ok(segs, hdls, hdl, TextNodeInline, kTextInlineBytes, err, err_cap)) return false;
    TextInline* node = (TextInline*)node_bytes(segs, hdls, hdl);
    if (node->len < 1u || node->len > 16u) return fail(err, err_cap, "inline len");
    if (line_eol_units(node->eol) == 0xffffffffu) return fail(err, err_cap, "inline eol");
    if (span_has_break(node->bytes, node->len)) return fail(err, err_cap, "inline newline");
    if (utf16_units_of(node->bytes, node->len) != node->units) return fail(err, err_cap, "inline units");
    if (text_node_header_gc_next(&node->header) != 0) return fail(err, err_cap, "gc next");
    for (U32 i = node->len; i < 16u; i++) {
        if (node->bytes[i] != 0) return fail(err, err_cap, "inline pad");
    }
    return true;
}

static bool rope_header_ok(SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl, bool leaf, char* err, U32 err_cap) {
    U8* raw = node_bytes(segs, hdls, hdl);
    if (raw == nullptr) return fail(err, err_cap, "node");
    TextNodeType type = text_node_header_type((TextNodeHeader*)raw);
    if (!is_rope_node(type)) return fail(err, err_cap, "type");
    if (!header_ok(segs, hdls, hdl, (U8)type, kTextRopeBytes, err, err_cap)) return false;
    TextLeafNode* node = (TextLeafNode*)raw;
    bool is_leaf = (text_node_header_flags(&node->header) & kTextRopeLeafFlag) != 0;
    if (is_leaf != leaf) return fail(err, err_cap, "rope kind");
    U32 expect = type == TextNode2 ? 2u : 3u;
    (void)expect;
    if (type == TextNode2 && !link_zero(node->child[2])) return fail(err, err_cap, "node2 pad");
    if (text_node_header_gc_next(&node->header) != 0) return fail(err, err_cap, "gc next");
    return true;
}

bool text_leaf_check(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (state == nullptr || segs == nullptr || hdls == nullptr) return fail(err, err_cap, "null");
    if (!rope_header_ok(segs, hdls, hdl, true, err, err_cap)) return false;
    TextLeafNode* node = (TextLeafNode*)node_bytes(segs, hdls, hdl);
    U32 count = text_node_header_type(&node->header) == TextNode2 ? 2u : 3u;
    U32 units = 0;
    for (U32 i = 0; i < count; i++) {
        LineLink child = node->child[i];
        if (child.eol != 0 || child.lines != 0) return fail(err, err_cap, "rope child");
        if (child.kind != LineLinkInline && child.kind != LineLinkSlice) return fail(err, err_cap, "leaf child");
        if (!line_link_check(state, segs, hdls, child, true, err, err_cap)) return false;
        units += child.units;
    }
    if (units != node->units) return fail(err, err_cap, "leaf units");
    return true;
}

bool text_internal_check(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (state == nullptr || segs == nullptr || hdls == nullptr) return fail(err, err_cap, "null");
    LineHeightFrame stack[kLineTreeMaxDepth];
    U32 sp = 0;
    stack[sp++] = LineHeightFrame{hdl, 0};
    while (sp > 0) {
        LineHeightFrame frame = stack[--sp];
        if (frame.depth > kLineTreeMaxDepth) return fail(err, err_cap, "depth");
        if (!rope_header_ok(segs, hdls, frame.node, false, err, err_cap)) return false;
        TextInternalNode* node = (TextInternalNode*)node_bytes(segs, hdls, frame.node);
        U32 count = text_node_header_type(&node->header) == TextNode2 ? 2u : 3u;
        U32 node_height = rope_node_height(segs, hdls, frame.node);
        if (node_height < 2u) return fail(err, err_cap, "internal height");
        U32 units = 0;
        U32 child_height = 0;
        for (U32 i = 0; i < count; i++) {
            LineLink child = node->child[i];
            if (child.eol != 0 || child.lines != 0) return fail(err, err_cap, "rope child");
            if (child.kind != LineLinkNode2 && child.kind != LineLinkNode3) return fail(err, err_cap, "internal child");
            TextNodeHdl target = resolve_target(hdls, child.target);
            if (text_node_hdl_is_none(target)) return fail(err, err_cap, "internal target");
            U8* raw = node_bytes(segs, hdls, target);
            if (raw == nullptr) return fail(err, err_cap, "internal target");
            TextLeafNode* child_node = (TextLeafNode*)raw;
            bool leaf = (text_node_header_flags(&child_node->header) & kTextRopeLeafFlag) != 0;
            if (leaf) {
                if (!text_leaf_check(state, segs, hdls, target, err, err_cap)) return false;
            }
            if (child.units != child_node->units) return fail(err, err_cap, "internal child units");
            U32 h = rope_node_height(segs, hdls, target);
            if (i == 0) child_height = h;
            else if (h != child_height) return fail(err, err_cap, "internal balance");
            units += child.units;
        }
        if (node_height != child_height + 1u) return fail(err, err_cap, "internal height");
        if (units != node->units) return fail(err, err_cap, "internal units");
        for (U32 i = count; i > 0; i--) {
            TextNodeHdl target = resolve_target(hdls, node->child[i - 1u].target);
            U8* raw = node_bytes(segs, hdls, target);
            if (raw == nullptr) return fail(err, err_cap, "internal target");
            TextLeafNode* child_node = (TextLeafNode*)raw;
            if ((text_node_header_flags(&child_node->header) & kTextRopeLeafFlag) != 0) continue;
            if (sp >= kLineTreeMaxDepth) return fail(err, err_cap, "depth");
            stack[sp++] = LineHeightFrame{target, frame.depth + 1u};
        }
    }
    return true;
}

bool line_link_check(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, LineLink link, bool rope_child, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (state == nullptr || segs == nullptr || hdls == nullptr) return fail(err, err_cap, "null");
    if (link.kind > LineLinkInner16) return fail(err, err_cap, "link kind");
    if (line_eol_units(link.eol) == 0xffffffffu) return fail(err, err_cap, "link eol");
    if (rope_child) {
        if (link.eol != 0 || link.lines != 0) return fail(err, err_cap, "rope child");
    }
    if (link.kind == LineLinkEmpty) {
        if (link.target != 0) return fail(err, err_cap, "empty target");
        if (!rope_child && link.lines != 1u) return fail(err, err_cap, "empty lines");
        if (link.units != line_eol_units(link.eol)) return fail(err, err_cap, "empty units");
        return true;
    }
    if (link.target == 0) return fail(err, err_cap, "link target");
    TextNodeHdl hdl = resolve_target(hdls, link.target);
    if (text_node_hdl_is_none(hdl)) return fail(err, err_cap, "link target");
    TextNodeType type = text_node_hdl_type(hdls, segs, hdl);
    if (link.kind == LineLinkInline) {
        if (type != TextNodeInline) return fail(err, err_cap, "inline type");
        if (!text_inline_check(state, segs, hdls, hdl, err, err_cap)) return false;
        TextInline* node = (TextInline*)node_bytes(segs, hdls, hdl);
        U32 expect = (U32)node->units + (rope_child ? 0u : line_eol_units(link.eol));
        if (link.units != expect) return fail(err, err_cap, "inline units");
        if (!rope_child && link.lines != 1u) return fail(err, err_cap, "line lines");
        return true;
    }
    if (link.kind == LineLinkSlice) {
        if (type != TextNodeSlice) return fail(err, err_cap, "slice type");
        if (!text_slice_check(state, segs, hdls, hdl, err, err_cap)) return false;
        TextSlice* node = (TextSlice*)node_bytes(segs, hdls, hdl);
        if (rope_child && node->eol != 0) return fail(err, err_cap, "slice rope eol");
        U32 expect = node->units + (rope_child ? 0u : line_eol_units(link.eol));
        if (link.units != expect) return fail(err, err_cap, "slice units");
        if (!rope_child && link.lines != 1u) return fail(err, err_cap, "line lines");
        return true;
    }
    if (link.kind == LineLinkNode2 || link.kind == LineLinkNode3) {
        if (link.kind == LineLinkNode2 && type != TextNode2) return fail(err, err_cap, "node2 type");
        if (link.kind == LineLinkNode3 && type != TextNode3) return fail(err, err_cap, "node3 type");
        U8* raw = node_bytes(segs, hdls, hdl);
        TextLeafNode* node = (TextLeafNode*)raw;
        bool leaf = (text_node_header_flags(&node->header) & kTextRopeLeafFlag) != 0;
        if (leaf) {
            if (!text_leaf_check(state, segs, hdls, hdl, err, err_cap)) return false;
        } else if (!text_internal_check(state, segs, hdls, hdl, err, err_cap)) {
            return false;
        }
        U32 expect = node->units + (rope_child ? 0u : line_eol_units(link.eol));
        if (link.units != expect) return fail(err, err_cap, "rope units");
        if (!rope_child && link.lines != 1u) return fail(err, err_cap, "line lines");
        return true;
    }
    if (rope_child) return fail(err, err_cap, "rope child");
    if (link.kind >= LineLinkLeaf4 && link.kind <= LineLinkInner16) {
        U8 cls = class_of_type(type);
        bool leaf = link.kind <= LineLinkLeaf16;
        if (leaf && !is_leaf_vec(type)) return fail(err, err_cap, "leaf type");
        if (!leaf && !is_inner_vec(type)) return fail(err, err_cap, "inner type");
        if ((link.kind == LineLinkLeaf4 || link.kind == LineLinkInner4) && cls != 4) return fail(err, err_cap, "class");
        if ((link.kind == LineLinkLeaf8 || link.kind == LineLinkInner8) && cls != 8) return fail(err, err_cap, "class");
        if ((link.kind == LineLinkLeaf16 || link.kind == LineLinkInner16) && cls != 16) return fail(err, err_cap, "class");
        U8* raw = node_bytes(segs, hdls, hdl);
        if (link.units != vec_units(raw) || link.lines != vec_lines(raw)) return fail(err, err_cap, "vec sums");
        return true;
    }
    return fail(err, err_cap, "link kind");
}

static bool occupancy_ok(U8 cls, U8 count, bool is_root, char* err, U32 err_cap) {
    if (count < 1u || count > cls) return fail(err, err_cap, "occupancy");
    if (is_root) return true;
    if (cls == 4 && count < 2u) return fail(err, err_cap, "occupancy min");
    if (cls == 8 && count < 4u) return fail(err, err_cap, "occupancy min");
    if (cls == 16 && count < 8u) return fail(err, err_cap, "occupancy min");
    return true;
}

bool line_vec_check(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl hdl, bool is_root, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (state == nullptr || segs == nullptr || hdls == nullptr) return fail(err, err_cap, "null");
    LineVecCheckFrame stack[kLineTreeMaxDepth * 2u];
    U32 sp = 0;
    stack[sp++] = LineVecCheckFrame{hdl, 0, (U8)(is_root ? 1 : 0), 0, 0};
    while (sp > 0) {
        LineVecCheckFrame frame = stack[--sp];
        if (frame.depth > kLineTreeMaxDepth) return fail(err, err_cap, "depth");
        U8* raw = node_bytes(segs, hdls, frame.node);
        if (raw == nullptr) return fail(err, err_cap, "node");
        TextNodeType type = text_node_header_type((TextNodeHeader*)raw);
        if (!is_leaf_vec(type) && !is_inner_vec(type)) return fail(err, err_cap, "type");
        U8 cls = class_of_type(type);
        if (frame.entered == 0) {
            if (!header_ok(segs, hdls, frame.node, (U8)type, vec_bytes_for_class(cls), err, err_cap)) return false;
            if (vec_cls(raw) != cls) return fail(err, err_cap, "class");
            if (raw[14] != 0 || raw[15] != 0) return fail(err, err_cap, "vec pad");
            if (*(U32*)(raw + 24) != 0) return fail(err, err_cap, "vec pad");
            TextNodeHeader* header = (TextNodeHeader*)raw;
            if (text_node_header_gc_next(header) != 0) return fail(err, err_cap, "gc next");
            U8 count = vec_count(raw);
            if (vec_class_for_count(count) != cls) return fail(err, err_cap, "class fit");
            if (!occupancy_ok(cls, count, frame.is_root != 0, err, err_cap)) return false;
        }
        LineLink* links = vec_links(raw);
        U8 count = vec_count(raw);
        bool leaf = is_leaf_vec(type);
        if (frame.next < count) {
            U32 i = frame.next;
            if (leaf) {
                if (!line_payload_link(links[i])) return fail(err, err_cap, "leaf link");
                if (!line_link_check(state, segs, hdls, links[i], false, err, err_cap)) return false;
            } else {
                if (!inner_child_link(links[i])) return fail(err, err_cap, "inner link");
                if (!line_link_check(state, segs, hdls, links[i], false, err, err_cap)) return false;
            }
            if (sp + 2u > kLineTreeMaxDepth * 2u) return fail(err, err_cap, "depth");
            frame.next = (U8)(frame.next + 1u);
            frame.entered = 1;
            stack[sp++] = frame;
            if (!leaf) {
                TextNodeHdl child = resolve_target(hdls, links[i].target);
                stack[sp++] = LineVecCheckFrame{child, frame.depth + 1u, 0, 0, 0};
            }
            continue;
        }
        U32 units = 0;
        U32 lines = 0;
        for (U32 i = 0; i < cls; i++) {
            if (i >= count) {
                if (!link_zero(links[i])) return fail(err, err_cap, "unused link");
                continue;
            }
            units += links[i].units;
            lines += links[i].lines;
        }
        if (units != vec_units(raw)) return fail(err, err_cap, "vec units");
        if (lines != vec_lines(raw)) return fail(err, err_cap, "vec lines");
        if (leaf && lines != count) return fail(err, err_cap, "leaf lines");
    }
    return true;
}

bool line_tree_check(ArcState* state, SegmentPool* segs, TextNodeHdlPool* hdls, TextNodeHdl root, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (text_node_hdl_is_none(root)) return fail(err, err_cap, "root");
    return line_vec_check(state, segs, hdls, root, true, err, err_cap);
}

}
