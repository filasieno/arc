#include "text_rope.hpp"
#include "text_rec_store.hpp"
#include "text_rope_store.hpp"

#include "pe/mem.hpp"

namespace piecetable3 {

static bool rope_rebalance(TextDocumentSystem* sys, TextRopeRec* rec);
static bool rope_delete_span(TextDocumentSystem* sys, TextRopeRec* rec, U32 off, U32 end, FramePath* start_frames, FramePath* end_frames);
static bool descend_offset(TextDocumentSystem* sys, TextNodeHdl root, U32 off, TextRopePath* path, TextNodeHdl* leaf, U32* local, U32* base);
static TextNodeHdl leaf_prefix(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl leaf, U32 keep);
static TextNodeHdl leaf_suffix(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl leaf, U32 skip);
static void replace_path_leaf(TextDocumentSystem* sys, TextRopeRec* rec, TextRopePath* path, TextNodeHdl leaf);

static_assert(sizeof(TextLink) == 24, "TextLink");
static_assert(sizeof(TextInlineNode) == 48, "TextInlineNode");
static_assert(sizeof(TextSliceNode) == 48, "TextSliceNode");
static_assert(sizeof(RopeNode2) == 128, "TextNode2");
static_assert(sizeof(RopeNode3) == 128, "TextNode3");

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
    SegmentId seg = text_node_hdl_segment(sys->hdls, hdl);
    U32 off = text_node_hdl_offset(sys->hdls, hdl);
    return segment_pool_at(sys->segs, seg, off);
}

TextNodeHeader* text_rope_node_header(TextDocumentSystem* sys, TextNodeHdl hdl) {
    return (TextNodeHeader*)text_rope_node_bytes(sys, hdl);
}

static U32 node_stamp(TextRopeRec* rec) {
    if (rec != nullptr && rec->persist != 0) return rec->write_version;
    return 1;
}

static bool is_leaf_type(U8 type) {
    return type == TextNodeSlice;
}

static bool is_internal_type(U8 type) {
    return type == TextNode2 || type == TextNode3;
}

static U32 internal_count_of(U8 type) {
    if (type == TextNode2) return 2;
    if (type == TextNode3) return 3;
    return 0;
}

static TextLink* internal_links_of(U8* bytes, U8 type) {
    if (type == TextNode2) return ((RopeNode2*)bytes)->child;
    return ((RopeNode3*)bytes)->child;
}

static U32 live_child_count(U8* bytes, U8 type) {
    U32 cap = internal_count_of(type);
    TextLink* links = internal_links_of(bytes, type);
    U32 n = 0;
    for (U32 i = 0; i < cap; i++) {
        if (!text_node_hdl_is_none(links[i].target)) n += 1u;
    }
    return n;
}

static U32 leaf_len(TextDocumentSystem* sys, U8* bytes, TextNodeHeader* header) {
    (void)sys;
    if (text_node_header_type(header) == TextNodeSlice) return ((TextSliceNode*)bytes)->len;
    return 0;
}

static U32 node_units_of(TextDocumentSystem* sys, TextNodeHdl hdl) {
    U8* bytes = text_rope_node_bytes(sys, hdl);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr) return 0;
    if (is_leaf_type(text_node_header_type(header))) return leaf_len(sys, bytes, header);
    if (text_node_header_type(header) == TextNode2) return ((RopeNode2*)bytes)->units;
    if (text_node_header_type(header) == TextNode3) return ((RopeNode3*)bytes)->units;
    return 0;
}

static U32 node_leaves_of(TextDocumentSystem* sys, TextNodeHdl hdl) {
    U8* bytes = text_rope_node_bytes(sys, hdl);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr) return 0;
    if (is_leaf_type(text_node_header_type(header))) return 1;
    U32 count = live_child_count(bytes, text_node_header_type(header));
    TextLink* links = internal_links_of(bytes, text_node_header_type(header));
    U32 leaves = 0;
    for (U32 i = 0; i < count; i++) leaves += links[i].leaves;
    return leaves;
}

static U32 node_height_of(TextDocumentSystem* sys, TextNodeHdl hdl) {
    FramePath stack[kFramePathMax];
    U32 sp = 0;
    U32 height = 0;
    U8* bytes = text_rope_node_bytes(sys, hdl);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr) return 0;
    if (is_leaf_type(text_node_header_type(header))) return 0;
    stack[sp++] = FramePath{hdl, 1};
    while (sp > 0) {
        FramePath frame = stack[--sp];
        U8* node = text_rope_node_bytes(sys, frame.node);
        TextNodeHeader* node_header = (TextNodeHeader*)node;
        if (node_header == nullptr || !is_internal_type(text_node_header_type(node_header))) continue;
        if (frame.child > kFramePathMax) return height;
        if (frame.child > height) height = frame.child;
        U32 count = live_child_count(node, text_node_header_type(node_header));
        TextLink* links = internal_links_of(node, text_node_header_type(node_header));
        for (U32 i = 0; i < count; i++) {
            U8* child = text_rope_node_bytes(sys, links[i].target);
            TextNodeHeader* child_header = (TextNodeHeader*)child;
            if (child_header == nullptr || is_leaf_type(text_node_header_type(child_header))) continue;
            if (sp >= kFramePathMax) return height;
            stack[sp++] = FramePath{links[i].target, frame.child + 1u};
        }
    }
    return height;
}

U32 text_rope_link_units(TextDocumentSystem* sys, TextLink link) {
    return text_node_hdl_is_none(link.target) ? 0 : node_units_of(sys, link.target);
}

U32 text_rope_link_leaves(TextDocumentSystem* sys, TextLink link) {
    (void)sys;
    return link.leaves;
}

U8 text_rope_kind(TextDocumentSystem* sys, TextNodeHdl node) {
    TextNodeHeader* header = text_rope_node_header(sys, node);
    return header == nullptr ? 0 : text_node_header_type(header);
}

U32 text_rope_child_count(TextDocumentSystem* sys, TextNodeHdl node) {
    TextNodeHeader* header = text_rope_node_header(sys, node);
    if (header == nullptr) return 0;
    U8* bytes = text_rope_node_bytes(sys, node);
    return live_child_count(bytes, text_node_header_type(header));
}

TextNodeHdl text_rope_child(TextDocumentSystem* sys, TextNodeHdl node, U32 index) {
    TextNodeHdl none{};
    U8* bytes = text_rope_node_bytes(sys, node);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr || !is_internal_type(text_node_header_type(header))) return none;
    U32 count = live_child_count(bytes, text_node_header_type(header));
    if (index >= count) return none;
    return internal_links_of(bytes, text_node_header_type(header))[index].target;
}

static TextLink make_link(TextDocumentSystem* sys, TextNodeHdl hdl) {
    TextLink link{};
    TextNodeHeader* header = text_rope_node_header(sys, hdl);
    if (header == nullptr) return link;
    if (text_node_header_type(header) == TextNodeSlice) link.kind = TextLinkSlice;
    else if (text_node_header_type(header) == TextNode2) link.kind = TextLinkNode2;
    else if (text_node_header_type(header) == TextNode3) link.kind = TextLinkNode3;
    link.units = node_units_of(sys, hdl);
    link.leaves = node_leaves_of(sys, hdl);
    link.target = hdl;
    return link;
}

static void free_hdl(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl hdl) {
    if (rec != nullptr && rec->persist != 0) return;
    if (sys == nullptr || text_node_hdl_is_none(hdl)) return;
    text_node_hdl_free(sys->hdls, hdl);
}

static TextNodeHdl make_slice(TextDocumentSystem* sys, TextRopeRec* rec, TextRecId id, U32 start, U32 len) {
    TextNodeHdl none{};
    U64 size = text_system_rec_size(sys, id);
    if (len == 0 || start + len > size) return none;
    TextNodeHdl hdl = text_node_create(sys->segs, sys->hdls, TextNodeSlice, 48, node_stamp(rec));
    if (text_node_hdl_is_none(hdl)) return none;
    TextSliceNode* node = (TextSliceNode*)text_rope_node_bytes(sys, hdl);
    if (node == nullptr) return none;
    node->rec = id;
    node->start = start;
    node->len = len;
    node->units = len;
    node->eol = 0;
    node->refs = 1;
    return hdl;
}

static TextNodeHdl copy_node(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl src) {
    TextNodeHdl none{};
    U8* old = text_rope_node_bytes(sys, src);
    TextNodeHeader* header = (TextNodeHeader*)old;
    if (header == nullptr) return none;
    TextNodeHdl hdl = text_node_create(sys->segs, sys->hdls, (TextNodeType)text_node_header_type(header), text_node_header_bytes(header), node_stamp(rec));
    if (text_node_hdl_is_none(hdl)) return none;
    U8* dst = text_rope_node_bytes(sys, hdl);
    if (dst == nullptr) return none;
    pe::mem_copy(dst, old, text_node_header_bytes(header));
    TextNodeHeader* out = (TextNodeHeader*)dst;
    out->version = node_stamp(rec);
    text_node_header_set_self(out, hdl.v);
    text_node_header_set_gc_next(out, 0);
    return hdl;
}

static bool writable_node(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl* hdl) {
    TextNodeHeader* header = text_rope_node_header(sys, *hdl);
    if (header == nullptr) return false;
    if (rec->persist == 0 || header->version == rec->write_version) return true;
    TextNodeHdl copy = copy_node(sys, rec, *hdl);
    if (text_node_hdl_is_none(copy)) return false;
    *hdl = copy;
    return true;
}

static TextNodeHdl make_internal(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl* kids, U32 count) {
    TextNodeHdl none{};
    if (count != 2 && count != 3) return none;
    TextNodeType type = count == 2 ? TextNode2 : TextNode3;
    TextNodeHdl hdl = text_node_create(sys->segs, sys->hdls, type, 128, node_stamp(rec));
    if (text_node_hdl_is_none(hdl)) return none;
    U8* bytes = text_rope_node_bytes(sys, hdl);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr) return none;
    TextLink* links = internal_links_of(bytes, (U8)type);
    U32 units = 0;
    for (U32 i = 0; i < count; i++) {
        links[i] = make_link(sys, kids[i]);
        units += links[i].units;
    }
    if (type == TextNode2) ((RopeNode2*)bytes)->units = units;
    else ((RopeNode3*)bytes)->units = units;
    text_node_header_set_type(header, (U32)type);
    return hdl;
}

static bool rewrite_internal(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl* node, TextNodeHdl* kids, U32 count) {
    if (!writable_node(sys, rec, node)) return false;
    U8* bytes = text_rope_node_bytes(sys, *node);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr) return false;
    if (count != 2 && count != 3) return false;
    text_node_header_set_type(header, count == 2 ? (U32)TextNode2 : (U32)TextNode3);
    text_node_header_set_bytes(header, 128);
    TextLink* links = internal_links_of(bytes, text_node_header_type(header));
    U32 units = 0;
    pe::mem_set(links, 0, sizeof(TextLink) * 3u);
    for (U32 i = 0; i < count; i++) {
        links[i] = make_link(sys, kids[i]);
        units += links[i].units;
    }
    if (text_node_header_type(header) == TextNode2) ((RopeNode2*)bytes)->units = units;
    else ((RopeNode3*)bytes)->units = units;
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
        TextNodeHeader* header = text_rope_node_header(sys, cur);
        if (header == nullptr) return false;
        if (is_leaf_type(text_node_header_type(header))) {
            *leaf = cur;
            return remain == 0;
        }
        if (!is_internal_type(text_node_header_type(header)) || path->depth >= kFramePathMax) return false;
        U8* bytes = text_rope_node_bytes(sys, cur);
        U32 count = live_child_count(bytes, text_node_header_type(header));
        TextLink* links = internal_links_of(bytes, text_node_header_type(header));
        U32 child = count;
        for (U32 i = 0; i < count; i++) {
            if (remain < links[i].leaves) {
                child = i;
                break;
            }
            remain -= links[i].leaves;
        }
        if (child == count) return false;
        path->frames[path->depth].node = cur;
        path->frames[path->depth].child = child;
        path->depth += 1u;
        cur = links[child].target;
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
        else {
            U8* bytes = text_rope_node_bytes(sys, parent);
            TextNodeHeader* header = (TextNodeHeader*)bytes;
            TextLink* links = internal_links_of(bytes, text_node_header_type(header));
            links[path->frames[i - 1u].child] = make_link(sys, node);
        }
        parent = node;
    }
    return true;
}

static void refresh_path(TextDocumentSystem* sys, TextRopePath* path) {
    for (U32 n = path->depth; n > 0; n--) {
        U32 i = n - 1u;
        TextNodeHdl node = path->frames[i].node;
        U8* bytes = text_rope_node_bytes(sys, node);
        TextNodeHeader* header = (TextNodeHeader*)bytes;
        if (header == nullptr || !is_internal_type(text_node_header_type(header))) continue;
        U32 count = live_child_count(bytes, text_node_header_type(header));
        TextLink* links = internal_links_of(bytes, text_node_header_type(header));
        U32 units = 0;
        for (U32 c = 0; c < count; c++) {
            TextNodeHdl child = links[c].target;
            links[c] = make_link(sys, child);
            units += links[c].units;
        }
        if (text_node_header_type(header) == TextNode2) ((RopeNode2*)bytes)->units = units;
        else ((RopeNode3*)bytes)->units = units;
    }
}

static bool insert_child_up(TextDocumentSystem* sys, TextRopeRec* rec, TextRopePath* path, U32 depth, TextNodeHdl extra, U32 at) {
    while (true) {
    if (depth == 0) {
        TextNodeHdl kids[2];
        kids[0] = extra;
        kids[1] = rec->root;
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
    else {
        TextNodeHdl parent = path->frames[depth - 2u].node;
        U8* pbytes = text_rope_node_bytes(sys, parent);
        TextNodeHeader* pheader = (TextNodeHeader*)pbytes;
        internal_links_of(pbytes, text_node_header_type(pheader))[path->frames[depth - 2u].child] = make_link(sys, node);
    }
    U8* bytes = text_rope_node_bytes(sys, node);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    U32 count = live_child_count(bytes, text_node_header_type(header));
    TextLink* links = internal_links_of(bytes, text_node_header_type(header));
    TextNodeHdl kids[4];
    U32 n = 0;
    for (U32 i = 0; i < count; i++) {
        if (n == at) kids[n++] = extra;
        kids[n++] = links[i].target;
    }
    if (at >= count) kids[n++] = extra;
    if (n <= 3) {
        if (!rewrite_internal(sys, rec, &node, kids, n)) return false;
        path->frames[depth - 1u].node = node;
        if (depth == 1) rec->root = node;
        else {
            TextNodeHdl parent = path->frames[depth - 2u].node;
            U8* pbytes = text_rope_node_bytes(sys, parent);
            TextNodeHeader* pheader = (TextNodeHeader*)pbytes;
            internal_links_of(pbytes, text_node_header_type(pheader))[path->frames[depth - 2u].child] = make_link(sys, node);
        }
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
    TextNodeHdl parent = path->frames[depth - 2u].node;
    U8* pbytes = text_rope_node_bytes(sys, parent);
    TextNodeHeader* pheader = (TextNodeHeader*)pbytes;
    internal_links_of(pbytes, text_node_header_type(pheader))[path->frames[depth - 2u].child] = make_link(sys, left);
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
    TextNodeHeader* header = text_rope_node_header(sys, root);
    if (header == nullptr) return false;
    if (is_leaf_type(text_node_header_type(header))) {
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
        TextNodeHeader* root_header = text_rope_node_header(sys, live_root);
        if (root_header != nullptr && is_internal_type(text_node_header_type(root_header))) {
            U8* root_bytes = text_rope_node_bytes(sys, live_root);
            if (live_child_count(root_bytes, text_node_header_type(root_header)) == 1) {
                TextNodeHdl only = text_rope_child(sys, live_root, 0);
                rec->root = only;
                free_hdl(sys, rec, live_root);
                path->frames[0].node = only;
                if (depth > 1) depth -= 1u;
                continue;
            }
            if (live_child_count(root_bytes, text_node_header_type(root_header)) == 0) {
                rec->root = text_node_hdl_none();
                rec->units = 0;
                free_hdl(sys, rec, live_root);
                return true;
            }
        }
        if (depth > path->depth) depth = path->depth;
        if (depth == 0) break;
        TextNodeHdl node = path->frames[depth - 1u].node;
        if (text_rope_node_header(sys, node) == nullptr) {
            depth -= 1u;
            continue;
        }
        U8* bytes = text_rope_node_bytes(sys, node);
        TextNodeHeader* header = (TextNodeHeader*)bytes;
        if (is_leaf_type(text_node_header_type(header))) {
            depth -= 1u;
            continue;
        }
        U32 count = live_child_count(bytes, text_node_header_type(header));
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
            TextNodeHeader* pheader = (TextNodeHeader*)pbytes;
            U32 pcount = live_child_count(pbytes, text_node_header_type(pheader));
            TextLink* plinks = internal_links_of(pbytes, text_node_header_type(pheader));
            U32 child = path->frames[parent_i].child;
            TextNodeHdl kept[3];
            U32 kn = 0;
            for (U32 i = 0; i < pcount; i++) {
                if (i == child) continue;
                kept[kn++] = plinks[i].target;
            }
            free_hdl(sys, rec, node);
            if (kn >= 2) {
                if (!rewrite_internal(sys, rec, &parent, kept, kn)) return false;
            } else if (kn == 1) {
                text_node_header_set_type(pheader, TextNode2);
                TextLink* ls = ((RopeNode2*)pbytes)->child;
                ls[0] = make_link(sys, kept[0]);
                pe::mem_set(&ls[1], 0, sizeof(TextLink));
            } else {
                pe::mem_set(plinks, 0, sizeof(TextLink) * 3u);
            }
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
            TextNodeHdl parent = path->frames[depth - 2u].node;
            U8* pbytes = text_rope_node_bytes(sys, parent);
            TextNodeHeader* pheader = (TextNodeHeader*)pbytes;
            if (pheader == nullptr || live_child_count(pbytes, text_node_header_type(pheader)) < 2) {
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
    else {
        TextNodeHdl gp = path->frames[parent_i - 1u].node;
        U8* gbytes = text_rope_node_bytes(sys, gp);
        TextNodeHeader* gheader = (TextNodeHeader*)gbytes;
        internal_links_of(gbytes, text_node_header_type(gheader))[path->frames[parent_i - 1u].child] = make_link(sys, parent);
    }
    U32 child = path->frames[parent_i].child;
    U8* pbytes = text_rope_node_bytes(sys, parent);
    TextNodeHeader* pheader = (TextNodeHeader*)pbytes;
    U32 pcount = live_child_count(pbytes, text_node_header_type(pheader));
    TextLink* plinks = internal_links_of(pbytes, text_node_header_type(pheader));
    U32 left = child > 0 ? child - 1u : 0xffffffffu;
    U32 right = child + 1u < pcount ? child + 1u : 0xffffffffu;
    TextNodeHdl node = path->frames[depth - 1u].node;
    if (!writable_node(sys, rec, &node)) return false;
    path->frames[depth - 1u].node = node;
    plinks[child] = make_link(sys, node);
    if (left != 0xffffffffu) {
        TextNodeHdl sib = plinks[left].target;
        if (text_rope_child_count(sys, sib) == 3) {
            if (!writable_node(sys, rec, &sib)) return false;
            plinks[left] = make_link(sys, sib);
            TextNodeHdl sk[3] = {text_rope_child(sys, sib, 0), text_rope_child(sys, sib, 1), text_rope_child(sys, sib, 2)};
            TextNodeHdl nk[2] = {sk[2], text_rope_child(sys, node, 0)};
            TextNodeHdl sl[2] = {sk[0], sk[1]};
            if (!rewrite_internal(sys, rec, &sib, sl, 2)) return false;
            if (!rewrite_internal(sys, rec, &node, nk, 2)) return false;
            plinks[left] = make_link(sys, sib);
            plinks[child] = make_link(sys, node);
            refresh_path(sys, path);
            rec->units = node_units_of(sys, rec->root);
            return true;
        }
    }
    if (right != 0xffffffffu) {
        TextNodeHdl sib = plinks[right].target;
        if (text_rope_child_count(sys, sib) == 3) {
            if (!writable_node(sys, rec, &sib)) return false;
            plinks[right] = make_link(sys, sib);
            TextNodeHdl sk[3] = {text_rope_child(sys, sib, 0), text_rope_child(sys, sib, 1), text_rope_child(sys, sib, 2)};
            TextNodeHdl nk[2] = {text_rope_child(sys, node, 0), sk[0]};
            TextNodeHdl sr[2] = {sk[1], sk[2]};
            if (!rewrite_internal(sys, rec, &node, nk, 2)) return false;
            if (!rewrite_internal(sys, rec, &sib, sr, 2)) return false;
            plinks[child] = make_link(sys, node);
            plinks[right] = make_link(sys, sib);
            refresh_path(sys, path);
            rec->units = node_units_of(sys, rec->root);
            return true;
        }
    }
    if (left == 0xffffffffu && right == 0xffffffffu) return true;
    U32 merge_sib = left != 0xffffffffu ? left : right;
    TextNodeHdl sib = plinks[merge_sib].target;
    if (!writable_node(sys, rec, &sib)) return false;
    TextNodeHdl merged[3];
    if (merge_sib < child) {
        merged[0] = text_rope_child(sys, sib, 0);
        merged[1] = text_rope_child(sys, sib, 1);
        merged[2] = text_rope_child(sys, node, 0);
        if (!rewrite_internal(sys, rec, &sib, merged, 3)) return false;
        free_hdl(sys, rec, node);
        TextNodeHdl kept[3];
        U32 kn = 0;
        for (U32 i = 0; i < pcount; i++) {
            if (i == child) continue;
            kept[kn++] = i == merge_sib ? sib : plinks[i].target;
        }
        if (kn == 1) {
            if (parent_i == 0) {
                rec->root = kept[0];
                free_hdl(sys, rec, parent);
                rec->units = node_units_of(sys, kept[0]);
                return true;
            }
            path->frames[parent_i].node = parent;
            U8* pb = text_rope_node_bytes(sys, parent);
            TextNodeHeader* ph = (TextNodeHeader*)pb;
            text_node_header_set_type(ph, TextNode2);
            TextLink* ls = ((RopeNode2*)pb)->child;
            ls[0] = make_link(sys, kept[0]);
            pe::mem_set(&ls[1], 0, sizeof(TextLink));
            ((RopeNode2*)pb)->units = ls[0].units;
            return true;
        }
        if (!rewrite_internal(sys, rec, &parent, kept, kn)) return false;
        refresh_path(sys, path);
        rec->units = node_units_of(sys, rec->root);
        return true;
    }
    merged[0] = text_rope_child(sys, node, 0);
    merged[1] = text_rope_child(sys, sib, 0);
    merged[2] = text_rope_child(sys, sib, 1);
    if (!rewrite_internal(sys, rec, &node, merged, 3)) return false;
    free_hdl(sys, rec, sib);
    TextNodeHdl kept[3];
    U32 kn = 0;
    for (U32 i = 0; i < pcount; i++) {
        if (i == merge_sib) continue;
        kept[kn++] = i == child ? node : plinks[i].target;
    }
    if (kn == 1) {
        if (parent_i == 0) {
            rec->root = kept[0];
            free_hdl(sys, rec, parent);
            rec->units = node_units_of(sys, kept[0]);
            return true;
        }
        U8* pb = text_rope_node_bytes(sys, parent);
        TextNodeHeader* ph = (TextNodeHeader*)pb;
        text_node_header_set_type(ph, TextNode2);
        TextLink* ls = ((RopeNode2*)pb)->child;
        ls[0] = make_link(sys, kept[0]);
        pe::mem_set(&ls[1], 0, sizeof(TextLink));
        ((RopeNode2*)pb)->units = ls[0].units;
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
    TextNodeHeader* header = text_rope_node_header(sys, root);
    if (header == nullptr) return false;
    if (is_leaf_type(text_node_header_type(header))) {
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
    U8* bytes = text_rope_node_bytes(sys, parent);
    TextNodeHeader* pheader = (TextNodeHeader*)bytes;
    U32 count = live_child_count(bytes, text_node_header_type(pheader));
    TextLink* links = internal_links_of(bytes, text_node_header_type(pheader));
    U32 child = path.frames[parent_i].child;
    TextNodeHdl kids[3];
    U32 n = 0;
    for (U32 i = 0; i < count; i++) {
        if (i == child) continue;
        kids[n++] = links[i].target;
    }
    free_hdl(sys, rec, leaf);
    if (n >= 2) {
        if (!rewrite_internal(sys, rec, &parent, kids, n)) return false;
        path.frames[parent_i].node = parent;
        refresh_path(sys, &path);
        rec->units = node_units_of(sys, rec->root);
        return true;
    }
    U8* pb = text_rope_node_bytes(sys, parent);
    TextNodeHeader* ph = (TextNodeHeader*)pb;
    text_node_header_set_type(ph, TextNode2);
    TextLink* ls = ((RopeNode2*)pb)->child;
    ls[0] = make_link(sys, kids[0]);
    pe::mem_set(&ls[1], 0, sizeof(TextLink));
    ((RopeNode2*)pb)->units = ls[0].units;
    path.frames[parent_i].node = parent;
    if (!repair_underfull(sys, rec, &path, path.depth)) return false;
    rec->units = text_node_hdl_is_none(rec->root) ? 0 : node_units_of(sys, rec->root);
    return true;
}

static U32 leaf_read_bytes(TextDocumentSystem* sys, TextNodeHdl leaf, U32 off, U8* out, U32 cap) {
    U8* bytes = text_rope_node_bytes(sys, leaf);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr || off >= leaf_len(sys, bytes, header)) return 0;
    U32 len = leaf_len(sys, bytes, header) - off;
    if (len > cap) len = cap;
    if (text_node_header_type(header) != TextNodeSlice) return 0;
    TextSliceNode* slice = (TextSliceNode*)bytes;
    TextRecId id{};
    id = slice->rec;
    return (U32)text_system_rec_read(sys, id, slice->start + off, out, len);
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
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr) {
        err_set(err, err_cap, "node");
        return false;
    }
    if (is_leaf_type(text_node_header_type(header))) {
        if (expect_height != 0) {
            err_set(err, err_cap, "leaf height");
            return false;
        }
        U32 len = leaf_len(sys, bytes, header);
        TextSliceNode* slice = (TextSliceNode*)bytes;
        if (len == 0 || text_rec_is_none(slice->rec) || slice->start + slice->len > text_system_rec_size(sys, slice->rec)) {
            err_set(err, err_cap, "leaf slice");
            return false;
        }
        *units = len;
        *leaves = 1;
        return true;
    }
    if (!is_internal_type(text_node_header_type(header))) {
        err_set(err, err_cap, "kind");
        return false;
    }
    U32 count = live_child_count(bytes, text_node_header_type(header));
    if (count < 2 || count > 3) {
        err_set(err, err_cap, "count");
        return false;
    }
    if (expect_height == 0) {
        err_set(err, err_cap, "height");
        return false;
    }
    TextLink* links = internal_links_of(bytes, text_node_header_type(header));
    U32 sum_u = 0;
    U32 sum_l = 0;
    for (U32 i = 0; i < count; i++) {
        TextNodeHdl child = links[i].target;
        U32 cu = node_units_of(sys, child);
        U32 cl = node_leaves_of(sys, child);
        if (links[i].units != cu || links[i].leaves != cl) {
            err_set(err, err_cap, "link sum");
            return false;
        }
        sum_u += cu;
        sum_l += cl;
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
        TextNodeHeader* header = text_rope_node_header(sys, frame.node);
        if (header != nullptr && is_internal_type(text_node_header_type(header))) {
            U8* bytes = text_rope_node_bytes(sys, frame.node);
            U32 count = live_child_count(bytes, text_node_header_type(header));
            TextLink* links = internal_links_of(bytes, text_node_header_type(header));
            for (U32 i = 0; i < count; i++) {
                if (sp >= kFramePathMax) {
                    err_set(err, err_cap, "depth");
                    return false;
                }
                stack[sp++] = RopeCheckFrame{links[i].target, frame.height - 1u};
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
        TextLink* links = internal_links_of(bytes, text_node_header_type((TextNodeHeader*)bytes));
        for (U32 c = 0; c < path->frames[i].child; c++) leaf_index += links[c].leaves;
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
        TextNodeHeader* header = text_rope_node_header(sys, cur);
        if (header == nullptr) return false;
        if (is_leaf_type(text_node_header_type(header))) {
            *leaf = cur;
            *base = walked;
            *local = off - walked;
            if (*local > node_units_of(sys, cur)) *local = node_units_of(sys, cur);
            return true;
        }
        if (!is_internal_type(text_node_header_type(header)) || path->depth >= kFramePathMax) return false;
        U8* bytes = text_rope_node_bytes(sys, cur);
        U32 count = live_child_count(bytes, text_node_header_type(header));
        TextLink* links = internal_links_of(bytes, text_node_header_type(header));
        U32 child = count;
        for (U32 i = 0; i < count; i++) {
            if (seek < walked + links[i].units || i + 1u == count) {
                child = i;
                break;
            }
            walked += links[i].units;
        }
        if (child == count) return false;
        path->frames[path->depth].node = cur;
        path->frames[path->depth].child = child;
        path->depth += 1u;
        cur = links[child].target;
    }
}

static TextNodeHdl leaf_prefix(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl leaf, U32 keep) {
    TextNodeHdl none{};
    if (keep == 0) return none;
    U8* bytes = text_rope_node_bytes(sys, leaf);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr || text_node_header_type(header) != TextNodeSlice) return none;
    TextSliceNode* slice = (TextSliceNode*)bytes;
    TextRecId id{};
    id = slice->rec;
    return make_slice(sys, rec, id, slice->start, keep);
}

static TextNodeHdl leaf_suffix(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl leaf, U32 skip) {
    TextNodeHdl none{};
    U32 len = node_units_of(sys, leaf);
    if (skip >= len) return none;
    U8* bytes = text_rope_node_bytes(sys, leaf);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr || text_node_header_type(header) != TextNodeSlice) return none;
    TextSliceNode* slice = (TextSliceNode*)bytes;
    TextRecId id{};
    id = slice->rec;
    return make_slice(sys, rec, id, slice->start + skip, len - skip);
}

static void replace_path_leaf(TextDocumentSystem* sys, TextRopeRec* rec, TextRopePath* path, TextNodeHdl leaf) {
    if (path->depth == 0) {
        rec->root = leaf;
        return;
    }
    TextNodeHdl parent = path->frames[path->depth - 1u].node;
    U8* bytes = text_rope_node_bytes(sys, parent);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    internal_links_of(bytes, text_node_header_type(header))[path->frames[path->depth - 1u].child] = make_link(sys, leaf);
}

static bool drop_child_range(TextDocumentSystem* sys, TextRopeRec* rec, TextNodeHdl* node, U32 first, U32 last) {
    if (!writable_node(sys, rec, node)) return false;
    U8* bytes = text_rope_node_bytes(sys, *node);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr || !is_internal_type(text_node_header_type(header))) return false;
    U32 count = live_child_count(bytes, text_node_header_type(header));
    if (first > last || last >= count) return true;
    TextLink* links = internal_links_of(bytes, text_node_header_type(header));
    TextNodeHdl kept[3];
    U32 kn = 0;
    for (U32 i = 0; i < count; i++) {
        if (i >= first && i <= last) {
            free_hdl(sys, rec, links[i].target);
            continue;
        }
        kept[kn++] = links[i].target;
    }
    if (kn >= 2) return rewrite_internal(sys, rec, node, kept, kn);
    text_node_header_set_type(header, TextNode2);
    TextLink* ls = ((RopeNode2*)bytes)->child;
    pe::mem_set(ls, 0, sizeof(TextLink) * 2u);
    if (kn == 1) {
        ls[0] = make_link(sys, kept[0]);
        ((RopeNode2*)bytes)->units = ls[0].units;
    } else {
        ((RopeNode2*)bytes)->units = 0;
    }
    return true;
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
                TextLink* links = internal_links_of(bytes, text_node_header_type((TextNodeHeader*)bytes));
                for (U32 c = 0; c < start_path.frames[i].child; c++) leaf_index += links[c].leaves;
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
            U32 count = live_child_count(bytes, text_node_header_type((TextNodeHeader*)bytes));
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
            U32 count = live_child_count(bytes, text_node_header_type((TextNodeHeader*)bytes));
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
        TextNodeHeader* header = (TextNodeHeader*)bytes;
        if (header == nullptr || !is_internal_type(text_node_header_type(header))) {
            sp -= 1u;
            continue;
        }
        U32 count = live_child_count(bytes, text_node_header_type(header));
        if (next[sp - 1u] >= count) {
            sp -= 1u;
            continue;
        }
        U32 i = next[sp - 1u];
        next[sp - 1u] = i + 1u;
        TextNodeHdl child = text_rope_child(sys, frame->node, i);
        TextNodeHeader* child_header = text_rope_node_header(sys, child);
        if (child_header == nullptr || !is_internal_type(text_node_header_type(child_header))) continue;
        U8* child_bytes = text_rope_node_bytes(sys, child);
        U32 child_count = live_child_count(child_bytes, text_node_header_type(child_header));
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
        TextNodeHeader* root_header = text_rope_node_header(sys, root);
        if (root_header == nullptr) return false;
        if (is_leaf_type(text_node_header_type(root_header))) {
            rec->units = node_units_of(sys, root);
            return true;
        }
        U8* root_bytes = text_rope_node_bytes(sys, root);
        U32 root_count = live_child_count(root_bytes, text_node_header_type(root_header));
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

}
