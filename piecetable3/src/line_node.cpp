#include "line_node.hpp"
#include "line_node_store.hpp"
#include "segment_pool.hpp"
#include "segment_record.hpp"
#include "segment_record_store.hpp"
#include "text_node_hdl_pool.hpp"
#include "text_rec.hpp"
#include "text_rec_store.hpp"

#include <simdutf.h>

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

static U32 utf16_units_scalar(const U8* s, U32 n) {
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

static U32 utf16_units_of(const U8* s, U32 n) {
    if (s == nullptr || n == 0) return 0;
    if (simdutf::validate_utf8((const char*)s, n)) {
        size_t units = simdutf::utf16_length_from_utf8((const char*)s, n);
        if (units <= 0xffffffffu) return (U32)units;
    }
    return utf16_units_scalar(s, n);
}

static bool span_has_break(const U8* s, U32 n) {
    for (U32 i = 0; i < n; i++) {
        if (s[i] == (U8)'\n' || s[i] == (U8)'\r') return true;
    }
    return false;
}

static U8 vec_cap_for_count(U32 count) {
    if (count >= 1u && count <= 2u) return 2;
    if (count <= 4u) return 4;
    if (count <= 8u) return 8;
    if (count <= 16u) return 16;
    return 0;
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
    LineRopeId none{};
    if (line_eol_units(eol) == 0xffffffffu) return line_link_none();
    return line_link_make(eol, none, 0, line_eol_units(eol));
}

static bool scan_slice_bytes(ArcState* state, TextRecId rec, U32 offset, U32 size, U32* units) {
    U8 buf[260];
    U32 seen = 0;
    U32 total = 0;
    U32 carry = 0;
    while (seen < size) {
        U32 chunk = size - seen;
        if (chunk > 256u) chunk = 256u;
        if (text_rec_read(state, rec, offset + seen, buf + carry, chunk) != chunk) return false;
        U32 have = carry + chunk;
        U32 keep = 0;
        if (seen + chunk < size && have > 0) {
            U32 start = have - 1u;
            while (start > 0 && (buf[start] & 0xC0u) == 0x80u) start -= 1u;
            U8 c = buf[start];
            U32 need = 1;
            if ((c & 0xE0u) == 0xC0u) need = 2;
            else if ((c & 0xF0u) == 0xE0u) need = 3;
            else if ((c & 0xF8u) == 0xF0u) need = 4;
            if (have - start < need) keep = have - start;
        }
        U32 scan = have - keep;
        if (span_has_break(buf, scan)) return false;
        total += utf16_units_of(buf, scan);
        for (U32 i = 0; i < keep; i++) buf[i] = buf[scan + i];
        carry = keep;
        seen += chunk;
    }
    *units = total;
    return true;
}

bool slice_measure(TextDocumentSystem* sys, TextRecId rec, U32 offset, U32 size, U32* code_point_size) {
    if (sys == nullptr || code_point_size == nullptr || size == 0) return false;
    ArcState state{};
    state.text = *sys;
    state.text.table.arena = &state.text.recs;
    if (text_rec_is_none(rec) || text_rec_refcount(&state, rec) == 0) return false;
    if ((U64)offset + (U64)size > text_rec_size(&state, rec)) return false;
    return scan_slice_bytes(&state, rec, offset, size, code_point_size);
}

LineRopeId line_rope_from_slice(TextDocumentSystem* sys, TextRecId rec, U32 offset, U32 size) {
    LineRopeId none{};
    if (sys == nullptr || size == 0) return none;
    U32 code_point_size = 0;
    if (!slice_measure(sys, rec, offset, size, &code_point_size)) return none;
    SliceLink link{};
    link.rec = rec;
    link.off = offset;
    link.size = size;
    link.code_point_size = code_point_size;
    return line_rope_leaf_create(sys, 1, &link, 1);
}

LineVecId line_vec_leaf_from_links(TextDocumentSystem* sys, const LineLink* links, U32 count) {
    LineVecId none{};
    U8 cap = vec_cap_for_count(count);
    if (cap == 0) return none;
    return line_vec_leaf_create(sys, cap, links, count);
}

LineVecId line_vec_inner_from_kids(TextDocumentSystem* sys, const LineVecId* kids, U32 count) {
    LineVecId none{};
    U8 cap = vec_cap_for_count(count);
    if (cap == 0 || kids == nullptr) return none;
    U32 size = 0;
    U32 units = 0;
    U32 lines = 0;
    for (U32 i = 0; i < count; i++) {
        size += line_vec_size(sys, kids[i]);
        units += line_vec_code_point_size(sys, kids[i]);
        lines += line_vec_lines(sys, kids[i]);
    }
    return line_vec_inner_create(sys, cap, kids, count, size, units, lines);
}

U32 line_rope_size(TextDocumentSystem* sys, LineRopeId id) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return 0;
    SegmentRecord kind = segment_record_kind(body);
    if (kind >= SegmentRecordSealedLine && kind <= SegmentRecordLineRopeLeaf3) {
        U32 n = segment_node_count(body);
        const SliceLink* links = segment_line_rope_leaf_links_c(body);
        U32 size = 0;
        for (U32 i = 0; i < n; i++) size += links[i].size;
        return size;
    }
    if (kind == SegmentRecordLineRopeInner2 || kind == SegmentRecordLineRopeInner3) return segment_line_rope_inner_size(body);
    return 0;
}

U32 line_rope_code_point_size(TextDocumentSystem* sys, LineRopeId id) {
    if (id.v == 0) return 0;
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return 0;
    SegmentRecord kind = segment_record_kind(body);
    if (kind >= SegmentRecordSealedLine && kind <= SegmentRecordLineRopeLeaf3) {
        U32 n = segment_node_count(body);
        const SliceLink* links = segment_line_rope_leaf_links_c(body);
        U32 code_point_size = 0;
        for (U32 i = 0; i < n; i++) code_point_size += links[i].code_point_size;
        return code_point_size;
    }
    if (kind == SegmentRecordLineRopeInner2 || kind == SegmentRecordLineRopeInner3) return segment_line_rope_inner_code_point_size(body);
    return 0;
}

U32 line_vec_size(TextDocumentSystem* sys, LineVecId id) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return 0;
    SegmentRecord kind = segment_record_kind(body);
    if (kind >= SegmentRecordLineVecLeaf2 && kind <= SegmentRecordLineVecLeaf16) {
        U32 n = segment_node_count(body);
        const LineLink* links = segment_line_vec_leaf_links_c(body);
        U32 size = 0;
        for (U32 i = 0; i < n; i++) size += links[i].size;
        return size;
    }
    if (kind >= SegmentRecordLineVecInner2 && kind <= SegmentRecordLineVecInner16) return segment_line_vec_inner_size(body);
    return 0;
}

U32 line_vec_code_point_size(TextDocumentSystem* sys, LineVecId id) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return 0;
    SegmentRecord kind = segment_record_kind(body);
    if (kind >= SegmentRecordLineVecLeaf2 && kind <= SegmentRecordLineVecLeaf16) {
        U32 n = segment_node_count(body);
        const LineLink* links = segment_line_vec_leaf_links_c(body);
        U32 code_point_size = 0;
        for (U32 i = 0; i < n; i++) code_point_size += links[i].code_point_size;
        return code_point_size;
    }
    if (kind >= SegmentRecordLineVecInner2 && kind <= SegmentRecordLineVecInner16) return segment_line_vec_inner_code_point_size(body);
    return 0;
}

U32 line_vec_lines(TextDocumentSystem* sys, LineVecId id) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return 0;
    SegmentRecord kind = segment_record_kind(body);
    if (kind >= SegmentRecordLineVecLeaf2 && kind <= SegmentRecordLineVecLeaf16) return segment_node_count(body);
    if (kind >= SegmentRecordLineVecInner2 && kind <= SegmentRecordLineVecInner16) return segment_line_vec_inner_lines(body);
    return 0;
}

U32 line_vec_count(TextDocumentSystem* sys, LineVecId id) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return 0;
    return segment_node_count(body);
}

U32 line_vec_height(TextDocumentSystem* sys, LineVecId id) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return 0;
    SegmentRecord kind = segment_record_kind(body);
    if (kind >= SegmentRecordLineVecInner2 && kind <= SegmentRecordLineVecInner16) return segment_line_vec_inner_height(body);
    return 0;
}

U32 line_rope_height(TextDocumentSystem* sys, LineRopeId id) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return 0;
    SegmentRecord kind = segment_record_kind(body);
    if (kind == SegmentRecordLineRopeInner2 || kind == SegmentRecordLineRopeInner3) return segment_line_rope_inner_height(body);
    return 0;
}

U8 line_vec_cap(TextDocumentSystem* sys, LineVecId id) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return 0;
    SegmentRecord kind = segment_record_kind(body);
    constexpr U8 caps[16] = {0, 0, 0, 2, 4, 8, 16, 2, 4, 8, 16, 1, 2, 3, 2, 3};
    if ((U8)kind > 15u) return 0;
    return caps[(U8)kind];
}

U32 line_rope_emit(TextDocumentSystem* sys, LineRopeId id, U8* out, U32 cap) {
    if (sys == nullptr || id.v == 0) return 0;
    U32 stack_id[kLineTreeMaxDepth];
    U32 stack_i[kLineTreeMaxDepth];
    U32 sp = 0;
    stack_id[sp] = id.v;
    stack_i[sp] = 0;
    sp += 1u;
    U32 n = 0;
    ArcState state{};
    state.text = *sys;
    state.text.table.arena = &state.text.recs;
    while (sp > 0) {
        U32 cur = stack_id[sp - 1u];
        U8* body = segment_record_body(sys, cur);
        if (body == nullptr) return n;
        SegmentRecord kind = segment_record_kind(body);
        if (kind >= SegmentRecordSealedLine && kind <= SegmentRecordLineRopeLeaf3) {
            U32 count = segment_node_count(body);
            const SliceLink* links = segment_line_rope_leaf_links_c(body);
            for (U32 i = 0; i < count; i++) {
                U32 seen = 0;
                while (seen < links[i].size) {
                    U32 chunk = links[i].size - seen;
                    if (chunk > 64u) chunk = 64u;
                    U8 buf[64];
                    U64 got = text_rec_read(&state, links[i].rec, links[i].off + seen, buf, chunk);
                    for (U64 k = 0; k < got; k++) {
                        if (out != nullptr && n < cap) out[n] = buf[k];
                        n += 1u;
                    }
                    seen += chunk;
                }
            }
            sp -= 1u;
            continue;
        }
        if (kind != SegmentRecordLineRopeInner2 && kind != SegmentRecordLineRopeInner3) return n;
        U32 count = segment_node_count(body);
        const U32* kids = segment_line_rope_inner_kids_c(body);
        if (stack_i[sp - 1u] >= count) {
            sp -= 1u;
            continue;
        }
        U32 child = kids[stack_i[sp - 1u]];
        stack_i[sp - 1u] += 1u;
        if (sp >= kLineTreeMaxDepth) return n;
        stack_id[sp] = child;
        stack_i[sp] = 0;
        sp += 1u;
    }
    return n;
}

bool line_rope_check(TextDocumentSystem* sys, LineRopeId id, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (sys == nullptr) return fail(err, err_cap, "null");
    if (id.v == 0) return true;
    if (id.gen != 0 && !segment_link_gen_ok(sys, id.v, id.gen)) return fail(err, err_cap, "rope gen");
    LineRopeCheckFrame stack[kLineTreeMaxDepth];
    U32 sp = 0;
    stack[sp++] = LineRopeCheckFrame{id.v, 0};
    U32 leaf_depth = 0xffffffffu;
    ArcState state{};
    state.text = *sys;
    state.text.table.arena = &state.text.recs;
    while (sp > 0) {
        LineRopeCheckFrame frame = stack[--sp];
        if (frame.depth >= kLineTreeMaxDepth) return fail(err, err_cap, "depth");
        U32 cur = frame.node;
        U8* body = segment_record_body(sys, cur);
        if (body == nullptr) return fail(err, err_cap, "rope");
        SegmentRecord kind = segment_record_kind(body);
        if (segment_record_self(body) != cur) return fail(err, err_cap, "self");
        if (segment_node_version(body) == 0) return fail(err, err_cap, "version");
        TextNodeHdl hdl = segment_record_hdl(sys, cur);
        if (text_node_hdl_is_none(hdl) || segment_node_version(body) != text_node_hdl_stamp(sys->hdls, hdl)) return fail(err, err_cap, "stamp");
        if (kind >= SegmentRecordSealedLine && kind <= SegmentRecordLineRopeLeaf3) {
            U32 count = segment_node_count(body);
            U8 cap = kind == SegmentRecordSealedLine ? 1 : kind == SegmentRecordLineRopeLeaf2 ? 2 : 3;
            if (count > cap) return fail(err, err_cap, "leaf count");
            if (leaf_depth == 0xffffffffu) leaf_depth = frame.depth;
            else if (frame.depth != leaf_depth) return fail(err, err_cap, "unbalanced");
            const SliceLink* links = segment_line_rope_leaf_links_c(body);
            for (U32 i = 0; i < count; i++) {
                if (links[i].size == 0) return fail(err, err_cap, "slice size");
                if (text_rec_is_none(links[i].rec) || text_rec_refcount(&state, links[i].rec) == 0) return fail(err, err_cap, "slice record");
                if ((U64)links[i].off + (U64)links[i].size > text_rec_size(&state, links[i].rec)) return fail(err, err_cap, "slice span");
                U32 code_point_size = 0;
                if (!scan_slice_bytes(&state, links[i].rec, links[i].off, links[i].size, &code_point_size)) return fail(err, err_cap, "slice newline");
                if (links[i].code_point_size != code_point_size) return fail(err, err_cap, "slice code points");
            }
            for (U32 i = count; i < cap; i++) {
                if (!text_rec_is_none(links[i].rec) || links[i].off != 0 || links[i].size != 0 || links[i].code_point_size != 0) return fail(err, err_cap, "unused slice");
            }
            continue;
        }
        if (kind != SegmentRecordLineRopeInner2 && kind != SegmentRecordLineRopeInner3) return fail(err, err_cap, "rope kind");
        U32 count = segment_node_count(body);
        U8 cap = kind == SegmentRecordLineRopeInner2 ? 2 : 3;
        if (count > cap) return fail(err, err_cap, "inner count");
        if (count == 1u) return fail(err, err_cap, "inner count");
        const U32* kids = segment_line_rope_inner_kids_c(body);
        const U32* gens = segment_line_rope_inner_gens_c(body);
        U32 size = 0;
        U32 units = 0;
        for (U32 i = 0; i < count; i++) {
            LineRopeId child{};
            child.v = kids[i];
            child.gen = gens == nullptr ? 0 : gens[i];
            if (child.v == 0) return fail(err, err_cap, "inner child");
            if (!segment_link_gen_ok(sys, child.v, child.gen)) return fail(err, err_cap, "child gen");
            size += line_rope_size(sys, child);
            units += line_rope_code_point_size(sys, child);
            if (sp >= kLineTreeMaxDepth) return fail(err, err_cap, "depth");
            stack[sp++] = LineRopeCheckFrame{child.v, frame.depth + 1u};
        }
        for (U32 i = count; i < cap; i++) {
            if (kids[i] != 0 || (gens != nullptr && gens[i] != 0)) return fail(err, err_cap, "unused child");
        }
        if (count == 0 && (segment_line_rope_inner_size(body) != 0 || segment_line_rope_inner_code_point_size(body) != 0 || segment_line_rope_inner_height(body) != 0)) return fail(err, err_cap, "empty sums");
        if (size != segment_line_rope_inner_size(body) || units != segment_line_rope_inner_code_point_size(body)) return fail(err, err_cap, "inner sums");
        U32 expect_h = 0;
        if (count != 0) {
            LineRopeId first{};
            first.v = kids[0];
            expect_h = line_rope_height(sys, first) + 1u;
            for (U32 i = 1; i < count; i++) {
                LineRopeId child{};
                child.v = kids[i];
                if (line_rope_height(sys, child) + 1u != expect_h) return fail(err, err_cap, "height");
            }
        }
        if (segment_line_rope_inner_height(body) != expect_h) return fail(err, err_cap, "height");
    }
    return true;
}

bool line_link_check(TextDocumentSystem* sys, LineLink link, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (sys == nullptr) return fail(err, err_cap, "null");
    U8 eol = line_link_eol(link);
    if (line_eol_units(eol) == 0xffffffffu) return fail(err, err_cap, "link eol");
    LineRopeId rope = line_link_rope(link);
    if (rope.v == 0) {
        if (link.size != 0) return fail(err, err_cap, "empty size");
        if (link.code_point_size != line_eol_units(eol)) return fail(err, err_cap, "empty units");
        if (link.pad != 0) return fail(err, err_cap, "empty gen");
        return true;
    }
    if (!segment_link_gen_ok(sys, rope.v, rope.gen)) return fail(err, err_cap, "link gen");
    if (!line_rope_check(sys, rope, err, err_cap)) return false;
    U32 size = line_rope_size(sys, rope);
    U32 units = line_rope_code_point_size(sys, rope) + line_eol_units(eol);
    if (link.size != size) return fail(err, err_cap, "link size");
    if (link.code_point_size != units) return fail(err, err_cap, "link units");
    return true;
}

static bool occupancy_ok(U8 cap, U32 count, bool is_root, char* err, U32 err_cap) {
    if (count > cap) return fail(err, err_cap, "occupancy");
    if (count == 0) return true;
    if (is_root) return true;
    if (cap == 4 && count < 2u) return fail(err, err_cap, "occupancy min");
    if (cap == 8 && count < 4u) return fail(err, err_cap, "occupancy min");
    if (cap == 16 && count < 8u) return fail(err, err_cap, "occupancy min");
    return true;
}

bool line_vec_check(TextDocumentSystem* sys, LineVecId id, bool is_root, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (sys == nullptr) return fail(err, err_cap, "null");
    if (id.v != 0 && id.gen != 0 && !segment_link_gen_ok(sys, id.v, id.gen)) return fail(err, err_cap, "vec gen");
    LineVecCheckFrame stack[kLineTreeMaxDepth * 2u];
    U32 sp = 0;
    U32 leaf_depth = 0xffffffffu;
    stack[sp++] = LineVecCheckFrame{id.v, 0, (U8)(is_root ? 1 : 0), 0, 0};
    while (sp > 0) {
        LineVecCheckFrame frame = stack[--sp];
        if (frame.depth > kLineTreeMaxDepth) return fail(err, err_cap, "depth");
        U8* body = segment_record_body(sys, frame.node);
        if (body == nullptr) return fail(err, err_cap, "node");
        SegmentRecord kind = segment_record_kind(body);
        bool leaf = kind >= SegmentRecordLineVecLeaf2 && kind <= SegmentRecordLineVecLeaf16;
        bool inner = kind >= SegmentRecordLineVecInner2 && kind <= SegmentRecordLineVecInner16;
        if (!leaf && !inner) return fail(err, err_cap, "type");
        LineVecId frame_id{};
        frame_id.v = frame.node;
        U8 cap = line_vec_cap(sys, frame_id);
        U32 count = segment_node_count(body);
        if (frame.entered == 0) {
            if (segment_record_self(body) != frame.node) return fail(err, err_cap, "self");
            if (segment_node_version(body) == 0) return fail(err, err_cap, "version");
            TextNodeHdl hdl = segment_record_hdl(sys, frame.node);
            if (text_node_hdl_is_none(hdl) || segment_node_version(body) != text_node_hdl_stamp(sys->hdls, hdl)) return fail(err, err_cap, "stamp");
            if (!occupancy_ok(cap, count, frame.is_root != 0, err, err_cap)) return false;
            if (inner && count == 1u) return fail(err, err_cap, "inner count");
        }
        if (leaf) {
            const LineLink* links = segment_line_vec_leaf_links_c(body);
            U32 units = 0;
            for (U32 i = 0; i < count; i++) {
                if (!line_link_check(sys, links[i], err, err_cap)) return false;
                units += links[i].code_point_size;
            }
            for (U32 i = count; i < cap; i++) {
                if (!line_link_is_none(links[i])) return fail(err, err_cap, "unused link");
            }
            if (units != line_vec_code_point_size(sys, frame_id)) return fail(err, err_cap, "vec units");
            if (leaf_depth == 0xffffffffu) leaf_depth = frame.depth;
            else if (frame.depth != leaf_depth) return fail(err, err_cap, "unbalanced");
            continue;
        }
        LineVecId kids[16];
        U32 n = 0;
        U32 size = 0;
        U32 units = 0;
        U32 lines = 0;
        if (!line_vec_inner_read(sys, frame_id, kids, 16, &n, &size, &units, &lines)) return fail(err, err_cap, "inner");
        const U32* raw_kids = segment_line_vec_inner_kids_c(body);
        const U32* raw_gens = segment_line_vec_inner_gens_c(body);
        for (U32 i = n; i < cap; i++) {
            if (raw_kids[i] != 0 || (raw_gens != nullptr && raw_gens[i] != 0)) return fail(err, err_cap, "unused child");
        }
        if (n == 0 && (size != 0 || units != 0 || lines != 0 || segment_line_vec_inner_height(body) != 0)) return fail(err, err_cap, "empty sums");
        U32 sum_s = 0;
        U32 sum_u = 0;
        U32 sum_l = 0;
        for (U32 i = 0; i < n; i++) {
            if (kids[i].v == 0) return fail(err, err_cap, "inner child");
            if (!segment_link_gen_ok(sys, kids[i].v, kids[i].gen)) return fail(err, err_cap, "child gen");
            sum_s += line_vec_size(sys, kids[i]);
            sum_u += line_vec_code_point_size(sys, kids[i]);
            sum_l += line_vec_lines(sys, kids[i]);
            if (sp >= kLineTreeMaxDepth * 2u) return fail(err, err_cap, "depth");
            stack[sp++] = LineVecCheckFrame{kids[i].v, frame.depth + 1u, 0, 0, 0};
        }
        if (sum_s != size) return fail(err, err_cap, "vec size");
        if (sum_u != units) return fail(err, err_cap, "vec units");
        if (sum_l != lines) return fail(err, err_cap, "vec lines");
        U32 expect_h = 0;
        if (n != 0) {
            expect_h = line_vec_height(sys, kids[0]) + 1u;
            for (U32 i = 1; i < n; i++) {
                if (line_vec_height(sys, kids[i]) + 1u != expect_h) return fail(err, err_cap, "height");
            }
        }
        if (segment_line_vec_inner_height(body) != expect_h) return fail(err, err_cap, "height");
    }
    return true;
}

bool line_tree_check(TextDocumentSystem* sys, TextNodeHdl root, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (sys == nullptr) return fail(err, err_cap, "null");
    if (text_node_hdl_is_none(root)) return true;
    LineVecId id{};
    id.v = root.v;
    id.gen = root.gen;
    if (!segment_link_gen_ok(sys, id.v, id.gen)) return fail(err, err_cap, "root gen");
    return line_vec_check(sys, id, true, err, err_cap);
}

}
