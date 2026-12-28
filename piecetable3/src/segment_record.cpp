#include "segment_record.hpp"
#include "segment_record_store.hpp"
#include "segment_pool.hpp"
#include "segment_pool_store.hpp"
#include "text_node_hdl_pool.hpp"
#include "text_node_hdl_pool_store.hpp"
#include "text_rec_store.hpp"

#include "pe/mem.hpp"
#include "line_node.hpp"

namespace piecetable3 {

static U32 read_word(const U8* p) {
    return (U32)p[0] | ((U32)p[1] << 8) | ((U32)p[2] << 16) | ((U32)p[3] << 24);
}

static void write_word(U8* p, U8 kind, U32 payload) {
    U32 w = (U32)kind | ((payload & kSelfIdMask) << 8);
    p[0] = (U8)w;
    p[1] = (U8)(w >> 8);
    p[2] = (U8)(w >> 16);
    p[3] = (U8)(w >> 24);
}

static U32 free_payload(U32 rec_bytes, bool wild) {
    U32 payload = rec_bytes & kFreeSizeMask;
    if (wild) payload |= (kRecordWildBit >> 8);
    return payload;
}

static void write_live(U8* body, U8 kind, U32 self) {
    write_word(body - kRecordHeaderBytes, kind, self);
    U32 body_bytes = segment_record_body_bytes((SegmentRecord)kind);
    write_word(body + body_bytes, kind, self);
}

U32 segment_record_body_bytes(SegmentRecord kind) {
    constexpr U32 body[16] = {
        0, 0, 0,
        kLineVecLeafBody2, kLineVecLeafBody4, kLineVecLeafBody8, kLineVecLeafBody16,
        kLineVecInnerBody2, kLineVecInnerBody4, kLineVecInnerBody8, kLineVecInnerBody16,
        kLineRopeLeafBody1, kLineRopeLeafBody2, kLineRopeLeafBody3,
        kLineRopeInnerBody2, kLineRopeInnerBody3,
    };
    if ((U8)kind > 15u) return 0;
    return body[(U8)kind];
}

bool segment_record_is_live(SegmentRecord kind) {
    return kind >= SegmentRecordLineVecLeaf2 && kind <= SegmentRecordLineRopeInner3;
}

U32 segment_node_version(const U8* body) {
    if (body == nullptr) return 0;
    return *(const U32*)(body + kNodeVersionOff);
}

void segment_node_set_version(U8* body, U32 version) {
    if (body == nullptr) return;
    *(U32*)(body + kNodeVersionOff) = version;
}

U32 segment_node_count(const U8* body) {
    if (body == nullptr) return 0;
    return *(const U32*)(body + kNodeCountOff);
}

void segment_node_set_count(U8* body, U32 count) {
    if (body == nullptr) return;
    *(U32*)(body + kNodeCountOff) = count;
}

LineLink* segment_line_vec_leaf_links(U8* body) {
    if (body == nullptr) return nullptr;
    return (LineLink*)(body + kLeafLinksOff);
}

const LineLink* segment_line_vec_leaf_links_c(const U8* body) {
    if (body == nullptr) return nullptr;
    return (const LineLink*)(body + kLeafLinksOff);
}

SliceLink* segment_line_rope_leaf_links(U8* body) {
    if (body == nullptr) return nullptr;
    return (SliceLink*)(body + kLeafLinksOff);
}

const SliceLink* segment_line_rope_leaf_links_c(const U8* body) {
    if (body == nullptr) return nullptr;
    return (const SliceLink*)(body + kLeafLinksOff);
}

U32* segment_line_vec_inner_kids(U8* body) {
    if (body == nullptr) return nullptr;
    return (U32*)(body + kVecInnerKidsOff);
}

const U32* segment_line_vec_inner_kids_c(const U8* body) {
    if (body == nullptr) return nullptr;
    return (const U32*)(body + kVecInnerKidsOff);
}

U32* segment_line_rope_inner_kids(U8* body) {
    if (body == nullptr) return nullptr;
    return (U32*)(body + kRopeInnerKidsOff);
}

const U32* segment_line_rope_inner_kids_c(const U8* body) {
    if (body == nullptr) return nullptr;
    return (const U32*)(body + kRopeInnerKidsOff);
}

static U8 inner_cap_from_kind(SegmentRecord kind) {
    if (kind == SegmentRecordLineVecInner2 || kind == SegmentRecordLineRopeInner2) return 2;
    if (kind == SegmentRecordLineRopeInner3) return 3;
    if (kind == SegmentRecordLineVecInner4) return 4;
    if (kind == SegmentRecordLineVecInner8) return 8;
    if (kind == SegmentRecordLineVecInner16) return 16;
    return 0;
}

U32* segment_line_vec_inner_gens(U8* body) {
    if (body == nullptr) return nullptr;
    U8 cap = inner_cap_from_kind(segment_record_kind(body));
    if (cap == 0) return nullptr;
    return segment_line_vec_inner_kids(body) + cap;
}

const U32* segment_line_vec_inner_gens_c(const U8* body) {
    if (body == nullptr) return nullptr;
    U8 cap = inner_cap_from_kind(segment_record_kind(body));
    if (cap == 0) return nullptr;
    return segment_line_vec_inner_kids_c(body) + cap;
}

U32* segment_line_rope_inner_gens(U8* body) {
    if (body == nullptr) return nullptr;
    U8 cap = inner_cap_from_kind(segment_record_kind(body));
    if (cap == 0) return nullptr;
    return segment_line_rope_inner_kids(body) + cap;
}

const U32* segment_line_rope_inner_gens_c(const U8* body) {
    if (body == nullptr) return nullptr;
    U8 cap = inner_cap_from_kind(segment_record_kind(body));
    if (cap == 0) return nullptr;
    return segment_line_rope_inner_kids_c(body) + cap;
}

U32 segment_live_node_gen(TextDocumentSystem* sys, U32 self) {
    TextNodeHdl hdl = segment_record_hdl(sys, self);
    return text_node_hdl_is_none(hdl) ? 0 : hdl.gen;
}

bool segment_link_gen_ok(TextDocumentSystem* sys, U32 self, U32 gen) {
    if (self == 0) return gen == 0;
    return gen != 0 && gen == segment_live_node_gen(sys, self);
}

U32 segment_line_vec_inner_size(const U8* body) {
    if (body == nullptr) return 0;
    return *(const U32*)(body + kVecInnerSizeOff);
}

U32 segment_line_vec_inner_code_point_size(const U8* body) {
    if (body == nullptr) return 0;
    return *(const U32*)(body + kVecInnerCodePointSizeOff);
}

U32 segment_line_vec_inner_lines(const U8* body) {
    if (body == nullptr) return 0;
    return *(const U32*)(body + kVecInnerLinesOff);
}

U32 segment_line_vec_inner_height(const U8* body) {
    if (body == nullptr) return 0;
    return *(const U32*)(body + kVecInnerHeightOff);
}

U32 segment_line_rope_inner_size(const U8* body) {
    if (body == nullptr) return 0;
    return *(const U32*)(body + kRopeInnerSizeOff);
}

U32 segment_line_rope_inner_code_point_size(const U8* body) {
    if (body == nullptr) return 0;
    return *(const U32*)(body + kRopeInnerCodePointSizeOff);
}

U32 segment_line_rope_inner_height(const U8* body) {
    if (body == nullptr) return 0;
    return *(const U32*)(body + kRopeInnerHeightOff);
}

void segment_line_vec_inner_set_sums(U8* body, U32 size, U32 code_point_size, U32 lines) {
    if (body == nullptr) return;
    *(U32*)(body + kVecInnerSizeOff) = size;
    *(U32*)(body + kVecInnerCodePointSizeOff) = code_point_size;
    *(U32*)(body + kVecInnerLinesOff) = lines;
}

void segment_line_vec_inner_set_height(U8* body, U32 height) {
    if (body == nullptr) return;
    *(U32*)(body + kVecInnerHeightOff) = height;
}

void segment_line_rope_inner_set_sums(U8* body, U32 size, U32 code_point_size) {
    if (body == nullptr) return;
    *(U32*)(body + kRopeInnerSizeOff) = size;
    *(U32*)(body + kRopeInnerCodePointSizeOff) = code_point_size;
}

void segment_line_rope_inner_set_height(U8* body, U32 height) {
    if (body == nullptr) return;
    *(U32*)(body + kRopeInnerHeightOff) = height;
}

static U32 stored_node_height(TextDocumentSystem* sys, U32 self) {
    if (self == 0) return 0;
    U8* body = segment_record_body(sys, self);
    if (body == nullptr) return 0;
    SegmentRecord kind = segment_record_kind(body);
    if (kind >= SegmentRecordLineVecInner2 && kind <= SegmentRecordLineVecInner16) return segment_line_vec_inner_height(body);
    if (kind == SegmentRecordLineRopeInner2 || kind == SegmentRecordLineRopeInner3) return segment_line_rope_inner_height(body);
    return 0;
}

static U32 vec_kids_height(TextDocumentSystem* sys, const LineVecId* kids, U32 count) {
    if (count == 0 || kids == nullptr) return 0;
    U32 height = 0;
    for (U32 i = 0; i < count; i++) {
        U32 child = stored_node_height(sys, kids[i].v);
        if (child > height) height = child;
    }
    return height + 1u;
}

static U32 rope_kids_height(TextDocumentSystem* sys, const LineRopeId* kids, U32 count) {
    if (count == 0 || kids == nullptr) return 0;
    U32 height = 0;
    for (U32 i = 0; i < count; i++) {
        U32 child = stored_node_height(sys, kids[i].v);
        if (child > height) height = child;
    }
    return height + 1u;
}

bool segment_header_is_wild(const U8* rec) {
    if (rec == nullptr) return false;
    U32 w = read_word(rec);
    return (U8)(w & 0xffu) == SegmentRecordFree && (w & kRecordWildBit) != 0;
}

SegmentRecord segment_header_kind(const U8* rec) {
    if (rec == nullptr) return SegmentRecordNone;
    return (SegmentRecord)rec[0];
}

bool segment_record_is_wild(const U8* body) {
    if (body == nullptr) return false;
    return segment_header_is_wild(body - kRecordHeaderBytes);
}

SegmentRecord segment_record_kind(const U8* body) {
    if (body == nullptr) return SegmentRecordNone;
    return segment_header_kind(body - kRecordHeaderBytes);
}

U32 segment_header_bytes(const U8* rec) {
    if (rec == nullptr) return 0;
    SegmentRecord kind = segment_header_kind(rec);
    if (kind == SegmentRecordFree) return (read_word(rec) >> 8) & kFreeSizeMask;
    U32 body = segment_record_body_bytes(kind);
    if (body == 0) return 0;
    return body + kRecordOverhead;
}

U32 segment_record_self(const U8* body) {
    if (body == nullptr) return 0;
    U32 payload = read_word(body - kRecordHeaderBytes) >> 8;
    if (body[-4] == SegmentRecordFree) return payload & kFreeSizeMask;
    return payload;
}

U32 segment_record_bytes(const U8* body) {
    if (body == nullptr) return 0;
    SegmentRecord kind = segment_record_kind(body);
    if (kind == SegmentRecordFree) return segment_record_self(body);
    U32 body_bytes = segment_record_body_bytes(kind);
    if (body_bytes == 0) return 0;
    return body_bytes + kRecordOverhead;
}

LineLink line_link_none() {
    LineLink link{};
    return link;
}

LineLink line_link_make(U8 eol, LineRopeId rope, U32 size, U32 code_point_size) {
    LineLink link{};
    link.pack = ((U32)eol & 3u) | ((rope.v & kSelfIdMask) << 2);
    link.size = size;
    link.code_point_size = code_point_size;
    link.pad = rope.v == 0 ? 0 : rope.gen;
    return link;
}

U8 line_link_eol(LineLink link) {
    return (U8)(link.pack & 3u);
}

LineRopeId line_link_rope(LineLink link) {
    LineRopeId id{};
    id.v = (link.pack >> 2) & kSelfIdMask;
    id.gen = id.v == 0 ? 0 : link.pad;
    return id;
}

U32 line_link_size(LineLink link) {
    return link.size;
}

U32 line_link_code_point_size(LineLink link) {
    return link.code_point_size;
}

bool line_link_is_none(LineLink link) {
    return link.pack == 0 && link.size == 0 && link.code_point_size == 0 && link.pad == 0;
}

void free_seg_block_init(U8* body, U32 rec_bytes) {
    if (body == nullptr || rec_bytes < kMinRecordBytes) return;
    write_word(body - kRecordHeaderBytes, SegmentRecordFree, free_payload(rec_bytes, false));
    write_word(body - kRecordHeaderBytes + rec_bytes - kRecordFooterBytes, SegmentRecordFree, free_payload(rec_bytes, false));
}

void free_seg_block_fini(U8* body) {
    if (body == nullptr) return;
    write_word(body - kRecordHeaderBytes, SegmentRecordNone, 0);
}

U32 free_seg_block_bytes(const U8* body) {
    if (body == nullptr || segment_record_kind(body) != SegmentRecordFree || segment_record_is_wild(body)) return 0;
    return segment_record_self(body);
}

void wild_seg_block_init(U8* body, U32 rec_bytes) {
    if (body == nullptr || rec_bytes < kMinWildBytes) return;
    write_word(body - kRecordHeaderBytes, SegmentRecordFree, free_payload(rec_bytes, true));
}

void wild_seg_block_fini(U8* body) {
    if (body == nullptr) return;
    write_word(body - kRecordHeaderBytes, SegmentRecordNone, 0);
}

U32 wild_seg_block_bytes(const U8* body) {
    if (body == nullptr || !segment_record_is_wild(body)) return 0;
    return segment_record_self(body);
}

U8* segment_record_body(TextDocumentSystem* sys, U32 self) {
    if (sys == nullptr || sys->hdls == nullptr || self == 0) return nullptr;
    TextNodeHdl hdl = text_node_hdl_from_slot(sys->hdls, self);
    if (text_node_hdl_is_none(hdl)) return nullptr;
    return segment_at(sys, text_node_hdl_segment(sys->hdls, hdl), text_node_hdl_offset(sys->hdls, hdl));
}

TextNodeHdl segment_record_hdl(TextDocumentSystem* sys, U32 self) {
    if (sys == nullptr || sys->hdls == nullptr) return text_node_hdl_none();
    return text_node_hdl_from_slot(sys->hdls, self);
}

static U8 leaf_kind_for_cap(U8 cap, bool rope) {
    if (rope) {
        if (cap == 1) return SegmentRecordSealedLine;
        if (cap == 2) return SegmentRecordLineRopeLeaf2;
        if (cap == 3) return SegmentRecordLineRopeLeaf3;
        return SegmentRecordNone;
    }
    if (cap == 2) return SegmentRecordLineVecLeaf2;
    if (cap == 4) return SegmentRecordLineVecLeaf4;
    if (cap == 8) return SegmentRecordLineVecLeaf8;
    if (cap == 16) return SegmentRecordLineVecLeaf16;
    return SegmentRecordNone;
}

static U8 inner_kind_for_cap(U8 cap, bool rope) {
    if (rope) {
        if (cap == 2) return SegmentRecordLineRopeInner2;
        if (cap == 3) return SegmentRecordLineRopeInner3;
        return SegmentRecordNone;
    }
    if (cap == 2) return SegmentRecordLineVecInner2;
    if (cap == 4) return SegmentRecordLineVecInner4;
    if (cap == 8) return SegmentRecordLineVecInner8;
    if (cap == 16) return SegmentRecordLineVecInner16;
    return SegmentRecordNone;
}

static U8 cap_of_kind(SegmentRecord kind) {
    constexpr U8 caps[16] = {0, 0, 0, 2, 4, 8, 16, 2, 4, 8, 16, 1, 2, 3, 2, 3};
    if ((U8)kind > 15u) return 0;
    return caps[(U8)kind];
}

static bool create_live(TextDocumentSystem* sys, U8 kind, U32* self, U8** body) {
    if (sys == nullptr || kind == SegmentRecordNone) return false;
    U32 rec_bytes = segment_record_body_bytes((SegmentRecord)kind) + kRecordOverhead;
    SegmentId seg{};
    U32 off = 0;
    if (!segment_alloc_record(sys, rec_bytes, &seg, &off)) return false;
    TextNodeHdl hdl = text_node_hdl_alloc(sys, seg, off);
    if (text_node_hdl_is_none(hdl)) {
        segment_release_record(sys, seg, off);
        return false;
    }
    U8* raw = segment_at(sys, seg, off);
    if (raw == nullptr) return false;
    pe::mem_set(raw, 0, segment_record_body_bytes((SegmentRecord)kind));
    write_live(raw, kind, hdl.v);
    U32 version = sys->write_version == 0 ? 1u : sys->write_version;
    segment_node_set_version(raw, version);
    text_node_hdl_set_stamp(sys->hdls, hdl, version);
    text_gc_on_alloc(sys, hdl.v);
    *self = hdl.v;
    *body = raw;
    return true;
}

void line_vec_leaf_init(U8* body, U32 self, U8 cap) {
    U8 kind = leaf_kind_for_cap(cap, false);
    if (body == nullptr || kind == SegmentRecordNone) return;
    pe::mem_set(body, 0, segment_record_body_bytes((SegmentRecord)kind));
    write_live(body, kind, self);
    segment_node_set_version(body, 1);
}

void line_vec_leaf_fini(U8* body) {
    if (body == nullptr) return;
    write_word(body - kRecordHeaderBytes, SegmentRecordNone, 0);
}

void line_vec_inner_init(U8* body, U32 self, U8 cap) {
    U8 kind = inner_kind_for_cap(cap, false);
    if (body == nullptr || kind == SegmentRecordNone) return;
    pe::mem_set(body, 0, segment_record_body_bytes((SegmentRecord)kind));
    write_live(body, kind, self);
    segment_node_set_version(body, 1);
}

void line_vec_inner_fini(U8* body) {
    if (body == nullptr) return;
    write_word(body - kRecordHeaderBytes, SegmentRecordNone, 0);
}

void line_rope_leaf_init(U8* body, U32 self, U8 cap) {
    U8 kind = leaf_kind_for_cap(cap, true);
    if (body == nullptr || kind == SegmentRecordNone) return;
    pe::mem_set(body, 0, segment_record_body_bytes((SegmentRecord)kind));
    write_live(body, kind, self);
    segment_node_set_version(body, 1);
}

void line_rope_leaf_fini(U8* body) {
    if (body == nullptr) return;
    write_word(body - kRecordHeaderBytes, SegmentRecordNone, 0);
}

void line_rope_inner_init(U8* body, U32 self, U8 cap) {
    U8 kind = inner_kind_for_cap(cap, true);
    if (body == nullptr || kind == SegmentRecordNone) return;
    pe::mem_set(body, 0, segment_record_body_bytes((SegmentRecord)kind));
    write_live(body, kind, self);
    segment_node_set_version(body, 1);
}

void line_rope_inner_fini(U8* body) {
    if (body == nullptr) return;
    write_word(body - kRecordHeaderBytes, SegmentRecordNone, 0);
}

LineVecId line_vec_leaf_create(TextDocumentSystem* sys, U8 cap, const LineLink* links, U32 count) {
    LineVecId none{};
    U8 kind = leaf_kind_for_cap(cap, false);
    if (kind == SegmentRecordNone || count > cap) return none;
    if (count != 0 && links == nullptr) return none;
    U32 self = 0;
    U8* body = nullptr;
    if (!create_live(sys, kind, &self, &body)) return none;
    segment_node_set_count(body, count);
    LineLink* slot = segment_line_vec_leaf_links(body);
    for (U32 i = 0; i < count; i++) {
        slot[i] = links[i];
        LineRopeId rope = line_link_rope(slot[i]);
        if (rope.v != 0) {
            slot[i].pad = segment_live_node_gen(sys, rope.v);
            text_gc_write_barrier(sys, self, rope.v);
        }
    }
    none.v = self;
    none.gen = segment_live_node_gen(sys, self);
    return none;
}

static U32 write_stamp(TextDocumentSystem* sys) {
    return sys->write_version == 0 ? 1u : sys->write_version;
}

static bool relocate_live(TextDocumentSystem* sys, U32 self, U8 kind, U8** body) {
    if (sys == nullptr || body == nullptr || kind == SegmentRecordNone) return false;
    TextNodeHdl hdl = segment_record_hdl(sys, self);
    if (text_node_hdl_is_none(hdl)) return false;
    SegmentId old_seg = text_node_hdl_segment(sys->hdls, hdl);
    U32 old_off = text_node_hdl_offset(sys->hdls, hdl);
    U32 rec_bytes = segment_record_body_bytes((SegmentRecord)kind) + kRecordOverhead;
    SegmentId seg{};
    U32 off = 0;
    if (!segment_alloc_record(sys, rec_bytes, &seg, &off)) return false;
    U8* dst = segment_at(sys, seg, off);
    if (dst == nullptr) {
        segment_release_record(sys, seg, off);
        return false;
    }
    pe::mem_set(dst, 0, segment_record_body_bytes((SegmentRecord)kind));
    write_live(dst, kind, self);
    U32 version = write_stamp(sys);
    segment_node_set_version(dst, version);
    if (!text_node_hdl_move(sys->hdls, hdl, seg, off)) {
        segment_release_record(sys, seg, off);
        return false;
    }
    text_node_hdl_set_stamp(sys->hdls, hdl, version);
    segment_release_record(sys, old_seg, old_off);
    *body = dst;
    return true;
}

bool line_vec_leaf_rewrite(TextDocumentSystem* sys, LineVecId id, U8 cap, const LineLink* links, U32 count) {
    U8 kind = leaf_kind_for_cap(cap, false);
    if (sys == nullptr || kind == SegmentRecordNone || count > cap) return false;
    if (count != 0 && links == nullptr) return false;
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return false;
    SegmentRecord have = segment_record_kind(body);
    if (have < SegmentRecordLineVecLeaf2 || have > SegmentRecordLineVecLeaf16) return false;
    LineLink copy[16];
    for (U32 i = 0; i < count; i++) copy[i] = links[i];
    if (have != (SegmentRecord)kind && !relocate_live(sys, id.v, kind, &body)) return false;
    segment_node_set_count(body, count);
    segment_node_set_version(body, write_stamp(sys));
    text_node_hdl_set_stamp(sys->hdls, segment_record_hdl(sys, id.v), write_stamp(sys));
    LineLink* slot = segment_line_vec_leaf_links(body);
    U8 got_cap = cap_of_kind((SegmentRecord)kind);
    for (U32 i = 0; i < count; i++) {
        slot[i] = copy[i];
        LineRopeId rope = line_link_rope(slot[i]);
        if (rope.v != 0) {
            slot[i].pad = segment_live_node_gen(sys, rope.v);
            text_gc_write_barrier(sys, id.v, rope.v);
        }
    }
    for (U32 i = count; i < got_cap; i++) slot[i] = line_link_none();
    return true;
}

bool line_vec_leaf_read(TextDocumentSystem* sys, LineVecId id, LineLink* links, U32 cap, U32* count) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr || count == nullptr) return false;
    SegmentRecord kind = segment_record_kind(body);
    if (kind < SegmentRecordLineVecLeaf2 || kind > SegmentRecordLineVecLeaf16) return false;
    U8 got_cap = cap_of_kind(kind);
    U32 n = segment_node_count(body);
    if (n > got_cap || n > cap) return false;
    if (n != 0 && links == nullptr) return false;
    const LineLink* slot = segment_line_vec_leaf_links_c(body);
    for (U32 i = 0; i < n; i++) links[i] = slot[i];
    *count = n;
    return true;
}

LineVecId line_vec_inner_create(TextDocumentSystem* sys, U8 cap, const LineVecId* kids, U32 count, U32 size, U32 code_point_size, U32 lines) {
    LineVecId none{};
    U8 kind = inner_kind_for_cap(cap, false);
    if (kind == SegmentRecordNone || count > cap) return none;
    if (count != 0 && kids == nullptr) return none;
    U32 self = 0;
    U8* body = nullptr;
    if (!create_live(sys, kind, &self, &body)) return none;
    segment_node_set_count(body, count);
    segment_line_vec_inner_set_sums(body, size, code_point_size, lines);
    segment_line_vec_inner_set_height(body, vec_kids_height(sys, kids, count));
    U32* slot = segment_line_vec_inner_kids(body);
    U32* gens = segment_line_vec_inner_gens(body);
    for (U32 i = 0; i < count; i++) {
        slot[i] = kids[i].v;
        gens[i] = segment_live_node_gen(sys, kids[i].v);
        text_gc_write_barrier(sys, self, kids[i].v);
    }
    none.v = self;
    none.gen = segment_live_node_gen(sys, self);
    return none;
}

bool line_vec_inner_rewrite(TextDocumentSystem* sys, LineVecId id, U8 cap, const LineVecId* kids, U32 count, U32 size, U32 code_point_size, U32 lines) {
    U8 kind = inner_kind_for_cap(cap, false);
    if (sys == nullptr || kind == SegmentRecordNone || count > cap) return false;
    if (count != 0 && kids == nullptr) return false;
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return false;
    SegmentRecord have = segment_record_kind(body);
    if (have < SegmentRecordLineVecInner2 || have > SegmentRecordLineVecInner16) return false;
    LineVecId copy[16];
    for (U32 i = 0; i < count; i++) copy[i] = kids[i];
    if (have != (SegmentRecord)kind && !relocate_live(sys, id.v, kind, &body)) return false;
    segment_node_set_count(body, count);
    segment_node_set_version(body, write_stamp(sys));
    text_node_hdl_set_stamp(sys->hdls, segment_record_hdl(sys, id.v), write_stamp(sys));
    segment_line_vec_inner_set_sums(body, size, code_point_size, lines);
    segment_line_vec_inner_set_height(body, vec_kids_height(sys, copy, count));
    U32* slot = segment_line_vec_inner_kids(body);
    U32* gens = segment_line_vec_inner_gens(body);
    U8 got_cap = cap_of_kind((SegmentRecord)kind);
    for (U32 i = 0; i < count; i++) {
        slot[i] = copy[i].v;
        gens[i] = segment_live_node_gen(sys, copy[i].v);
        text_gc_write_barrier(sys, id.v, copy[i].v);
    }
    for (U32 i = count; i < got_cap; i++) {
        slot[i] = 0;
        gens[i] = 0;
    }
    return true;
}

bool line_vec_inner_read(TextDocumentSystem* sys, LineVecId id, LineVecId* kids, U32 cap, U32* count, U32* size, U32* code_point_size, U32* lines) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr || count == nullptr) return false;
    SegmentRecord kind = segment_record_kind(body);
    if (kind < SegmentRecordLineVecInner2 || kind > SegmentRecordLineVecInner16) return false;
    U8 got_cap = cap_of_kind(kind);
    U32 n = segment_node_count(body);
    if (n > got_cap || n > cap) return false;
    if (n != 0 && kids == nullptr) return false;
    const U32* slot = segment_line_vec_inner_kids_c(body);
    const U32* gens = segment_line_vec_inner_gens_c(body);
    for (U32 i = 0; i < n; i++) {
        kids[i].v = slot[i];
        kids[i].gen = gens == nullptr ? 0 : gens[i];
    }
    *count = n;
    if (size != nullptr) *size = segment_line_vec_inner_size(body);
    if (code_point_size != nullptr) *code_point_size = segment_line_vec_inner_code_point_size(body);
    if (lines != nullptr) *lines = segment_line_vec_inner_lines(body);
    return true;
}

LineRopeId line_rope_leaf_create(TextDocumentSystem* sys, U8 cap, const SliceLink* links, U32 count) {
    LineRopeId none{};
    U8 kind = leaf_kind_for_cap(cap, true);
    if (kind == SegmentRecordNone || count > cap) return none;
    if (count != 0 && links == nullptr) return none;
    U32 self = 0;
    U8* body = nullptr;
    if (!create_live(sys, kind, &self, &body)) return none;
    segment_node_set_count(body, count);
    SliceLink* slot = segment_line_rope_leaf_links(body);
    for (U32 i = 0; i < count; i++) {
        slot[i] = links[i];
        if (slot[i].size != 0) {
            U32 measured = 0;
            if (slice_measure(sys, slot[i].rec, slot[i].off, slot[i].size, &measured)) slot[i].code_point_size = measured;
        } else {
            slot[i].code_point_size = 0;
        }
    }
    none.v = self;
    none.gen = segment_live_node_gen(sys, self);
    return none;
}

bool line_rope_leaf_rewrite(TextDocumentSystem* sys, LineRopeId id, U8 cap, const SliceLink* links, U32 count) {
    U8 kind = leaf_kind_for_cap(cap, true);
    if (sys == nullptr || kind == SegmentRecordNone || count > cap) return false;
    if (count != 0 && links == nullptr) return false;
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return false;
    SegmentRecord have = segment_record_kind(body);
    if (have < SegmentRecordSealedLine || have > SegmentRecordLineRopeLeaf3) return false;
    SliceLink copy[3];
    for (U32 i = 0; i < count; i++) copy[i] = links[i];
    if (have != (SegmentRecord)kind && !relocate_live(sys, id.v, kind, &body)) return false;
    segment_node_set_count(body, count);
    segment_node_set_version(body, write_stamp(sys));
    text_node_hdl_set_stamp(sys->hdls, segment_record_hdl(sys, id.v), write_stamp(sys));
    SliceLink* slot = segment_line_rope_leaf_links(body);
    U8 got_cap = cap_of_kind((SegmentRecord)kind);
    for (U32 i = 0; i < count; i++) {
        slot[i] = copy[i];
        if (slot[i].size != 0) {
            U32 measured = 0;
            if (slice_measure(sys, slot[i].rec, slot[i].off, slot[i].size, &measured)) slot[i].code_point_size = measured;
        } else {
            slot[i].code_point_size = 0;
        }
    }
    for (U32 i = count; i < got_cap; i++) slot[i] = SliceLink{};
    return true;
}

bool line_rope_leaf_read(TextDocumentSystem* sys, LineRopeId id, SliceLink* links, U32 cap, U32* count) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr || count == nullptr) return false;
    SegmentRecord kind = segment_record_kind(body);
    if (kind < SegmentRecordSealedLine || kind > SegmentRecordLineRopeLeaf3) return false;
    U8 got_cap = cap_of_kind(kind);
    U32 n = segment_node_count(body);
    if (n > got_cap || n > cap) return false;
    if (n != 0 && links == nullptr) return false;
    const SliceLink* slot = segment_line_rope_leaf_links_c(body);
    for (U32 i = 0; i < n; i++) links[i] = slot[i];
    *count = n;
    return true;
}

LineRopeId line_rope_inner_create(TextDocumentSystem* sys, U8 cap, const LineRopeId* kids, U32 count, U32 size, U32 code_point_size) {
    LineRopeId none{};
    U8 kind = inner_kind_for_cap(cap, true);
    if (kind == SegmentRecordNone || count > cap) return none;
    if (count != 0 && kids == nullptr) return none;
    U32 self = 0;
    U8* body = nullptr;
    if (!create_live(sys, kind, &self, &body)) return none;
    segment_node_set_count(body, count);
    segment_line_rope_inner_set_sums(body, size, code_point_size);
    segment_line_rope_inner_set_height(body, rope_kids_height(sys, kids, count));
    U32* slot = segment_line_rope_inner_kids(body);
    U32* gens = segment_line_rope_inner_gens(body);
    for (U32 i = 0; i < count; i++) {
        slot[i] = kids[i].v;
        gens[i] = segment_live_node_gen(sys, kids[i].v);
        text_gc_write_barrier(sys, self, kids[i].v);
    }
    none.v = self;
    none.gen = segment_live_node_gen(sys, self);
    return none;
}

bool line_rope_inner_rewrite(TextDocumentSystem* sys, LineRopeId id, U8 cap, const LineRopeId* kids, U32 count, U32 size, U32 code_point_size) {
    U8 kind = inner_kind_for_cap(cap, true);
    if (sys == nullptr || kind == SegmentRecordNone || count > cap) return false;
    if (count != 0 && kids == nullptr) return false;
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr) return false;
    SegmentRecord have = segment_record_kind(body);
    if (have != SegmentRecordLineRopeInner2 && have != SegmentRecordLineRopeInner3) return false;
    LineRopeId copy[3];
    for (U32 i = 0; i < count; i++) copy[i] = kids[i];
    if (have != (SegmentRecord)kind && !relocate_live(sys, id.v, kind, &body)) return false;
    segment_node_set_count(body, count);
    segment_node_set_version(body, write_stamp(sys));
    text_node_hdl_set_stamp(sys->hdls, segment_record_hdl(sys, id.v), write_stamp(sys));
    segment_line_rope_inner_set_sums(body, size, code_point_size);
    segment_line_rope_inner_set_height(body, rope_kids_height(sys, copy, count));
    U32* slot = segment_line_rope_inner_kids(body);
    U32* gens = segment_line_rope_inner_gens(body);
    U8 got_cap = cap_of_kind((SegmentRecord)kind);
    for (U32 i = 0; i < count; i++) {
        slot[i] = copy[i].v;
        gens[i] = segment_live_node_gen(sys, copy[i].v);
        text_gc_write_barrier(sys, id.v, copy[i].v);
    }
    for (U32 i = count; i < got_cap; i++) {
        slot[i] = 0;
        gens[i] = 0;
    }
    return true;
}

bool line_rope_inner_read(TextDocumentSystem* sys, LineRopeId id, LineRopeId* kids, U32 cap, U32* count, U32* size, U32* code_point_size) {
    U8* body = segment_record_body(sys, id.v);
    if (body == nullptr || count == nullptr) return false;
    SegmentRecord kind = segment_record_kind(body);
    if (kind != SegmentRecordLineRopeInner2 && kind != SegmentRecordLineRopeInner3) return false;
    U8 got_cap = cap_of_kind(kind);
    U32 n = segment_node_count(body);
    if (n > got_cap || n > cap) return false;
    if (n != 0 && kids == nullptr) return false;
    const U32* slot = segment_line_rope_inner_kids_c(body);
    const U32* gens = segment_line_rope_inner_gens_c(body);
    for (U32 i = 0; i < n; i++) {
        kids[i].v = slot[i];
        kids[i].gen = gens == nullptr ? 0 : gens[i];
    }
    *count = n;
    if (size != nullptr) *size = segment_line_rope_inner_size(body);
    if (code_point_size != nullptr) *code_point_size = segment_line_rope_inner_code_point_size(body);
    return true;
}

bool segment_live_delete(TextDocumentSystem* sys, U32 self) {
    if (sys == nullptr || sys->hdls == nullptr || self == 0) return false;
    TextNodeHdl hdl = text_node_hdl_from_slot(sys->hdls, self);
    if (text_node_hdl_is_none(hdl)) return false;
    SegmentId seg = text_node_hdl_segment(sys->hdls, hdl);
    U32 off = text_node_hdl_offset(sys->hdls, hdl);
    if (!segment_release_record(sys, seg, off)) return false;
    text_gc_on_free(sys, self);
    return text_node_hdl_free(sys->hdls, hdl);
}

bool line_vec_leaf_delete(TextDocumentSystem* sys, LineVecId id) {
    return segment_live_delete(sys, id.v);
}

bool line_vec_inner_delete(TextDocumentSystem* sys, LineVecId id) {
    return segment_live_delete(sys, id.v);
}

bool line_rope_leaf_delete(TextDocumentSystem* sys, LineRopeId id) {
    return segment_live_delete(sys, id.v);
}

bool line_rope_inner_delete(TextDocumentSystem* sys, LineRopeId id) {
    return segment_live_delete(sys, id.v);
}

}
