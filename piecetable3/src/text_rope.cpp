#include "text_rope.hpp"
#include "text_rec_store.hpp"
#include "text_rope_store.hpp"
#include "segment_pool.hpp"
#include "segment_record.hpp"
#include "segment_record_store.hpp"
#include "text_node_hdl_pool.hpp"

#include "pe/mem.hpp"

namespace piecetable3 {

static bool rope_rebalance(TextDocumentSystem* sys, TextRopeRec* rec);
static bool rope_delete_span(TextDocumentSystem* sys, TextRopeRec* rec, U32 off, U32 end, FramePath* start_frames, FramePath* end_frames);
static bool descend_offset(TextDocumentSystem* sys, TextNodeHdl root, U32 off, TextRopePath* path, TextNodeHdl* leaf, U32* local, U32* base);
static TextNodeHdl leaf_prefix(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl leaf, U32 keep);
static TextNodeHdl leaf_suffix(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl leaf, U32 skip);
static void replace_path_leaf(TextDocumentSystem* sys, TextRopeRec* rec, TextRopePath* path, TextNodeHdl leaf);

static_assert(sizeof(TextLink) == 24, "TextLink");
static_assert(sizeof(SliceLink) == 24, "SliceLink");

static TextRopeRec* rope_recs(TextRopeTable* table) {
    return (TextRopeRec*)table->arena->ptr;
}

static const TextRopeRec* rope_recs(const TextRopeTable* table) {
    return (const TextRopeRec*)table->arena->ptr;
}

static TextRopeVer* rope_vers(TextRopeVerTable* table) {
    return (TextRopeVer*)table->arena->ptr;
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

static bool rope_table_grow(TextRopeTable* table, U32 need) {
    if (need <= table->cap) return true;
    U64 need_bytes = (U64)need * sizeof(TextRopeRec);
    if (need_bytes <= table->arena->cap) {
        table->cap = (U32)(table->arena->cap / sizeof(TextRopeRec));
        table->arena->used = table->arena->cap;
        return true;
    }
    U64 extent = text_rope_default_extent();
    U64 target = 0;
    if (!text_store_grow_target(table->arena->cap, need_bytes, extent, &target)) return false;
    U64 old = table->arena->cap;
    if (!text_store_probe_alloc(target - old)) return false;
    if (pe::ecs_arena_resize(table->arena, target) != pe::Status::Ok) return false;
    table->arena->used = table->arena->cap;
    if (!text_store_commit_pages(table->arena->ptr, old, table->arena->cap - old)) return false;
    table->cap = (U32)(table->arena->cap / sizeof(TextRopeRec));
    return true;
}

static bool rope_ver_table_grow(TextRopeVerTable* table, U32 need) {
    if (need <= table->cap) return true;
    U64 need_bytes = (U64)need * sizeof(TextRopeVer);
    if (need_bytes <= table->arena->cap) {
        table->cap = (U32)(table->arena->cap / sizeof(TextRopeVer));
        table->arena->used = table->arena->cap;
        return true;
    }
    U64 extent = text_rope_ver_default_extent();
    U64 target = 0;
    if (!text_store_grow_target(table->arena->cap, need_bytes, extent, &target)) return false;
    U64 old = table->arena->cap;
    if (!text_store_probe_alloc(target - old)) return false;
    if (pe::ecs_arena_resize(table->arena, target) != pe::Status::Ok) return false;
    table->arena->used = table->arena->cap;
    if (!text_store_commit_pages(table->arena->ptr, old, table->arena->cap - old)) return false;
    table->cap = (U32)(table->arena->cap / sizeof(TextRopeVer));
    return true;
}

bool text_rope_table_init(TextRopeTable* table, pe::EcsArena* arena) {
    if (table == nullptr || arena == nullptr || arena->ptr == nullptr) return false;
    table->arena = arena;
    table->cap = 0;
    table->used = 0;
    table->free = 0;
    table->slots = 0;
    table->free_head = text_rope_none_index();
    if (!rope_table_grow(table, 1)) return false;
    table->slots = 1;
    TextRopeRec* rec = &rope_recs(table)[0];
    pe::mem_set(rec, 0, sizeof(TextRopeRec));
    rec->next_free = text_rope_none_index();
    rec->ver_head = text_rope_none_index();
    return true;
}

bool text_rope_ver_table_init(TextRopeVerTable* table, pe::EcsArena* arena) {
    if (table == nullptr || arena == nullptr || arena->ptr == nullptr) return false;
    table->arena = arena;
    table->cap = 0;
    table->used = 0;
    table->free = 0;
    table->slots = 0;
    table->free_head = text_rope_none_index();
    if (!rope_ver_table_grow(table, 1)) return false;
    table->slots = 1;
    TextRopeVer* rec = &rope_vers(table)[0];
    pe::mem_set(rec, 0, sizeof(TextRopeVer));
    rec->next_free = text_rope_none_index();
    rec->prev = text_rope_none_index();
    rec->next = text_rope_none_index();
    return true;
}

static U32 rope_slot_alloc(TextRopeTable* table) {
    if (table->free_head != text_rope_none_index()) {
        U32 id = table->free_head;
        table->free_head = rope_recs(table)[id].next_free;
        table->free -= 1u;
        rope_recs(table)[id].next_free = text_rope_none_index();
        return id;
    }
    if (!rope_table_grow(table, table->slots + 1u)) return text_rope_none_index();
    U32 id = table->slots;
    table->slots += 1u;
    rope_recs(table)[id].gen = 1;
    return id;
}

static void rope_slot_free(TextRopeTable* table, U32 id) {
    TextRopeRec* rec = &rope_recs(table)[id];
    U32 gen = rec->gen + 1u;
    pe::mem_set(rec, 0, sizeof(TextRopeRec));
    rec->gen = gen;
    rec->next_free = text_rope_none_index();
    rec->ver_head = text_rope_none_index();
    if (rec->gen == 0) return;
    rec->next_free = table->free_head;
    table->free_head = id;
    table->free += 1u;
}

static U32 rope_ver_slot_alloc(TextRopeVerTable* table) {
    if (table->free_head != text_rope_none_index()) {
        U32 id = table->free_head;
        table->free_head = rope_vers(table)[id].next_free;
        table->free -= 1u;
        rope_vers(table)[id].next_free = text_rope_none_index();
        return id;
    }
    if (!rope_ver_table_grow(table, table->slots + 1u)) return text_rope_none_index();
    U32 id = table->slots;
    table->slots += 1u;
    rope_vers(table)[id].gen = 1;
    return id;
}

static void rope_ver_slot_free(TextRopeVerTable* table, U32 id) {
    TextRopeVer* rec = &rope_vers(table)[id];
    U32 gen = rec->gen + 1u;
    pe::mem_set(rec, 0, sizeof(TextRopeVer));
    rec->gen = gen;
    rec->next_free = text_rope_none_index();
    rec->prev = text_rope_none_index();
    rec->next = text_rope_none_index();
    if (rec->gen == 0) return;
    rec->next_free = table->free_head;
    table->free_head = id;
    table->free += 1u;
}

static U32 rope_index(const TextRopeTable* table, TextRopeId id) {
    if (table == nullptr || id.gen == 0 || id.v == text_rope_none_index() || id.v == text_rope_reserved_index() || id.v >= table->slots) return text_rope_none_index();
    const TextRopeRec* rec = rope_recs(table);
    if (rec[id.v].live == 0 || rec[id.v].gen != id.gen) return text_rope_none_index();
    return id.v;
}

static TextRopeRec* rope_live(TextDocumentSystem* sys, TextRopeId id) {
    if (sys == nullptr) return nullptr;
    U32 index = rope_index(&sys->rope_table, id);
    if (index == text_rope_none_index()) return nullptr;
    return &rope_recs(&sys->rope_table)[index];
}

TextNodeHdl text_rope_hdl_from_v(TextDocumentSystem* sys, U32 v) {
    TextNodeHdl hdl{};
    if (sys == nullptr || sys->hdls == nullptr || v == 0) return hdl;
    TextNodeHdlPool* pool = sys->hdls;
    if (v >= pool->slot_count) return hdl;
    TextNodeHdlSlot* slots = (TextNodeHdlSlot*)pool->arena.ptr;
    if ((slots[v].pack & kHdlFreeBit) != 0) return hdl;
    hdl.v = v;
    hdl.gen = slots[v].gen;
    return hdl;
}


U8* text_rope_node_bytes(TextDocumentSystem* sys, TextNodeHdl hdl) {
    if (sys == nullptr || sys->segs == nullptr || sys->hdls == nullptr) return nullptr;
    if (!text_node_hdl_live(sys->hdls, hdl)) return nullptr;
    return segment_record_body(sys, hdl.v);
}

static SegmentRecord node_kind_of(TextDocumentSystem* sys, TextNodeHdl hdl) {
    U8* body = text_rope_node_bytes(sys, hdl);
    if (body == nullptr) return SegmentRecordNone;
    return segment_record_kind(body);
}

static U32 node_stamp(TextRopeRec* rec) {
    if (rec != nullptr && rec->persist != 0) return rec->write_version;
    return 1;
}

static bool is_leaf_kind(SegmentRecord kind) {
    return kind >= SegmentRecordSealedLine && kind <= SegmentRecordLineRopeLeaf3;
}

static bool is_internal_kind(SegmentRecord kind) {
    return kind == SegmentRecordLineRopeInner2 || kind == SegmentRecordLineRopeInner3;
}

static U32 live_child_count(U8* bytes) {
    if (bytes == nullptr || !is_internal_kind(segment_record_kind(bytes))) return 0;
    return segment_node_count(bytes);
}

static TextNodeHdl child_hdl_of(TextDocumentSystem* sys, U8* bytes, U32 index) {
    return text_rope_hdl_from_v(sys, segment_line_rope_inner_kids(bytes)[index]);
}

static void set_child_hdl(TextDocumentSystem* sys, U8* bytes, U32 index, TextNodeHdl child) {
    if (bytes == nullptr) return;
    segment_line_rope_inner_kids(bytes)[index] = child.v;
    U32* gens = segment_line_rope_inner_gens(bytes);
    if (gens != nullptr) gens[index] = child.v == 0 ? 0 : child.gen;
    text_gc_write_barrier(sys, segment_record_self(bytes), child.v);
}

static U32 leaf_len(U8* bytes) {
    if (bytes == nullptr || !is_leaf_kind(segment_record_kind(bytes))) return 0;
    U32 n = segment_node_count(bytes);
    SliceLink* links = segment_line_rope_leaf_links(bytes);
    U32 size = 0;
    for (U32 i = 0; i < n; i++) size += links[i].size;
    return size;
}

static bool leaf_slice_at(U8* bytes, U32 off, SliceLink* out, U32* local) {
    if (bytes == nullptr || out == nullptr || !is_leaf_kind(segment_record_kind(bytes))) return false;
    U32 n = segment_node_count(bytes);
    SliceLink* links = segment_line_rope_leaf_links(bytes);
    U32 walked = 0;
    for (U32 i = 0; i < n; i++) {
        if (off < walked + links[i].size || i + 1u == n) {
            *out = links[i];
            *local = off - walked;
            if (*local > links[i].size) *local = links[i].size;
            return true;
        }
        walked += links[i].size;
    }
    return false;
}

static U32 node_units_of(TextDocumentSystem* sys, TextNodeHdl hdl) {
    U8* bytes = text_rope_node_bytes(sys, hdl);
    if (bytes == nullptr) return 0;
    SegmentRecord kind = segment_record_kind(bytes);
    if (is_leaf_kind(kind)) return leaf_len(bytes);
    if (is_internal_kind(kind)) return segment_line_rope_inner_code_point_size(bytes);
    return 0;
}

static U32 node_leaves_of(TextDocumentSystem* sys, TextNodeHdl hdl) {
    FramePath stack[kFramePathMax];
    U32 sp = 0;
    U32 leaves = 0;
    stack[sp++] = FramePath{hdl, 0};
    while (sp > 0) {
        FramePath frame = stack[--sp];
        U8* bytes = text_rope_node_bytes(sys, frame.node);
        if (bytes == nullptr) return 0;
        if (is_leaf_kind(segment_record_kind(bytes))) {
            leaves += 1u;
            continue;
        }
        U32 count = live_child_count(bytes);
        for (U32 i = 0; i < count; i++) {
            if (sp >= kFramePathMax) return leaves;
            stack[sp++] = FramePath{child_hdl_of(sys, bytes, i), 0};
        }
    }
    return leaves;
}

static U32 node_height_of(TextDocumentSystem* sys, TextNodeHdl hdl) {
    U8* bytes = text_rope_node_bytes(sys, hdl);
    if (bytes == nullptr) return 0;
    if (is_leaf_kind(segment_record_kind(bytes))) return 0;
    if (!is_internal_kind(segment_record_kind(bytes))) return 0;
    return segment_line_rope_inner_height(bytes);
}

U32 text_rope_link_units(TextDocumentSystem* sys, TextLink link) {
    return text_node_hdl_is_none(link.target) ? 0 : node_units_of(sys, link.target);
}

U32 text_rope_link_leaves(TextDocumentSystem* sys, TextLink link) {
    (void)sys;
    return link.leaves;
}

U8 text_rope_kind(TextDocumentSystem* sys, TextNodeHdl node) {
    return (U8)node_kind_of(sys, node);
}

U32 text_rope_child_count(TextDocumentSystem* sys, TextNodeHdl node) {
    return live_child_count(text_rope_node_bytes(sys, node));
}

TextNodeHdl text_rope_child(TextDocumentSystem* sys, TextNodeHdl node, U32 index) {
    TextNodeHdl none{};
    U8* bytes = text_rope_node_bytes(sys, node);
    if (bytes == nullptr || !is_internal_kind(segment_record_kind(bytes))) return none;
    if (index >= live_child_count(bytes)) return none;
    return child_hdl_of(sys, bytes, index);
}

static void free_hdl(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl hdl) {
    if (rec != nullptr && rec->persist != 0) return;
    if (sys == nullptr || text_node_hdl_is_none(hdl)) return;
    segment_live_delete(sys, hdl.v);
}

static void write_live_header(U8* body, SegmentRecord kind, U32 self) {
    U32 w = (U32)kind | ((self & 0x00ffffffu) << 8);
    U8* rec = body - 4;
    rec[0] = (U8)w;
    rec[1] = (U8)(w >> 8);
    rec[2] = (U8)(w >> 16);
    rec[3] = (U8)(w >> 24);
    U8* foot = body + segment_record_body_bytes(kind);
    foot[0] = rec[0];
    foot[1] = rec[1];
    foot[2] = rec[2];
    foot[3] = rec[3];
}

static bool fill_internal(TextDocumentSystem* sys, U8* bytes, TextNodeHdl* kids, U32 count) {
    if (bytes == nullptr || kids == nullptr) return false;
    U32 units = 0;
    segment_node_set_count(bytes, count);
    U32* slot = segment_line_rope_inner_kids(bytes);
    U32* gens = segment_line_rope_inner_gens(bytes);
    U32 cap = segment_record_kind(bytes) == SegmentRecordLineRopeInner3 ? 3u : 2u;
    for (U32 i = 0; i < cap; i++) {
        slot[i] = 0;
        if (gens != nullptr) gens[i] = 0;
    }
    for (U32 i = 0; i < count; i++) {
        slot[i] = kids[i].v;
        if (gens != nullptr) gens[i] = kids[i].gen;
        text_gc_write_barrier(sys, segment_record_self(bytes), kids[i].v);
        units += node_units_of(sys, kids[i]);
    }
    segment_line_rope_inner_set_sums(bytes, units, units);
    U32 height = 0;
    for (U32 i = 0; i < count; i++) {
        U32 child = node_height_of(sys, kids[i]);
        if (child > height) height = child;
    }
    segment_line_rope_inner_set_height(bytes, count == 0 ? 0 : height + 1u);
    TextNodeHdl hdl = segment_record_hdl(sys, segment_record_self(bytes));
    if (!text_node_hdl_is_none(hdl)) segment_node_set_version(bytes, text_node_hdl_stamp(sys->hdls, hdl));
    return true;
}

static TextNodeHdl make_slice(TextDocumentSystem* sys, TextRopeRec* rec, TextRecId id, U32 start, U32 len) {
    TextNodeHdl none{};
    U64 size = text_system_rec_size(sys, id);
    if (len == 0 || start + len > size) return none;
    SliceLink link{};
    link.rec = id;
    link.off = start;
    link.size = len;
    LineRopeId rope = line_rope_leaf_create(sys, 1, &link, 1);
    if (rope.v == 0) return none;
    TextNodeHdl hdl = segment_record_hdl(sys, rope.v);
    segment_node_set_version(segment_record_body(sys, rope.v), node_stamp(rec));
    text_node_hdl_set_stamp(sys->hdls, hdl, node_stamp(rec));
    return hdl;
}

static TextNodeHdl copy_node(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl src) {
    TextNodeHdl none{};
    U8* old = text_rope_node_bytes(sys, src);
    if (old == nullptr) return none;
    SegmentRecord kind = segment_record_kind(old);
    U32 body_bytes = segment_record_body_bytes(kind);
    SegmentId seg{};
    U32 off = 0;
    if (!segment_alloc_record(sys, body_bytes + 8u, &seg, &off)) return none;
    TextNodeHdl hdl = text_node_hdl_alloc(sys, seg, off);
    if (text_node_hdl_is_none(hdl)) {
        segment_release_record(sys, seg, off);
        return none;
    }
    U8* dst = text_rope_node_bytes(sys, hdl);
    if (dst == nullptr) return none;
    pe::mem_copy(dst, old, body_bytes);
    write_live_header(dst, kind, hdl.v);
    segment_node_set_version(dst, node_stamp(rec));
    text_node_hdl_set_stamp(sys->hdls, hdl, node_stamp(rec));
    return hdl;
}

static bool writable_node(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl* hdl) {
    if (text_rope_node_bytes(sys, *hdl) == nullptr) return false;
    if (rec->persist == 0 || text_node_hdl_stamp(sys->hdls, *hdl) == rec->write_version) return true;
    TextNodeHdl copy = copy_node(sys, rec, *hdl);
    if (text_node_hdl_is_none(copy)) return false;
    *hdl = copy;
    return true;
}

static TextNodeHdl make_internal(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl* kids, U32 count) {
    TextNodeHdl none{};
    if ((count != 2 && count != 3) || kids == nullptr) return none;
    LineRopeId ids[3];
    U32 units = 0;
    for (U32 i = 0; i < count; i++) {
        ids[i].v = kids[i].v;
        ids[i].gen = kids[i].gen;
        units += node_units_of(sys, kids[i]);
    }
    LineRopeId rope = line_rope_inner_create(sys, (U8)count, ids, count, units, units);
    if (rope.v == 0) return none;
    TextNodeHdl hdl = segment_record_hdl(sys, rope.v);
    segment_node_set_version(segment_record_body(sys, rope.v), node_stamp(rec));
    text_node_hdl_set_stamp(sys->hdls, hdl, node_stamp(rec));
    return hdl;
}

static bool clear_internal(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl* node) {
    if (!writable_node(sys, rec, node)) return false;
    U8* live = text_rope_node_bytes(sys, *node);
    if (live == nullptr || !is_internal_kind(segment_record_kind(live))) return false;
    segment_node_set_count(live, 0);
    segment_line_rope_inner_set_sums(live, 0, 0);
    segment_line_rope_inner_set_height(live, 0);
    U32 cap = segment_record_kind(live) == SegmentRecordLineRopeInner3 ? 3u : 2u;
    U32* slot = segment_line_rope_inner_kids(live);
    U32* gens = segment_line_rope_inner_gens(live);
    for (U32 i = 0; i < cap; i++) {
        slot[i] = 0;
        if (gens != nullptr) gens[i] = 0;
    }
    return true;
}

static bool rewrite_internal(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl* node, TextNodeHdl* kids, U32 count) {
    if (!writable_node(sys, rec, node)) return false;
    if (count < 1u || count > 3u) return false;
    SegmentRecord want = count <= 2u ? SegmentRecordLineRopeInner2 : SegmentRecordLineRopeInner3;
    U8* bytes = text_rope_node_bytes(sys, *node);
    if (bytes != nullptr && segment_record_kind(bytes) == want) return fill_internal(sys, bytes, kids, count);
    U32 rec_bytes = segment_record_body_bytes(want) + 8u;
    SegmentId seg{};
    U32 off = 0;
    if (!segment_alloc_record(sys, rec_bytes, &seg, &off)) return false;
    U8* dst = segment_at(sys, seg, off);
    if (dst == nullptr) return false;
    pe::mem_set(dst, 0, segment_record_body_bytes(want));
    write_live_header(dst, want, node->v);
    segment_node_set_version(dst, node_stamp(rec));
    fill_internal(sys, dst, kids, count);
    SegmentId old_seg = text_node_hdl_segment(sys->hdls, *node);
    U32 old_off = text_node_hdl_offset(sys->hdls, *node);
    text_node_hdl_move(sys->hdls, *node, seg, off);
    segment_release_record(sys, old_seg, old_off);
    return true;
}

static void path_bind(TextRopePath* path, FramePath* frames) {
    path->frames = frames;
    path->depth = 0;
}

static bool descend_leaf(TextDocumentSystem* sys, TextNodeHdl root, U32 leaf_index, TextRopePath* path, TextNodeHdl* leaf) {
    if (path->frames == nullptr) return false;
    path->depth = 0;
    TextNodeHdl cur = root;
    U32 remain = leaf_index;
    while (true) {
        U8* bytes = text_rope_node_bytes(sys, cur);
        if (bytes == nullptr) return false;
        if (is_leaf_kind(segment_record_kind(bytes))) {
            *leaf = cur;
            return remain == 0;
        }
        if (!is_internal_kind(segment_record_kind(bytes)) || path->depth >= kFramePathMax) return false;
        U32 count = live_child_count(bytes);
        U32 child = count;
        for (U32 i = 0; i < count; i++) {
            U32 leaves = node_leaves_of(sys, child_hdl_of(sys, bytes, i));
            if (remain < leaves) {
                child = i;
                break;
            }
            remain -= leaves;
        }
        if (child == count) return false;
        path->frames[path->depth].node = cur;
        path->frames[path->depth].child = child;
        path->depth += 1u;
        cur = child_hdl_of(sys, bytes, child);
    }
}

static bool path_make_writable(TextDocumentSystem* sys, TextRopeRec* rec, TextRopePath* path) {
    if (rec->persist == 0) return true;
    TextNodeHdl parent{};
    for (U32 i = 0; i < path->depth; i++) {
        TextNodeHdl node = path->frames[i].node;
        if (!writable_node(sys, rec, &node)) return false;
        path->frames[i].node = node;
        if (i == 0) rec->root = node;
        else set_child_hdl(sys, text_rope_node_bytes(sys, parent), path->frames[i - 1u].child, node);
        parent = node;
    }
    return true;
}

static void refresh_path(TextDocumentSystem* sys, TextRopePath* path) {
    for (U32 n = path->depth; n > 0; n--) {
        U32 i = n - 1u;
        U8* bytes = text_rope_node_bytes(sys, path->frames[i].node);
        if (bytes == nullptr || !is_internal_kind(segment_record_kind(bytes))) continue;
        U32 count = live_child_count(bytes);
        U32 units = 0;
        U32 height = 0;
        for (U32 c = 0; c < count; c++) {
            TextNodeHdl child = child_hdl_of(sys, bytes, c);
            units += node_units_of(sys, child);
            U32 child_h = node_height_of(sys, child);
            if (child_h > height) height = child_h;
        }
        segment_line_rope_inner_set_sums(bytes, units, units);
        segment_line_rope_inner_set_height(bytes, count == 0 ? 0 : height + 1u);
    }
}

static bool insert_child_up(TextDocumentSystem* sys, TextRopeRec* rec, TextRopePath* path, U32 depth, TextNodeHdl extra, U32 at) {
    while (true) {
        if (depth == 0) {
            TextNodeHdl kids[2];
            if (at == 0) {
                kids[0] = extra;
                kids[1] = rec->root;
            } else {
                kids[0] = rec->root;
                kids[1] = extra;
            }
            TextNodeHdl root = make_internal(sys, rec, kids, 2);
            if (text_node_hdl_is_none(root)) return false;
            rec->root = root;
            return true;
        }
        TextNodeHdl node = path->frames[depth - 1u].node;
        if (!writable_node(sys, rec, &node)) return false;
        path->frames[depth - 1u].node = node;
        if (depth == 1) rec->root = node;
        else set_child_hdl(sys, text_rope_node_bytes(sys, path->frames[depth - 2u].node), path->frames[depth - 2u].child, node);
        U8* bytes = text_rope_node_bytes(sys, node);
        U32 count = live_child_count(bytes);
        TextNodeHdl kids[4];
        U32 n = 0;
        for (U32 i = 0; i < count; i++) {
            if (n == at) kids[n++] = extra;
            kids[n++] = child_hdl_of(sys, bytes, i);
        }
        if (at >= count) kids[n++] = extra;
        if (n <= 3) {
            if (!rewrite_internal(sys, rec, &node, kids, n)) return false;
            path->frames[depth - 1u].node = node;
            if (depth == 1) rec->root = node;
            else set_child_hdl(sys, text_rope_node_bytes(sys, path->frames[depth - 2u].node), path->frames[depth - 2u].child, node);
            refresh_path(sys, path);
            return true;
        }
        TextNodeHdl left_kids[2] = {kids[0], kids[1]};
        TextNodeHdl right_kids[2] = {kids[2], kids[3]};
        TextNodeHdl left = node;
        if (!rewrite_internal(sys, rec, &left, left_kids, 2)) return false;
        TextNodeHdl right = make_internal(sys, rec, right_kids, 2);
        if (text_node_hdl_is_none(right)) return false;
        path->frames[depth - 1u].node = left;
        if (depth == 1) {
            TextNodeHdl roots[2] = {left, right};
            TextNodeHdl new_root = make_internal(sys, rec, roots, 2);
            if (text_node_hdl_is_none(new_root)) return false;
            rec->root = new_root;
            return true;
        }
        set_child_hdl(sys, text_rope_node_bytes(sys, path->frames[depth - 2u].node), path->frames[depth - 2u].child, left);
        extra = right;
        at = path->frames[depth - 2u].child + 1u;
        depth -= 1u;
    }
    return false;
}

static bool rope_insert_leaf_hdl(TextDocumentSystem* sys, TextRopeRec* rec, U32 leaf_index, TextNodeHdl leaf, FramePath* frames) {
    U32 leaves = text_node_hdl_is_none(rec->root) ? 0 : node_leaves_of(sys, rec->root);
    if (leaf_index > leaves) return false;
    if (text_node_hdl_is_none(rec->root)) {
        if (leaf_index != 0) return false;
        rec->root = leaf;
        rec->units = node_units_of(sys, leaf);
        return true;
    }
    TextNodeHdl root = rec->root;
    U8* bytes = text_rope_node_bytes(sys, root);
    if (bytes == nullptr) return false;
    if (is_leaf_kind(segment_record_kind(bytes))) {
        TextNodeHdl kids[2];
        if (leaf_index == 0) {
            kids[0] = leaf;
            kids[1] = root;
        } else {
            kids[0] = root;
            kids[1] = leaf;
        }
        TextNodeHdl node = make_internal(sys, rec, kids, 2);
        if (text_node_hdl_is_none(node)) return false;
        rec->root = node;
        rec->units = node_units_of(sys, node);
        return true;
    }
    TextRopePath path{};
    path_bind(&path, frames);
    U32 seek = leaf_index == leaves ? leaves - 1u : leaf_index;
    TextNodeHdl found{};
    if (!descend_leaf(sys, root, seek, &path, &found)) return false;
    if (!path_make_writable(sys, rec, &path)) return false;
    U32 parent_depth = path.depth;
    U32 at = path.frames[parent_depth - 1u].child;
    if (leaf_index == leaves) at += 1u;
    if (!insert_child_up(sys, rec, &path, parent_depth, leaf, at)) return false;
    refresh_path(sys, &path);
    rec->units = node_units_of(sys, rec->root);
    return true;
}

static bool borrow_or_merge(TextDocumentSystem* sys, TextRopeRec* rec, TextRopePath* path, U32 depth);

static bool repair_underfull(TextDocumentSystem* sys, TextRopeRec* rec, TextRopePath* path, U32 depth) {
    while (depth > 0) {
        if (text_node_hdl_is_none(rec->root)) return true;
        TextNodeHdl live_root = rec->root;
        U8* root_bytes = text_rope_node_bytes(sys, live_root);
        if (root_bytes != nullptr && is_internal_kind(segment_record_kind(root_bytes))) {
            if (live_child_count(root_bytes) == 1) {
                TextNodeHdl only = text_rope_child(sys, live_root, 0);
                rec->root = only;
                free_hdl(sys, rec, live_root);
                path->frames[0].node = only;
                if (depth > 1) depth -= 1u;
                continue;
            }
            if (live_child_count(root_bytes) == 0) {
                rec->root = text_node_hdl_none();
                rec->units = 0;
                free_hdl(sys, rec, live_root);
                return true;
            }
        }
        if (depth > path->depth) depth = path->depth;
        if (depth == 0) break;
        TextNodeHdl node = path->frames[depth - 1u].node;
        U8* bytes = text_rope_node_bytes(sys, node);
        if (bytes == nullptr) {
            depth -= 1u;
            continue;
        }
        if (is_leaf_kind(segment_record_kind(bytes))) {
            depth -= 1u;
            continue;
        }
        U32 count = live_child_count(bytes);
        if (count >= 2) {
            depth -= 1u;
            continue;
        }
        if (count == 0) {
            if (depth == 1) {
                rec->root = text_node_hdl_none();
                rec->units = 0;
                free_hdl(sys, rec, node);
                return true;
            }
            U32 parent_i = depth - 2u;
            TextNodeHdl parent = path->frames[parent_i].node;
            if (!writable_node(sys, rec, &parent)) return false;
            path->frames[parent_i].node = parent;
            if (parent_i == 0) rec->root = parent;
            U8* pbytes = text_rope_node_bytes(sys, parent);
            U32 pcount = live_child_count(pbytes);
            U32 child = path->frames[parent_i].child;
            TextNodeHdl kept[3];
            U32 kn = 0;
            for (U32 i = 0; i < pcount; i++) {
                if (i == child) continue;
                kept[kn++] = child_hdl_of(sys, pbytes, i);
            }
            free_hdl(sys, rec, node);
            if (kn == 0) {
                if (!clear_internal(sys, rec, &parent)) return false;
            } else if (!rewrite_internal(sys, rec, &parent, kept, kn)) return false;
            depth = parent_i + 1u;
            continue;
        }
        if (depth == 1) {
            TextNodeHdl only = text_rope_child(sys, node, 0);
            rec->root = only;
            free_hdl(sys, rec, node);
            break;
        }
        {
            U8* pbytes = text_rope_node_bytes(sys, path->frames[depth - 2u].node);
            if (pbytes == nullptr || live_child_count(pbytes) < 2) {
                depth -= 1u;
                continue;
            }
        }
        if (!borrow_or_merge(sys, rec, path, depth)) return false;
        depth -= 1u;
    }
    if (path->depth > 0 && !text_node_hdl_is_none(rec->root)) refresh_path(sys, path);
    rec->units = text_node_hdl_is_none(rec->root) ? 0 : node_units_of(sys, rec->root);
    return true;
}

static bool borrow_or_merge(TextDocumentSystem* sys, TextRopeRec* rec, TextRopePath* path, U32 depth) {
    U32 parent_i = depth - 2u;
    TextNodeHdl parent = path->frames[parent_i].node;
    if (!writable_node(sys, rec, &parent)) return false;
    path->frames[parent_i].node = parent;
    if (parent_i == 0) rec->root = parent;
    else set_child_hdl(sys, text_rope_node_bytes(sys, path->frames[parent_i - 1u].node), path->frames[parent_i - 1u].child, parent);
    U32 child = path->frames[parent_i].child;
    U8* pbytes = text_rope_node_bytes(sys, parent);
    U32 pcount = live_child_count(pbytes);
    U32 left = child > 0 ? child - 1u : 0xffffffffu;
    U32 right = child + 1u < pcount ? child + 1u : 0xffffffffu;
    TextNodeHdl node = path->frames[depth - 1u].node;
    if (!writable_node(sys, rec, &node)) return false;
    path->frames[depth - 1u].node = node;
    set_child_hdl(sys, pbytes, child, node);
    if (left != 0xffffffffu) {
        TextNodeHdl sib = child_hdl_of(sys, pbytes, left);
        if (text_rope_child_count(sys, sib) == 3) {
            if (!writable_node(sys, rec, &sib)) return false;
            set_child_hdl(sys, pbytes, left, sib);
            TextNodeHdl sl[2] = {text_rope_child(sys, sib, 0), text_rope_child(sys, sib, 1)};
            TextNodeHdl nk[2] = {text_rope_child(sys, sib, 2), text_rope_child(sys, node, 0)};
            if (!rewrite_internal(sys, rec, &sib, sl, 2)) return false;
            if (!rewrite_internal(sys, rec, &node, nk, 2)) return false;
            set_child_hdl(sys, pbytes, left, sib);
            set_child_hdl(sys, pbytes, child, node);
            refresh_path(sys, path);
            rec->units = node_units_of(sys, rec->root);
            return true;
        }
    }
    if (right != 0xffffffffu) {
        TextNodeHdl sib = child_hdl_of(sys, pbytes, right);
        if (text_rope_child_count(sys, sib) == 3) {
            if (!writable_node(sys, rec, &sib)) return false;
            set_child_hdl(sys, pbytes, right, sib);
            TextNodeHdl nk[2] = {text_rope_child(sys, node, 0), text_rope_child(sys, sib, 0)};
            TextNodeHdl sr[2] = {text_rope_child(sys, sib, 1), text_rope_child(sys, sib, 2)};
            if (!rewrite_internal(sys, rec, &node, nk, 2)) return false;
            if (!rewrite_internal(sys, rec, &sib, sr, 2)) return false;
            set_child_hdl(sys, pbytes, child, node);
            set_child_hdl(sys, pbytes, right, sib);
            refresh_path(sys, path);
            rec->units = node_units_of(sys, rec->root);
            return true;
        }
    }
    if (left == 0xffffffffu && right == 0xffffffffu) return true;
    U32 merge_sib = left != 0xffffffffu ? left : right;
    TextNodeHdl sib = child_hdl_of(sys, pbytes, merge_sib);
    if (!writable_node(sys, rec, &sib)) return false;
    TextNodeHdl merged[6];
    U32 mn = 0;
    if (merge_sib < child) {
        U32 sc = text_rope_child_count(sys, sib);
        U32 nc = text_rope_child_count(sys, node);
        for (U32 i = 0; i < sc && mn < 6u; i++) {
            TextNodeHdl ch = text_rope_child(sys, sib, i);
            if (!text_node_hdl_is_none(ch)) merged[mn++] = ch;
        }
        for (U32 i = 0; i < nc && mn < 6u; i++) {
            TextNodeHdl ch = text_rope_child(sys, node, i);
            if (!text_node_hdl_is_none(ch)) merged[mn++] = ch;
        }
        if (mn == 0) {
            if (!clear_internal(sys, rec, &sib)) return false;
        } else if (!rewrite_internal(sys, rec, &sib, merged, mn)) return false;
        free_hdl(sys, rec, node);
        TextNodeHdl kept[3];
        U32 kn = 0;
        for (U32 i = 0; i < pcount; i++) {
            if (i == child) continue;
            kept[kn++] = i == merge_sib ? sib : child_hdl_of(sys, pbytes, i);
        }
        if (kn == 1) {
            if (parent_i == 0) {
                rec->root = kept[0];
                free_hdl(sys, rec, parent);
                rec->units = node_units_of(sys, kept[0]);
                return true;
            }
            if (!rewrite_internal(sys, rec, &parent, kept, 1)) return false;
            path->frames[parent_i].node = parent;
            return true;
        }
        if (!rewrite_internal(sys, rec, &parent, kept, kn)) return false;
        refresh_path(sys, path);
        rec->units = node_units_of(sys, rec->root);
        return true;
    }
    mn = 0;
    {
        U32 nc = text_rope_child_count(sys, node);
        U32 sc = text_rope_child_count(sys, sib);
        for (U32 i = 0; i < nc && mn < 6u; i++) {
            TextNodeHdl ch = text_rope_child(sys, node, i);
            if (!text_node_hdl_is_none(ch)) merged[mn++] = ch;
        }
        for (U32 i = 0; i < sc && mn < 6u; i++) {
            TextNodeHdl ch = text_rope_child(sys, sib, i);
            if (!text_node_hdl_is_none(ch)) merged[mn++] = ch;
        }
    }
    if (mn == 0) {
        if (!clear_internal(sys, rec, &node)) return false;
    } else if (!rewrite_internal(sys, rec, &node, merged, mn)) return false;
    free_hdl(sys, rec, sib);
    TextNodeHdl kept[3];
    U32 kn = 0;
    for (U32 i = 0; i < pcount; i++) {
        if (i == merge_sib) continue;
        kept[kn++] = i == child ? node : child_hdl_of(sys, pbytes, i);
    }
    if (kn == 1) {
        if (parent_i == 0) {
            rec->root = kept[0];
            free_hdl(sys, rec, parent);
            rec->units = node_units_of(sys, kept[0]);
            return true;
        }
        if (!rewrite_internal(sys, rec, &parent, kept, 1)) return false;
        path->frames[parent_i].node = parent;
        return true;
    }
    if (!rewrite_internal(sys, rec, &parent, kept, kn)) return false;
    refresh_path(sys, path);
    rec->units = node_units_of(sys, rec->root);
    return true;
}

static bool rope_delete_leaf_index(TextDocumentSystem* sys, TextRopeRec* rec, U32 leaf_index, FramePath* frames) {
    if (text_node_hdl_is_none(rec->root)) return false;
    U32 leaves = node_leaves_of(sys, rec->root);
    if (leaf_index >= leaves) return false;
    TextNodeHdl root = rec->root;
    U8* bytes = text_rope_node_bytes(sys, root);
    if (bytes == nullptr) return false;
    if (is_leaf_kind(segment_record_kind(bytes))) {
        free_hdl(sys, rec, root);
        rec->root = text_node_hdl_none();
        rec->units = 0;
        return true;
    }
    TextRopePath path{};
    path_bind(&path, frames);
    TextNodeHdl leaf{};
    if (!descend_leaf(sys, root, leaf_index, &path, &leaf)) return false;
    if (!path_make_writable(sys, rec, &path)) return false;
    U32 parent_i = path.depth - 1u;
    TextNodeHdl parent = path.frames[parent_i].node;
    U8* pbytes = text_rope_node_bytes(sys, parent);
    U32 count = live_child_count(pbytes);
    U32 child = path.frames[parent_i].child;
    TextNodeHdl kids[3];
    U32 n = 0;
    for (U32 i = 0; i < count; i++) {
        if (i == child) continue;
        kids[n++] = child_hdl_of(sys, pbytes, i);
    }
    free_hdl(sys, rec, leaf);
    if (n >= 2) {
        if (!rewrite_internal(sys, rec, &parent, kids, n)) return false;
        path.frames[parent_i].node = parent;
        refresh_path(sys, &path);
        rec->units = node_units_of(sys, rec->root);
        return true;
    }
    if (n == 0) {
        if (!clear_internal(sys, rec, &parent)) return false;
    } else if (!rewrite_internal(sys, rec, &parent, kids, n)) return false;
    path.frames[parent_i].node = parent;
    if (!repair_underfull(sys, rec, &path, path.depth)) return false;
    rec->units = text_node_hdl_is_none(rec->root) ? 0 : node_units_of(sys, rec->root);
    return true;
}

static U32 leaf_read_bytes(TextDocumentSystem* sys, TextNodeHdl leaf, U32 off, U8* out, U32 cap) {
    U8* bytes = text_rope_node_bytes(sys, leaf);
    if (bytes == nullptr || off >= leaf_len(bytes)) return 0;
    SliceLink slice{};
    U32 local = 0;
    if (!leaf_slice_at(bytes, off, &slice, &local)) return 0;
    U32 len = slice.size - local;
    if (len > cap) len = cap;
    return (U32)text_system_rec_read(sys, slice.rec, slice.off + local, out, len);
}

static U32 root_read(TextDocumentSystem* sys, TextNodeHdl root, U32 off, void* out, U32 out_size) {
    if (text_node_hdl_is_none(root) || out == nullptr || out_size == 0) return 0;
    U32 units = node_units_of(sys, root);
    if (off >= units) return 0;
    U32 want = out_size;
    if (want > units - off) want = units - off;
    U8* dst = (U8*)out;
    U32 got = 0;
    U32 leaves = node_leaves_of(sys, root);
    U32 seen = 0;
    for (U32 i = 0; i < leaves && got < want; i++) {
        FramePath frames[kFramePathMax];
        TextRopePath path{};
        path_bind(&path, frames);
        TextNodeHdl leaf{};
        if (!descend_leaf(sys, root, i, &path, &leaf)) break;
        U32 len = node_units_of(sys, leaf);
        if (seen + len <= off) {
            seen += len;
            continue;
        }
        U32 local = off > seen ? off - seen : 0;
        U32 n = leaf_read_bytes(sys, leaf, local, dst + got, want - got);
        got += n;
        seen += len;
        off = seen;
    }
    return got;
}

struct RopeCheckFrame {
    TextNodeHdl node;
    U32 height;
};

static bool check_one_node(TextDocumentSystem* sys, TextNodeHdl node, U32 expect_height, U32* units, U32* leaves, char* err, U32 err_cap) {
    U8* bytes = text_rope_node_bytes(sys, node);
    if (bytes == nullptr) {
        err_set(err, err_cap, "node");
        return false;
    }
    if (segment_node_version(bytes) == 0 || segment_node_version(bytes) != text_node_hdl_stamp(sys->hdls, node)) {
        err_set(err, err_cap, "version");
        return false;
    }
    if (is_leaf_kind(segment_record_kind(bytes))) {
        if (expect_height != 0) {
            err_set(err, err_cap, "leaf height");
            return false;
        }
        U32 len = leaf_len(bytes);
        SliceLink slice{};
        U32 local = 0;
        if (len == 0 || !leaf_slice_at(bytes, 0, &slice, &local) || text_rec_is_none(slice.rec) || slice.off + slice.size > text_system_rec_size(sys, slice.rec)) {
            err_set(err, err_cap, "leaf slice");
            return false;
        }
        *units = len;
        *leaves = 1;
        return true;
    }
    if (!is_internal_kind(segment_record_kind(bytes))) {
        err_set(err, err_cap, "kind");
        return false;
    }
    U32 count = live_child_count(bytes);
    if (count < 2 || count > 3) {
        err_set(err, err_cap, "count");
        return false;
    }
    if (expect_height == 0) {
        err_set(err, err_cap, "height");
        return false;
    }
    if (segment_line_rope_inner_height(bytes) != expect_height) {
        err_set(err, err_cap, "height");
        return false;
    }
    U32 sum_u = 0;
    U32 sum_l = 0;
    for (U32 i = 0; i < count; i++) {
        TextNodeHdl child = child_hdl_of(sys, bytes, i);
        sum_u += node_units_of(sys, child);
        sum_l += node_leaves_of(sys, child);
    }
    if (node_units_of(sys, node) != sum_u) {
        err_set(err, err_cap, "units");
        return false;
    }
    *units = sum_u;
    *leaves = sum_l;
    return true;
}

static bool check_node(TextDocumentSystem* sys, TextNodeHdl root, U32 expect_height, U32* units, U32* leaves, char* err, U32 err_cap) {
    RopeCheckFrame stack[kFramePathMax];
    U32 sp = 0;
    stack[sp++] = RopeCheckFrame{root, expect_height};
    while (sp > 0) {
        RopeCheckFrame frame = stack[--sp];
        U32 cu = 0;
        U32 cl = 0;
        if (!check_one_node(sys, frame.node, frame.height, &cu, &cl, err, err_cap)) return false;
        U8* bytes = text_rope_node_bytes(sys, frame.node);
        if (bytes != nullptr && is_internal_kind(segment_record_kind(bytes))) {
            U32 count = live_child_count(bytes);
            for (U32 i = 0; i < count; i++) {
                if (sp >= kFramePathMax) {
                    err_set(err, err_cap, "depth");
                    return false;
                }
                stack[sp++] = RopeCheckFrame{child_hdl_of(sys, bytes, i), frame.height - 1u};
            }
        }
        if (frame.node.v == root.v) {
            *units = cu;
            *leaves = cl;
        }
    }
    return true;
}

bool text_rope_check_root(TextDocumentSystem* sys, TextNodeHdl root, U32 units, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (text_node_hdl_is_none(root)) return units == 0;
    U32 got_u = 0;
    U32 got_l = 0;
    U32 height = node_height_of(sys, root);
    if (!check_node(sys, root, height, &got_u, &got_l, err, err_cap)) return false;
    if (got_u != units) {
        err_set(err, err_cap, "root units");
        return false;
    }
    return true;
}


static TextRopeVer* find_version(TextDocumentSystem* sys, TextRopeRec* rec, U32 version) {
    if (rec->versions == 0 || rec->ver_head == text_rope_none_index()) return nullptr;
    U32 id = rec->ver_head;
    for (U32 i = 0; i < rec->versions; i++) {
        TextRopeVer* ver = &rope_vers(&sys->rope_ver_table)[id];
        if (ver->live != 0 && ver->version == version) return ver;
        id = ver->next;
    }
    return nullptr;
}

static void free_versions(TextDocumentSystem* sys, TextRopeRec* rec) {
    if (rec->versions == 0 || rec->ver_head == text_rope_none_index()) return;
    U32 id = rec->ver_head;
    for (U32 i = 0; i < rec->versions; i++) {
        TextRopeVer* ver = &rope_vers(&sys->rope_ver_table)[id];
        U32 next = ver->next;
        rope_ver_slot_free(&sys->rope_ver_table, id);
        sys->rope_ver_table.used -= 1u;
        id = next;
    }
    rec->versions = 0;
    rec->ver_head = text_rope_none_index();
}

TextRopeId text_system_rope_none() {
    TextRopeId id{};
    id.v = text_rope_none_index();
    return id;
}

bool text_system_rope_is_none(TextRopeId id) {
    return id.gen == 0 || id.v == text_rope_none_index() || id.v == text_rope_reserved_index();
}

TextRopeId text_system_rope_create(TextDocumentSystem* sys) {
    TextRopeId id = text_system_rope_none();
    if (sys == nullptr) return id;
    U32 slot = rope_slot_alloc(&sys->rope_table);
    if (slot == text_rope_none_index() || slot == text_rope_reserved_index()) return id;
    TextRopeRec* rec = &rope_recs(&sys->rope_table)[slot];
    U32 gen = rec->gen == 0 ? 1 : rec->gen;
    pe::mem_set(rec, 0, sizeof(TextRopeRec));
    rec->gen = gen;
    rec->live = 1;
    rec->write_version = 1;
    rec->ver_head = text_rope_none_index();
    rec->next_free = text_rope_none_index();
    sys->rope_table.used += 1u;
    id.v = slot;
    id.gen = rec->gen;
    return id;
}

TextRecId text_system_rope_build_rec(TextDocumentSystem* sys, const void* bytes, U32 len) {
    TextRecId none = text_rec_none();
    if (sys == nullptr || bytes == nullptr || len == 0) return none;
    TextRecId rec = text_system_rec_alloc(sys, len);
    if (text_rec_is_none(rec)) return none;
    if (text_system_rec_write(sys, rec, 0, bytes, len) != len) return none;
    return rec;
}

TextRopeId text_system_rope_from_rec(TextDocumentSystem* sys, TextRecId rec) {
    U64 size = text_system_rec_size(sys, rec);
    if (size == 0 || size > 0xffffffffu) return text_system_rope_none();
    return text_system_rope_from_slice(sys, rec, 0, (U32)size);
}

TextRopeId text_system_rope_from_slice(TextDocumentSystem* sys, TextRecId rec_id, U32 start, U32 len) {
    TextRopeId id = text_system_rope_create(sys);
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return text_system_rope_none();
    TextNodeHdl leaf = make_slice(sys, rec, rec_id, start, len);
    if (text_node_hdl_is_none(leaf)) {
        text_system_rope_free(sys, id);
        return text_system_rope_none();
    }
    rec->root = leaf;
    rec->units = len;
    return id;
}

bool text_system_rope_free(TextDocumentSystem* sys, TextRopeId id) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return false;
    free_versions(sys, rec);
    rope_slot_free(&sys->rope_table, id.v);
    sys->rope_table.used -= 1u;
    return true;
}

bool text_system_rope_live(TextDocumentSystem* sys, TextRopeId id) {
    return rope_live(sys, id) != nullptr;
}

U32 text_system_rope_units(TextDocumentSystem* sys, TextRopeId id) {
    TextRopeRec* rec = rope_live(sys, id);
    return rec == nullptr ? 0 : rec->units;
}

U32 text_system_rope_leaves(TextDocumentSystem* sys, TextRopeId id) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr || text_node_hdl_is_none(rec->root)) return 0;
    return node_leaves_of(sys, rec->root);
}

U32 text_system_rope_height(TextDocumentSystem* sys, TextRopeId id) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr || text_node_hdl_is_none(rec->root)) return 0;
    return node_height_of(sys, rec->root);
}

U32 text_system_rope_read(TextDocumentSystem* sys, TextRopeId id, U32 off, void* out, U32 out_size) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr || text_node_hdl_is_none(rec->root)) return 0;
    return root_read(sys, rec->root, off, out, out_size);
}

bool text_system_rope_insert_leaf(TextDocumentSystem* sys, TextRopeId id, U32 leaf_index, TextRecId rec_id, U32 start, U32 len) {
    FramePath change_stack[kFramePathMax];
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return false;
    TextNodeHdl leaf = make_slice(sys, rec, rec_id, start, len);
    if (text_node_hdl_is_none(leaf)) return false;
    if (!rope_insert_leaf_hdl(sys, rec, leaf_index, leaf, change_stack)) {
        free_hdl(sys, rec, leaf);
        return false;
    }
    return true;
}

bool text_system_rope_delete_leaf(TextDocumentSystem* sys, TextRopeId id, U32 leaf_index) {
    FramePath change_stack[kFramePathMax];
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return false;
    return rope_delete_leaf_index(sys, rec, leaf_index, change_stack);
}

static U32 path_leaf_index(TextDocumentSystem* sys, TextRopePath* path) {
    U32 leaf_index = 0;
    for (U32 i = 0; i < path->depth; i++) {
        TextNodeHdl node = path->frames[i].node;
        U8* bytes = text_rope_node_bytes(sys, node);
        for (U32 c = 0; c < path->frames[i].child; c++) leaf_index += node_leaves_of(sys, child_hdl_of(sys, bytes, c));
    }
    return leaf_index;
}

static bool rope_insert_slice_at(TextDocumentSystem* sys, TextRopeRec* rec, U32 off, TextRecId rec_id, FramePath* frames) {
    U64 size = text_system_rec_size(sys, rec_id);
    if (size == 0 || size > 0xffffffffu || off > rec->units) return false;
    TextNodeHdl slice = make_slice(sys, rec, rec_id, 0, (U32)size);
    if (text_node_hdl_is_none(slice)) return false;
    if (text_node_hdl_is_none(rec->root)) {
        if (off != 0) {
            free_hdl(sys, rec, slice);
            return false;
        }
        rec->root = slice;
        rec->units = (U32)size;
        return true;
    }
    TextRopePath path{};
    path_bind(&path, frames);
    TextNodeHdl leaf{};
    U32 local = 0;
    U32 base = 0;
    if (!descend_offset(sys, rec->root, off, &path, &leaf, &local, &base)) {
        free_hdl(sys, rec, slice);
        return false;
    }
    if (!path_make_writable(sys, rec, &path)) {
        free_hdl(sys, rec, slice);
        return false;
    }
    if (!descend_offset(sys, rec->root, off, &path, &leaf, &local, &base)) {
        free_hdl(sys, rec, slice);
        return false;
    }
    U32 leaf_n = node_units_of(sys, leaf);
    U32 leaf_index = path_leaf_index(sys, &path);
    if (local == 0 || off == rec->units) {
        U32 at = off == rec->units ? leaf_index + 1u : leaf_index;
        if (!rope_insert_leaf_hdl(sys, rec, at, slice, frames)) {
            free_hdl(sys, rec, slice);
            return false;
        }
        return true;
    }
    if (local >= leaf_n) {
        if (!rope_insert_leaf_hdl(sys, rec, leaf_index + 1u, slice, frames)) {
            free_hdl(sys, rec, slice);
            return false;
        }
        return true;
    }
    TextNodeHdl pre = leaf_prefix(sys, rec, leaf, local);
    TextNodeHdl suf = leaf_suffix(sys, rec, leaf, local);
    if (text_node_hdl_is_none(pre) || text_node_hdl_is_none(suf)) {
        free_hdl(sys, rec, slice);
        return false;
    }
    replace_path_leaf(sys, rec, &path, pre);
    if (!rope_insert_leaf_hdl(sys, rec, leaf_index + 1u, slice, frames)) return false;
    if (!rope_insert_leaf_hdl(sys, rec, leaf_index + 2u, suf, frames)) return false;
    free_hdl(sys, rec, leaf);
    rec->units = node_units_of(sys, rec->root);
    return true;
}

static bool rope_splice(TextDocumentSystem* sys, TextRopeRec* rec, U32 off, U32 del_len, TextRecId add, FramePath* start_frames, FramePath* end_frames) {
    if (off > rec->units || del_len > rec->units - off) return false;
    U8 have_add = !text_rec_is_none(add) && text_system_rec_size(sys, add) != 0;
    if (del_len == 0 && !have_add) return true;
    if (del_len != 0) {
        if (!rope_delete_span(sys, rec, off, off + del_len, start_frames, end_frames)) return false;
        if (!text_node_hdl_is_none(rec->root) && !rope_rebalance(sys, rec)) return false;
    }
    if (have_add) {
        if (!rope_insert_slice_at(sys, rec, off, add, start_frames)) return false;
    }
    if (text_node_hdl_is_none(rec->root)) {
        rec->units = 0;
        return true;
    }
    return rope_rebalance(sys, rec);
}

bool text_system_rope_insert(TextDocumentSystem* sys, TextRopeId id, U32 off, TextRecId rec_id) {
    FramePath change_stack[kFramePathMax];
    FramePath end_stack[kFramePathMax];
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return false;
    return rope_splice(sys, rec, off, 0, rec_id, change_stack, end_stack);
}

bool text_system_rope_update(TextDocumentSystem* sys, TextRopeId id, U32 off, U32 len, TextRecId rec_id) {
    FramePath change_stack[kFramePathMax];
    FramePath end_stack[kFramePathMax];
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return false;
    return rope_splice(sys, rec, off, len, rec_id, change_stack, end_stack);
}

static bool descend_offset(TextDocumentSystem* sys, TextNodeHdl root, U32 off, TextRopePath* path, TextNodeHdl* leaf, U32* local, U32* base) {
    if (path->frames == nullptr) return false;
    path->depth = 0;
    U32 total = node_units_of(sys, root);
    if (off > total) return false;
    U32 seek = off;
    if (off == total && total > 0) seek = total - 1u;
    TextNodeHdl cur = root;
    U32 walked = 0;
    while (true) {
        U8* bytes = text_rope_node_bytes(sys, cur);
        if (bytes == nullptr) return false;
        if (is_leaf_kind(segment_record_kind(bytes))) {
            *leaf = cur;
            *base = walked;
            *local = off - walked;
            if (*local > node_units_of(sys, cur)) *local = node_units_of(sys, cur);
            return true;
        }
        if (!is_internal_kind(segment_record_kind(bytes)) || path->depth >= kFramePathMax) return false;
        U32 count = live_child_count(bytes);
        U32 child = count;
        for (U32 i = 0; i < count; i++) {
            U32 units = node_units_of(sys, child_hdl_of(sys, bytes, i));
            if (seek < walked + units || i + 1u == count) {
                child = i;
                break;
            }
            walked += units;
        }
        if (child == count) return false;
        path->frames[path->depth].node = cur;
        path->frames[path->depth].child = child;
        path->depth += 1u;
        cur = child_hdl_of(sys, bytes, child);
    }
}


static TextNodeHdl leaf_prefix(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl leaf, U32 keep) {
    TextNodeHdl none{};
    if (keep == 0) return none;
    U8* bytes = text_rope_node_bytes(sys, leaf);
    SliceLink slice{};
    U32 local = 0;
    if (bytes == nullptr || !leaf_slice_at(bytes, 0, &slice, &local)) return none;
    return make_slice(sys, rec, slice.rec, slice.off, keep);
}


static TextNodeHdl leaf_suffix(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl leaf, U32 skip) {
    TextNodeHdl none{};
    U32 len = node_units_of(sys, leaf);
    if (skip >= len) return none;
    U8* bytes = text_rope_node_bytes(sys, leaf);
    SliceLink slice{};
    U32 local = 0;
    if (bytes == nullptr || !leaf_slice_at(bytes, skip, &slice, &local)) return none;
    return make_slice(sys, rec, slice.rec, slice.off + local, len - skip);
}


static void replace_path_leaf(TextDocumentSystem* sys, TextRopeRec* rec, TextRopePath* path, TextNodeHdl leaf) {
    if (path->depth == 0) {
        rec->root = leaf;
        return;
    }
    TextNodeHdl parent = path->frames[path->depth - 1u].node;
    set_child_hdl(sys, text_rope_node_bytes(sys, parent), path->frames[path->depth - 1u].child, leaf);
}


static bool drop_child_range(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl* node, U32 first, U32 last) {
    if (!writable_node(sys, rec, node)) return false;
    U8* bytes = text_rope_node_bytes(sys, *node);
    if (bytes == nullptr || !is_internal_kind(segment_record_kind(bytes))) return false;
    U32 count = live_child_count(bytes);
    if (first > last || last >= count) return true;
    TextNodeHdl kept[3];
    U32 kn = 0;
    for (U32 i = 0; i < count; i++) {
        TextNodeHdl child = child_hdl_of(sys, bytes, i);
        if (i >= first && i <= last) {
            free_hdl(sys, rec, child);
            continue;
        }
        kept[kn++] = child;
    }
    if (kn == 0) return clear_internal(sys, rec, node);
    return rewrite_internal(sys, rec, node, kept, kn);
}


static U32 rope_join_layer(const TextRopePath* start, const TextRopePath* end) {
    U32 join = 0;
    U32 limit = start->depth < end->depth ? start->depth : end->depth;
    while (join + 1u < limit && start->frames[join].node.v == end->frames[join].node.v) join++;
    if (join > 0 && start->frames[join].node.v != end->frames[join].node.v) join--;
    return join;
}

static bool rope_delete_span(TextDocumentSystem* sys, TextRopeRec* rec, U32 off, U32 end, FramePath* start_frames, FramePath* end_frames) {
    if (text_node_hdl_is_none(rec->root)) return off == 0 && end == 0;
    TextNodeHdl root = rec->root;
    TextRopePath start_path{};
    TextRopePath end_path{};
    path_bind(&start_path, start_frames);
    path_bind(&end_path, end_frames);
    TextNodeHdl start_leaf{};
    TextNodeHdl end_leaf{};
    U32 start_local = 0;
    U32 end_local = 0;
    U32 start_base = 0;
    U32 end_base = 0;
    if (!descend_offset(sys, root, off, &start_path, &start_leaf, &start_local, &start_base)) return false;
    U8 end_at_eof = end == rec->units;
    if (!end_at_eof) {
        if (!descend_offset(sys, root, end, &end_path, &end_leaf, &end_local, &end_base)) return false;
    } else {
        if (!descend_offset(sys, root, rec->units, &end_path, &end_leaf, &end_local, &end_base)) return false;
        end_local = node_units_of(sys, end_leaf);
    }
    if (!path_make_writable(sys, rec, &start_path)) return false;
    root = rec->root;
    if (!descend_offset(sys, root, off, &start_path, &start_leaf, &start_local, &start_base)) return false;
    if (!end_at_eof) {
        if (!descend_offset(sys, root, end, &end_path, &end_leaf, &end_local, &end_base)) return false;
    } else {
        if (!descend_offset(sys, root, rec->units, &end_path, &end_leaf, &end_local, &end_base)) return false;
        end_local = node_units_of(sys, end_leaf);
    }
    if (!path_make_writable(sys, rec, &end_path)) return false;
    root = rec->root;
    if (!descend_offset(sys, root, off, &start_path, &start_leaf, &start_local, &start_base)) return false;
    if (!end_at_eof) {
        if (!descend_offset(sys, root, end, &end_path, &end_leaf, &end_local, &end_base)) return false;
    } else {
        if (!descend_offset(sys, root, rec->units, &end_path, &end_leaf, &end_local, &end_base)) return false;
        end_local = node_units_of(sys, end_leaf);
    }

    U8 same_leaf = start_leaf.v == end_leaf.v;
    if (same_leaf) {
        U32 leaf_n = node_units_of(sys, start_leaf);
        U32 keep = start_local + (end_local < leaf_n ? leaf_n - end_local : 0);
        if (keep == 0) {
            if (start_path.depth == 0) {
                free_hdl(sys, rec, start_leaf);
                rec->root = text_node_hdl_none();
                rec->units = 0;
                return true;
            }
            TextNodeHdl parent = start_path.frames[start_path.depth - 1u].node;
            if (!drop_child_range(sys, rec, &parent, start_path.frames[start_path.depth - 1u].child, start_path.frames[start_path.depth - 1u].child)) return false;
            start_path.frames[start_path.depth - 1u].node = parent;
            if (start_path.depth == 1) rec->root = parent;
            free_hdl(sys, rec, start_leaf);
            if (!repair_underfull(sys, rec, &start_path, start_path.depth)) return false;
        } else if (start_local > 0 && end_local < leaf_n) {
            TextNodeHdl pre = leaf_prefix(sys, rec, start_leaf, start_local);
            TextNodeHdl suf = leaf_suffix(sys, rec, start_leaf, end_local);
            if (text_node_hdl_is_none(pre) || text_node_hdl_is_none(suf)) return false;
            replace_path_leaf(sys, rec, &start_path, pre);
            U32 leaf_index = 0;
            for (U32 i = 0; i < start_path.depth; i++) {
                TextNodeHdl node = start_path.frames[i].node;
                U8* bytes = text_rope_node_bytes(sys, node);
                for (U32 c = 0; c < start_path.frames[i].child; c++) leaf_index += node_leaves_of(sys, child_hdl_of(sys, bytes, c));
            }
            if (!rope_insert_leaf_hdl(sys, rec, leaf_index + 1u, suf, start_frames)) return false;
            free_hdl(sys, rec, start_leaf);
            refresh_path(sys, &start_path);
        } else {
            TextNodeHdl next = start_local > 0 ? leaf_prefix(sys, rec, start_leaf, start_local) : leaf_suffix(sys, rec, start_leaf, end_local);
            if (text_node_hdl_is_none(next)) return false;
            replace_path_leaf(sys, rec, &start_path, next);
            free_hdl(sys, rec, start_leaf);
            refresh_path(sys, &start_path);
        }
        rec->units = text_node_hdl_is_none(rec->root) ? 0 : node_units_of(sys, rec->root);
        return true;
    }

    U8 drop_start = start_local == 0;
    U8 drop_end = end_local >= node_units_of(sys, end_leaf);
    U8 keep_end = !drop_end && end_local == 0;
    if (!drop_start) {
        TextNodeHdl pre = leaf_prefix(sys, rec, start_leaf, start_local);
        if (text_node_hdl_is_none(pre)) return false;
        replace_path_leaf(sys, rec, &start_path, pre);
        free_hdl(sys, rec, start_leaf);
    }
    if (!drop_end && !keep_end) {
        TextNodeHdl suf = leaf_suffix(sys, rec, end_leaf, end_local);
        if (text_node_hdl_is_none(suf)) return false;
        replace_path_leaf(sys, rec, &end_path, suf);
        free_hdl(sys, rec, end_leaf);
    }

    if (start_path.depth >= 1 && end_path.depth >= 1 && start_path.frames[start_path.depth - 1u].node.v == end_path.frames[end_path.depth - 1u].node.v) {
        TextNodeHdl parent = start_path.frames[start_path.depth - 1u].node;
        U32 left = start_path.frames[start_path.depth - 1u].child;
        U32 right = end_path.frames[end_path.depth - 1u].child;
        U32 first = drop_start ? left : left + 1u;
        U32 last = drop_end ? right : (keep_end ? right : right - 1u);
        if (keep_end) last = right - 1u;
        if (!keep_end && !drop_end) last = right - 1u;
        if (first <= last) {
            if (!drop_child_range(sys, rec, &parent, first, last)) return false;
            start_path.frames[start_path.depth - 1u].node = parent;
            if (start_path.depth == 1) rec->root = parent;
        }
    } else {
        if (start_path.depth >= 1) {
            TextNodeHdl parent = start_path.frames[start_path.depth - 1u].node;
            U8* bytes = text_rope_node_bytes(sys, parent);
            U32 count = live_child_count(bytes);
            U32 left = start_path.frames[start_path.depth - 1u].child;
            U32 first = drop_start ? left : left + 1u;
            if (first < count) {
                if (!drop_child_range(sys, rec, &parent, first, count - 1u)) return false;
                start_path.frames[start_path.depth - 1u].node = parent;
            }
        }
        if (end_path.depth >= 1) {
            TextNodeHdl parent = end_path.frames[end_path.depth - 1u].node;
            U32 right = end_path.frames[end_path.depth - 1u].child;
            U32 last = drop_end ? right : (end_local == 0 ? (right == 0 ? 0xffffffffu : right - 1u) : right - 1u);
            if (last != 0xffffffffu) {
                if (!drop_child_range(sys, rec, &parent, 0, last)) return false;
                end_path.frames[end_path.depth - 1u].node = parent;
            }
        }
        U32 join = rope_join_layer(&start_path, &end_path);
        for (U32 layer = start_path.depth - 1u; layer > join + 1u; layer--) {
            TextNodeHdl node = start_path.frames[layer - 1u].node;
            U8* bytes = text_rope_node_bytes(sys, node);
            U32 count = live_child_count(bytes);
            U32 child = start_path.frames[layer - 1u].child;
            if (child + 1u < count) {
                if (!drop_child_range(sys, rec, &node, child + 1u, count - 1u)) return false;
                start_path.frames[layer - 1u].node = node;
            }
        }
        for (U32 layer = end_path.depth - 1u; layer > join + 1u; layer--) {
            TextNodeHdl node = end_path.frames[layer - 1u].node;
            U32 child = end_path.frames[layer - 1u].child;
            if (child > 0) {
                if (!drop_child_range(sys, rec, &node, 0, child - 1u)) return false;
                end_path.frames[layer - 1u].node = node;
            }
        }
        if (join < start_path.depth && join < end_path.depth) {
            TextNodeHdl node = start_path.frames[join].node;
            U32 left = start_path.frames[join].child;
            U32 right = end_path.frames[join].child;
            if (right > left + 1u) {
                if (!drop_child_range(sys, rec, &node, left + 1u, right - 1u)) return false;
                start_path.frames[join].node = node;
                if (join == 0) rec->root = node;
            }
        }
    }

    rec->units = text_node_hdl_is_none(rec->root) ? 0 : node_units_of(sys, rec->root);
    return true;
}

static bool rope_find_bad(TextDocumentSystem* sys, TextNodeHdl root, TextRopePath* path, U8* empty) {
    FramePath stack[kFramePathMax];
    U32 next[kFramePathMax];
    U32 sp = 0;
    path->depth = 0;
    stack[sp] = FramePath{root, 0};
    next[sp] = 0;
    sp += 1u;
    while (sp > 0) {
        FramePath* frame = &stack[sp - 1u];
        U8* bytes = text_rope_node_bytes(sys, frame->node);
        if (bytes == nullptr || !is_internal_kind(segment_record_kind(bytes))) {
            sp -= 1u;
            continue;
        }
        U32 count = live_child_count(bytes);
        if (next[sp - 1u] >= count) {
            sp -= 1u;
            continue;
        }
        U32 i = next[sp - 1u];
        next[sp - 1u] = i + 1u;
        TextNodeHdl child = text_rope_child(sys, frame->node, i);
        U8* child_bytes = text_rope_node_bytes(sys, child);
        if (child_bytes == nullptr || !is_internal_kind(segment_record_kind(child_bytes))) continue;
        U32 child_count = live_child_count(child_bytes);
        if (child_count < 2) {
            path->depth = sp + 1u;
            for (U32 d = 0; d < sp; d++) path->frames[d] = stack[d];
            path->frames[sp - 1u].child = i;
            path->frames[sp] = FramePath{child, 0};
            *empty = child_count == 0;
            return true;
        }
        if (sp < kFramePathMax) {
            stack[sp] = FramePath{child, 0};
            next[sp] = 0;
            sp += 1u;
        }
    }
    return false;
}


static bool rope_rebalance(TextDocumentSystem* sys, TextRopeRec* rec) {
    for (U32 pass = 0; pass < 256u; pass++) {
        if (text_node_hdl_is_none(rec->root)) {
            rec->units = 0;
            return true;
        }
        TextNodeHdl root = rec->root;
        U8* root_bytes = text_rope_node_bytes(sys, root);
        if (root_bytes == nullptr) return false;
        if (is_leaf_kind(segment_record_kind(root_bytes))) {
            rec->units = node_units_of(sys, root);
            return true;
        }
        U32 root_count = live_child_count(root_bytes);
        if (root_count == 0) {
            free_hdl(sys, rec, root);
            rec->root = text_node_hdl_none();
            rec->units = 0;
            return true;
        }
        if (root_count == 1) {
            TextNodeHdl only = text_rope_child(sys, root, 0);
            rec->root = only;
            free_hdl(sys, rec, root);
            continue;
        }
        FramePath frames[kFramePathMax];
        TextRopePath path{};
        path_bind(&path, frames);
        U8 empty = 0;
        if (!rope_find_bad(sys, root, &path, &empty)) {
            rec->units = node_units_of(sys, root);
            return true;
        }
        if (empty) {
            U32 parent_i = path.depth - 2u;
            TextNodeHdl parent = path.frames[parent_i].node;
            U32 child = path.frames[parent_i].child;
            if (!drop_child_range(sys, rec, &parent, child, child)) return false;
            if (parent_i == 0) rec->root = parent;
            continue;
        }
        if (!repair_underfull(sys, rec, &path, path.depth)) return false;
    }
    rec->units = text_node_hdl_is_none(rec->root) ? 0 : node_units_of(sys, rec->root);
    return true;
}


bool text_system_rope_delete(TextDocumentSystem* sys, TextRopeId id, U32 off, U32 len) {
    FramePath change_stack[kFramePathMax];
    FramePath end_stack[kFramePathMax];
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return false;
    TextRecId none = text_rec_none();
    return rope_splice(sys, rec, off, len, none, change_stack, end_stack);
}

bool text_system_rope_check(TextDocumentSystem* sys, TextRopeId id, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) {
        err_set(err, err_cap, "rope");
        return false;
    }
    TextNodeHdl root = rec->root;
    return text_rope_check_root(sys, root, rec->units, err, err_cap);
}

bool text_system_rope_set_persist(TextDocumentSystem* sys, TextRopeId id) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return false;
    rec->persist = 1;
    if (rec->write_version == 0) rec->write_version = 1;
    return true;
}

U32 text_system_rope_version(TextDocumentSystem* sys, TextRopeId id) {
    TextRopeRec* rec = rope_live(sys, id);
    return rec == nullptr ? 0 : rec->write_version;
}

U32 text_system_rope_versions(TextDocumentSystem* sys, TextRopeId id) {
    TextRopeRec* rec = rope_live(sys, id);
    return rec == nullptr ? 0 : rec->versions;
}

bool text_system_rope_publish(TextDocumentSystem* sys, TextRopeId id) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return false;
    rec->persist = 1;
    U32 slot = rope_ver_slot_alloc(&sys->rope_ver_table);
    if (slot == text_rope_none_index() || slot == text_rope_reserved_index()) return false;
    TextRopeVer* ver = &rope_vers(&sys->rope_ver_table)[slot];
    U32 gen = ver->gen == 0 ? 1 : ver->gen;
    pe::mem_set(ver, 0, sizeof(TextRopeVer));
    ver->gen = gen;
    ver->live = 1;
    ver->root = rec->root;
    ver->version = rec->write_version;
    ver->units = rec->units;
    ver->next_free = text_rope_none_index();
    if (rec->versions == 0) {
        ver->prev = slot;
        ver->next = slot;
        rec->ver_head = slot;
    } else {
        TextRopeVer* head = &rope_vers(&sys->rope_ver_table)[rec->ver_head];
        TextRopeVer* tail = &rope_vers(&sys->rope_ver_table)[head->prev];
        ver->prev = head->prev;
        ver->next = rec->ver_head;
        tail->next = slot;
        head->prev = slot;
    }
    rec->versions += 1u;
    rec->write_version += 1u;
    sys->rope_ver_table.used += 1u;
    return true;
}

U32 text_system_rope_version_units(TextDocumentSystem* sys, TextRopeId id, U32 version) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return 0;
    if (version == rec->write_version) return rec->units;
    TextRopeVer* ver = find_version(sys, rec, version);
    return ver == nullptr ? 0 : ver->units;
}

U32 text_system_rope_version_read(TextDocumentSystem* sys, TextRopeId id, U32 version, U32 off, void* out, U32 out_size) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return 0;
    TextNodeHdl root = rec->root;
    if (version != rec->write_version) {
        TextRopeVer* ver = find_version(sys, rec, version);
        if (ver == nullptr) return 0;
        root = ver->root;
    }
    if (text_node_hdl_is_none(root)) return 0;
    return root_read(sys, root, off, out, out_size);
}

TextNodeHdl text_system_rope_root(TextDocumentSystem* sys, TextRopeId id) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return text_node_hdl_none();
    return rec->root;
}

TextNodeHdl text_system_rope_version_root(TextDocumentSystem* sys, TextRopeId id, U32 version) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return text_node_hdl_none();
    if (version == rec->write_version) return rec->root;
    TextRopeVer* ver = find_version(sys, rec, version);
    if (ver == nullptr) return text_node_hdl_none();
    return ver->root;
}

static void rec_bind(ArcState* state, TextDocumentSystem* sys) {
    state->text = *sys;
    state->text.table.arena = &state->text.recs;
    state->text.doc_table.arena = &state->text.docs;
    state->text.root_table.arena = &state->text.roots;
    state->text.rope_table.arena = &state->text.ropes;
    state->text.rope_ver_table.arena = &state->text.rope_vers;
}

static void rec_unbind(TextDocumentSystem* sys, ArcState* state) {
    *sys = state->text;
    sys->table.arena = &sys->recs;
    sys->doc_table.arena = &sys->docs;
    sys->root_table.arena = &sys->roots;
    sys->rope_table.arena = &sys->ropes;
    sys->rope_ver_table.arena = &sys->rope_vers;
}

TextRecId text_system_rec_alloc(TextDocumentSystem* sys, U64 size) {
    TextRecId none = text_rec_none();
    if (sys == nullptr) return none;
    ArcState state{};
    rec_bind(&state, sys);
    TextRecId id = text_rec_alloc(&state, size);
    rec_unbind(sys, &state);
    return id;
}

U64 text_system_rec_write(TextDocumentSystem* sys, TextRecId id, U64 off, const void* in, U64 in_size) {
    if (sys == nullptr) return 0;
    ArcState state{};
    rec_bind(&state, sys);
    U64 n = text_rec_write(&state, id, off, in, in_size);
    rec_unbind(sys, &state);
    return n;
}

U64 text_system_rec_read(TextDocumentSystem* sys, TextRecId id, U64 off, void* out, U64 out_size) {
    if (sys == nullptr) return 0;
    ArcState state{};
    rec_bind(&state, sys);
    U64 n = text_rec_read(&state, id, off, out, out_size);
    rec_unbind(sys, &state);
    return n;
}

U64 text_system_rec_size(TextDocumentSystem* sys, TextRecId id) {
    if (sys == nullptr) return 0;
    ArcState state{};
    rec_bind(&state, sys);
    U64 n = text_rec_size(&state, id);
    rec_unbind(sys, &state);
    return n;
}

static bool rope_arena_ok(const pe::EcsArena* arena, U32 cap, U32 slots, U32 rec_size, char* err, U32 err_cap, const char* arena_msg, const char* cap_msg) {
    if (arena == nullptr || arena->ptr == nullptr) {
        err_set(err, err_cap, arena_msg);
        return false;
    }
    if (arena->fd < 0 || arena->cap < 4096u || (arena->cap & 4095u) != 0 || arena->used != arena->cap) {
        err_set(err, err_cap, arena_msg);
        return false;
    }
    if (cap == 0 || cap > (U32)(arena->cap / rec_size) || slots == 0 || slots > cap) {
        err_set(err, err_cap, cap_msg);
        return false;
    }
    return true;
}

bool text_rope_table_check_invariants(ArcState* state, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (state == nullptr) {
        err_set(err, err_cap, "null");
        return false;
    }
    const TextRopeTable* table = &state->text.rope_table;
    if (!rope_arena_ok(table->arena, table->cap, table->slots, (U32)sizeof(TextRopeRec), err, err_cap, "rope arena", "rope cap")) return false;
    const TextRopeRec* rec = rope_recs(table);
    if (rec[0].gen != 0 || rec[0].live != 0 || rec[0].next_free != text_rope_none_index() || rec[0].ver_head != text_rope_none_index()) {
        err_set(err, err_cap, "rope reserved");
        return false;
    }
    U32 live_ropes = 0;
    U32 free_ropes = 0;
    for (U32 i = 1; i < table->slots; i++) {
        if (rec[i].live != 0) {
            live_ropes += 1u;
            if (rec[i].gen == 0 || rec[i].next_free != text_rope_none_index()) {
                err_set(err, err_cap, "rope live");
                return false;
            }
            if (rec[i].versions == 0 && rec[i].ver_head != text_rope_none_index()) {
                err_set(err, err_cap, "rope versions");
                return false;
            }
            if (rec[i].versions != 0) {
                if (rec[i].ver_head == text_rope_none_index() || rec[i].ver_head == text_rope_reserved_index() || rec[i].ver_head >= state->text.rope_ver_table.slots) {
                    err_set(err, err_cap, "rope versions");
                    return false;
                }
                TextRopeVer* vers = rope_vers(&state->text.rope_ver_table);
                U32 cur = rec[i].ver_head;
                for (U32 seen = 0; seen < rec[i].versions; seen++) {
                    if (cur == 0 || cur >= state->text.rope_ver_table.slots || vers[cur].live == 0) {
                        err_set(err, err_cap, "rope versions");
                        return false;
                    }
                    if (vers[cur].next >= state->text.rope_ver_table.slots || vers[cur].prev >= state->text.rope_ver_table.slots) {
                        err_set(err, err_cap, "rope versions");
                        return false;
                    }
                    if (vers[vers[cur].next].prev != cur || vers[vers[cur].prev].next != cur) {
                        err_set(err, err_cap, "rope versions");
                        return false;
                    }
                    cur = vers[cur].next;
                }
                if (cur != rec[i].ver_head) {
                    err_set(err, err_cap, "rope versions");
                    return false;
                }
            }
        } else if (rec[i].gen != 0) {
            free_ropes += 1u;
            if (rec[i].versions != 0 || rec[i].ver_head != text_rope_none_index()) {
                err_set(err, err_cap, "rope free");
                return false;
            }
        } else if (rec[i].versions != 0 || rec[i].ver_head != text_rope_none_index() || rec[i].next_free != text_rope_none_index()) {
            err_set(err, err_cap, "rope retired");
            return false;
        }
    }
    U32 free_walk = 0;
    U32 head = table->free_head;
    while (head != text_rope_none_index()) {
        if (head == 0 || head >= table->slots || rec[head].live != 0 || rec[head].gen == 0) {
            err_set(err, err_cap, "rope free list");
            return false;
        }
        free_walk += 1u;
        if (free_walk > table->slots) {
            err_set(err, err_cap, "rope free cycle");
            return false;
        }
        head = rec[head].next_free;
    }
    if (live_ropes != table->used || free_walk != table->free || free_ropes != table->free) {
        err_set(err, err_cap, "rope stats");
        return false;
    }
    return true;
}

bool text_rope_ver_table_check_invariants(ArcState* state, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    if (state == nullptr) {
        err_set(err, err_cap, "null");
        return false;
    }
    TextRopeVerTable* table = &state->text.rope_ver_table;
    if (!rope_arena_ok(table->arena, table->cap, table->slots, (U32)sizeof(TextRopeVer), err, err_cap, "rope ver arena", "rope ver cap")) return false;
    TextRopeVer* rec = rope_vers(table);
    if (rec[0].gen != 0 || rec[0].live != 0 || rec[0].next_free != text_rope_none_index() || rec[0].prev != text_rope_none_index() || rec[0].next != text_rope_none_index()) {
        err_set(err, err_cap, "rope ver reserved");
        return false;
    }
    U32 live_vers = 0;
    U32 free_vers = 0;
    for (U32 i = 1; i < table->slots; i++) {
        if (rec[i].live != 0) {
            live_vers += 1u;
            if (rec[i].gen == 0 || rec[i].next_free != text_rope_none_index()) {
                err_set(err, err_cap, "rope ver live");
                return false;
            }
            if (rec[i].prev == 0 || rec[i].next == 0 || rec[i].prev >= table->slots || rec[i].next >= table->slots || rec[rec[i].prev].live == 0 || rec[rec[i].next].live == 0) {
                err_set(err, err_cap, "rope ver links");
                return false;
            }
        } else if (rec[i].gen != 0) {
            free_vers += 1u;
            if (rec[i].prev != text_rope_none_index() || rec[i].next != text_rope_none_index()) {
                err_set(err, err_cap, "rope ver free");
                return false;
            }
        } else if (rec[i].prev != text_rope_none_index() || rec[i].next != text_rope_none_index() || rec[i].next_free != text_rope_none_index()) {
            err_set(err, err_cap, "rope ver retired");
            return false;
        }
    }
    U32 free_walk = 0;
    U32 head = table->free_head;
    while (head != text_rope_none_index()) {
        if (head == 0 || head >= table->slots || rec[head].live != 0 || rec[head].gen == 0) {
            err_set(err, err_cap, "rope ver free list");
            return false;
        }
        free_walk += 1u;
        if (free_walk > table->slots) {
            err_set(err, err_cap, "rope ver free cycle");
            return false;
        }
        head = rec[head].next_free;
    }
    if (live_vers != table->used || free_walk != table->free || free_vers != table->free) {
        err_set(err, err_cap, "rope ver stats");
        return false;
    }
    U32 owned = 0;
    const TextRopeRec* ropes = rope_recs(&state->text.rope_table);
    for (U32 i = 1; i < state->text.rope_table.slots; i++) {
        if (ropes[i].live == 0) continue;
        owned += ropes[i].versions;
    }
    if (owned != live_vers) {
        err_set(err, err_cap, "rope ver owner");
        return false;
    }
    return true;
}

}
