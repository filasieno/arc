#include "piecetable3/text_rope.hpp"
#include "text_rec_store.hpp"
#include "text_rope_store.hpp"

#include "pe/mem.hpp"

namespace piecetable3 {

static_assert(sizeof(TextLink) == 16, "TextLink");
static_assert(sizeof(TextInlineNode) == 48, "TextInlineNode");
static_assert(sizeof(TextSliceNode) == 48, "TextSliceNode");
static_assert(sizeof(RopeNode2) == 80, "TextNode2");
static_assert(sizeof(RopeNode3) == 80, "TextNode3");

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

static TextRopeRec* rope_live(TextSystem* sys, TextRopeId id) {
    if (sys == nullptr) return nullptr;
    U32 index = rope_index(&sys->rope_table, id);
    if (index == text_rope_none_index()) return nullptr;
    return &rope_recs(&sys->rope_table)[index];
}

TextNodeHdl text_rope_hdl_from_v(TextSystem* sys, U32 v) {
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

U8* text_rope_node_bytes(TextSystem* sys, TextNodeHdl hdl) {
    if (sys == nullptr || sys->segs == nullptr || sys->hdls == nullptr) return nullptr;
    if (!text_node_hdl_live(sys->hdls, hdl)) return nullptr;
    SegmentId seg = text_node_hdl_segment(sys->hdls, hdl);
    U32 off = text_node_hdl_offset(sys->hdls, hdl);
    return segment_pool_at(sys->segs, seg, off);
}

TextNodeHeader* text_rope_node_header(TextSystem* sys, TextNodeHdl hdl) {
    return (TextNodeHeader*)text_rope_node_bytes(sys, hdl);
}

static U32 node_stamp(TextRopeRec* rec) {
    if (rec != nullptr && rec->persist != 0) return rec->write_version;
    return 1;
}

static bool is_leaf_type(U8 type) {
    return type == TextNodeInline || type == TextNodeSlice;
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
        if (links[i].target != 0) n += 1u;
    }
    return n;
}

static U32 leaf_len(TextSystem* sys, U8* bytes, TextNodeHeader* header) {
    (void)sys;
    if (header->type == TextNodeInline) return ((TextInlineNode*)bytes)->len;
    if (header->type == TextNodeSlice) return ((TextSliceNode*)bytes)->len;
    return 0;
}

static U32 node_units_of(TextSystem* sys, TextNodeHdl hdl) {
    U8* bytes = text_rope_node_bytes(sys, hdl);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr) return 0;
    if (is_leaf_type(header->type)) return leaf_len(sys, bytes, header);
    if (header->type == TextNode2) return ((RopeNode2*)bytes)->units;
    if (header->type == TextNode3) return ((RopeNode3*)bytes)->units;
    return 0;
}

static U32 node_leaves_of(TextSystem* sys, TextNodeHdl hdl) {
    U8* bytes = text_rope_node_bytes(sys, hdl);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr) return 0;
    if (is_leaf_type(header->type)) return 1;
    U32 count = live_child_count(bytes, header->type);
    TextLink* links = internal_links_of(bytes, header->type);
    U32 leaves = 0;
    for (U32 i = 0; i < count; i++) leaves += links[i].leaves;
    return leaves;
}

static U32 node_height_of(TextSystem* sys, TextNodeHdl hdl) {
    U8* bytes = text_rope_node_bytes(sys, hdl);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr) return 0;
    if (is_leaf_type(header->type)) return 0;
    if (header->type == TextNode2) return ((RopeNode2*)bytes)->height;
    if (header->type == TextNode3) return ((RopeNode3*)bytes)->height;
    return 0;
}

U32 text_rope_link_units(TextSystem* sys, TextLink link) {
    return text_rope_hdl_from_v(sys, link.target).v == 0 ? 0 : node_units_of(sys, text_rope_hdl_from_v(sys, link.target));
}

U32 text_rope_link_leaves(TextSystem* sys, TextLink link) {
    (void)sys;
    return link.leaves;
}

U8 text_rope_kind(TextSystem* sys, TextNodeHdl node) {
    TextNodeHeader* header = text_rope_node_header(sys, node);
    return header == nullptr ? 0 : header->type;
}

U32 text_rope_child_count(TextSystem* sys, TextNodeHdl node) {
    TextNodeHeader* header = text_rope_node_header(sys, node);
    if (header == nullptr) return 0;
    U8* bytes = text_rope_node_bytes(sys, node);
    return live_child_count(bytes, header->type);
}

TextNodeHdl text_rope_child(TextSystem* sys, TextNodeHdl node, U32 index) {
    TextNodeHdl none{};
    U8* bytes = text_rope_node_bytes(sys, node);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr || !is_internal_type(header->type)) return none;
    U32 count = live_child_count(bytes, header->type);
    if (index >= count) return none;
    return text_rope_hdl_from_v(sys, internal_links_of(bytes, header->type)[index].target);
}

static TextLink make_link(TextSystem* sys, TextNodeHdl hdl) {
    TextLink link{};
    TextNodeHeader* header = text_rope_node_header(sys, hdl);
    if (header == nullptr) return link;
    if (header->type == TextNodeInline) link.kind = TextLinkInline;
    else if (header->type == TextNodeSlice) link.kind = TextLinkSlice;
    else if (header->type == TextNode2) link.kind = TextLinkNode2;
    else if (header->type == TextNode3) link.kind = TextLinkNode3;
    link.units = node_units_of(sys, hdl);
    link.leaves = node_leaves_of(sys, hdl);
    link.target = hdl.v;
    return link;
}

static void free_hdl(TextSystem* sys, TextRopeRec* rec, TextNodeHdl hdl) {
    if (rec != nullptr && rec->persist != 0) return;
    if (sys == nullptr || text_node_hdl_is_none(hdl)) return;
    text_node_hdl_free(sys->hdls, hdl);
}

static TextNodeHdl make_inline(TextSystem* sys, TextRopeRec* rec, const U8* bytes, U32 len) {
    TextNodeHdl none{};
    if (sys == nullptr || bytes == nullptr || len == 0 || len > text_rope_inline_max()) return none;
    TextNodeHdl hdl = text_node_create(sys->segs, sys->hdls, TextNodeInline, 48, node_stamp(rec));
    if (text_node_hdl_is_none(hdl)) return none;
    TextInlineNode* node = (TextInlineNode*)text_rope_node_bytes(sys, hdl);
    if (node == nullptr) return none;
    node->eol = 0;
    node->len = (U8)len;
    node->units = (U16)len;
    pe::mem_copy(node->bytes, bytes, len);
    node->refs = 1;
    return hdl;
}

static TextNodeHdl make_slice(TextSystem* sys, TextRopeRec* rec, TextRecId id, U32 start, U32 len) {
    TextNodeHdl none{};
    U64 size = text_system_rec_size(sys, id);
    if (len == 0 || start + len > size) return none;
    TextNodeHdl hdl = text_node_create(sys->segs, sys->hdls, TextNodeSlice, 48, node_stamp(rec));
    if (text_node_hdl_is_none(hdl)) return none;
    TextSliceNode* node = (TextSliceNode*)text_rope_node_bytes(sys, hdl);
    if (node == nullptr) return none;
    node->rec_v = id.v;
    node->rec_gen = id.gen;
    node->start = start;
    node->len = len;
    node->units = len;
    node->eol = 0;
    node->refs = 1;
    return hdl;
}

static TextNodeHdl copy_node(TextSystem* sys, TextRopeRec* rec, TextNodeHdl src) {
    TextNodeHdl none{};
    U8* old = text_rope_node_bytes(sys, src);
    TextNodeHeader* header = (TextNodeHeader*)old;
    if (header == nullptr) return none;
    TextNodeHdl hdl = text_node_create(sys->segs, sys->hdls, (TextNodeType)header->type, header->bytes, node_stamp(rec));
    if (text_node_hdl_is_none(hdl)) return none;
    U8* dst = text_rope_node_bytes(sys, hdl);
    if (dst == nullptr) return none;
    pe::mem_copy(dst, old, header->bytes);
    TextNodeHeader* out = (TextNodeHeader*)dst;
    out->version = node_stamp(rec);
    out->self = hdl.v;
    out->gc_next = 0;
    return hdl;
}

static bool writable_node(TextSystem* sys, TextRopeRec* rec, TextNodeHdl* hdl) {
    TextNodeHeader* header = text_rope_node_header(sys, *hdl);
    if (header == nullptr) return false;
    if (rec->persist == 0 || header->version == rec->write_version) return true;
    TextNodeHdl copy = copy_node(sys, rec, *hdl);
    if (text_node_hdl_is_none(copy)) return false;
    *hdl = copy;
    return true;
}

static TextNodeHdl make_internal(TextSystem* sys, TextRopeRec* rec, TextNodeHdl* kids, U32 count) {
    TextNodeHdl none{};
    if (count != 2 && count != 3) return none;
    TextNodeType type = count == 2 ? TextNode2 : TextNode3;
    TextNodeHdl hdl = text_node_create(sys->segs, sys->hdls, type, 80, node_stamp(rec));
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
    U32 height = node_height_of(sys, kids[0]) + 1u;
    if (type == TextNode2) {
        ((RopeNode2*)bytes)->units = units;
        ((RopeNode2*)bytes)->height = height;
    } else {
        ((RopeNode3*)bytes)->units = units;
        ((RopeNode3*)bytes)->height = height;
    }
    header->type = (U8)type;
    return hdl;
}

static bool rewrite_internal(TextSystem* sys, TextRopeRec* rec, TextNodeHdl* node, TextNodeHdl* kids, U32 count) {
    if (!writable_node(sys, rec, node)) return false;
    U8* bytes = text_rope_node_bytes(sys, *node);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr) return false;
    if (count != 2 && count != 3) return false;
    header->type = count == 2 ? (U8)TextNode2 : (U8)TextNode3;
    header->bytes = 80;
    TextLink* links = internal_links_of(bytes, header->type);
    U32 units = 0;
    pe::mem_set(links, 0, sizeof(TextLink) * 3u);
    for (U32 i = 0; i < count; i++) {
        links[i] = make_link(sys, kids[i]);
        units += links[i].units;
    }
    U32 height = node_height_of(sys, kids[0]) + 1u;
    if (header->type == TextNode2) {
        ((RopeNode2*)bytes)->units = units;
        ((RopeNode2*)bytes)->height = height;
    } else {
        ((RopeNode3*)bytes)->units = units;
        ((RopeNode3*)bytes)->height = height;
    }
    return true;
}

static bool descend_leaf(TextSystem* sys, TextNodeHdl root, U32 leaf_index, TextRopePath* path, TextNodeHdl* leaf) {
    path->depth = 0;
    TextNodeHdl cur = root;
    U32 remain = leaf_index;
    while (true) {
        TextNodeHeader* header = text_rope_node_header(sys, cur);
        if (header == nullptr) return false;
        if (is_leaf_type(header->type)) {
            *leaf = cur;
            return remain == 0;
        }
        if (!is_internal_type(header->type) || path->depth >= 32) return false;
        U8* bytes = text_rope_node_bytes(sys, cur);
        U32 count = live_child_count(bytes, header->type);
        TextLink* links = internal_links_of(bytes, header->type);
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
        cur = text_rope_hdl_from_v(sys, links[child].target);
    }
}

static bool path_make_writable(TextSystem* sys, TextRopeRec* rec, TextRopePath* path) {
    if (rec->persist == 0) return true;
    TextNodeHdl parent{};
    for (U32 i = 0; i < path->depth; i++) {
        TextNodeHdl node = path->frames[i].node;
        if (!writable_node(sys, rec, &node)) return false;
        path->frames[i].node = node;
        if (i == 0) rec->root = node.v;
        else {
            U8* bytes = text_rope_node_bytes(sys, parent);
            TextNodeHeader* header = (TextNodeHeader*)bytes;
            TextLink* links = internal_links_of(bytes, header->type);
            links[path->frames[i - 1u].child] = make_link(sys, node);
        }
        parent = node;
    }
    return true;
}

static void refresh_path(TextSystem* sys, TextRopePath* path) {
    for (U32 n = path->depth; n > 0; n--) {
        U32 i = n - 1u;
        TextNodeHdl node = path->frames[i].node;
        U8* bytes = text_rope_node_bytes(sys, node);
        TextNodeHeader* header = (TextNodeHeader*)bytes;
        if (header == nullptr || !is_internal_type(header->type)) continue;
        U32 count = live_child_count(bytes, header->type);
        TextLink* links = internal_links_of(bytes, header->type);
        U32 units = 0;
        for (U32 c = 0; c < count; c++) {
            TextNodeHdl child = text_rope_hdl_from_v(sys, links[c].target);
            links[c] = make_link(sys, child);
            units += links[c].units;
        }
        if (header->type == TextNode2) ((RopeNode2*)bytes)->units = units;
        else ((RopeNode3*)bytes)->units = units;
    }
}

static bool insert_child_up(TextSystem* sys, TextRopeRec* rec, TextRopePath* path, U32 depth, TextNodeHdl extra, U32 at) {
    if (depth == 0) {
        TextNodeHdl kids[2];
        kids[0] = extra;
        kids[1] = text_rope_hdl_from_v(sys, rec->root);
        if (at == 0) {
            kids[0] = extra;
            kids[1] = text_rope_hdl_from_v(sys, rec->root);
        } else {
            kids[0] = text_rope_hdl_from_v(sys, rec->root);
            kids[1] = extra;
        }
        TextNodeHdl root = make_internal(sys, rec, kids, 2);
        if (text_node_hdl_is_none(root)) return false;
        rec->root = root.v;
        return true;
    }
    TextNodeHdl node = path->frames[depth - 1u].node;
    if (!writable_node(sys, rec, &node)) return false;
    path->frames[depth - 1u].node = node;
    if (depth == 1) rec->root = node.v;
    else {
        TextNodeHdl parent = path->frames[depth - 2u].node;
        U8* pbytes = text_rope_node_bytes(sys, parent);
        TextNodeHeader* pheader = (TextNodeHeader*)pbytes;
        internal_links_of(pbytes, pheader->type)[path->frames[depth - 2u].child] = make_link(sys, node);
    }
    U8* bytes = text_rope_node_bytes(sys, node);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    U32 count = live_child_count(bytes, header->type);
    TextLink* links = internal_links_of(bytes, header->type);
    TextNodeHdl kids[4];
    U32 n = 0;
    for (U32 i = 0; i < count; i++) {
        if (n == at) kids[n++] = extra;
        kids[n++] = text_rope_hdl_from_v(sys, links[i].target);
    }
    if (at >= count) kids[n++] = extra;
    if (n <= 3) {
        if (!rewrite_internal(sys, rec, &node, kids, n)) return false;
        path->frames[depth - 1u].node = node;
        if (depth == 1) rec->root = node.v;
        else {
            TextNodeHdl parent = path->frames[depth - 2u].node;
            U8* pbytes = text_rope_node_bytes(sys, parent);
            TextNodeHeader* pheader = (TextNodeHeader*)pbytes;
            internal_links_of(pbytes, pheader->type)[path->frames[depth - 2u].child] = make_link(sys, node);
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
        rec->root = new_root.v;
        return true;
    }
    TextNodeHdl parent = path->frames[depth - 2u].node;
    U8* pbytes = text_rope_node_bytes(sys, parent);
    TextNodeHeader* pheader = (TextNodeHeader*)pbytes;
    internal_links_of(pbytes, pheader->type)[path->frames[depth - 2u].child] = make_link(sys, left);
    return insert_child_up(sys, rec, path, depth - 1u, right, path->frames[depth - 2u].child + 1u);
}

static bool rope_insert_leaf_hdl(TextSystem* sys, TextRopeRec* rec, U32 leaf_index, TextNodeHdl leaf) {
    U32 leaves = rec->root == 0 ? 0 : node_leaves_of(sys, text_rope_hdl_from_v(sys, rec->root));
    if (leaf_index > leaves) return false;
    if (rec->root == 0) {
        if (leaf_index != 0) return false;
        rec->root = leaf.v;
        rec->units = node_units_of(sys, leaf);
        return true;
    }
    TextNodeHdl root = text_rope_hdl_from_v(sys, rec->root);
    TextNodeHeader* header = text_rope_node_header(sys, root);
    if (header == nullptr) return false;
    if (is_leaf_type(header->type)) {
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
        rec->root = node.v;
        rec->units = node_units_of(sys, node);
        return true;
    }
    TextRopePath path{};
    U32 seek = leaf_index == leaves ? leaves - 1u : leaf_index;
    TextNodeHdl found{};
    if (!descend_leaf(sys, root, seek, &path, &found)) return false;
    if (!path_make_writable(sys, rec, &path)) return false;
    U32 parent_depth = path.depth;
    U32 at = path.frames[parent_depth - 1u].child;
    if (leaf_index == leaves) at += 1u;
    if (!insert_child_up(sys, rec, &path, parent_depth, leaf, at)) return false;
    refresh_path(sys, &path);
    rec->units = node_units_of(sys, text_rope_hdl_from_v(sys, rec->root));
    return true;
}

static bool borrow_or_merge(TextSystem* sys, TextRopeRec* rec, TextRopePath* path, U32 depth);

static bool repair_underfull(TextSystem* sys, TextRopeRec* rec, TextRopePath* path, U32 depth) {
    TextNodeHdl node = path->frames[depth - 1u].node;
    U8* bytes = text_rope_node_bytes(sys, node);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr) return false;
    U32 count = live_child_count(bytes, header->type);
    if (count >= 2) return true;
    TextNodeHdl only = text_rope_child(sys, node, 0);
    if (depth == 1) {
        rec->root = only.v;
        free_hdl(sys, rec, node);
        return true;
    }
    return borrow_or_merge(sys, rec, path, depth);
}

static bool borrow_or_merge(TextSystem* sys, TextRopeRec* rec, TextRopePath* path, U32 depth) {
    U32 parent_i = depth - 2u;
    TextNodeHdl parent = path->frames[parent_i].node;
    if (!writable_node(sys, rec, &parent)) return false;
    path->frames[parent_i].node = parent;
    if (parent_i == 0) rec->root = parent.v;
    else {
        TextNodeHdl gp = path->frames[parent_i - 1u].node;
        U8* gbytes = text_rope_node_bytes(sys, gp);
        TextNodeHeader* gheader = (TextNodeHeader*)gbytes;
        internal_links_of(gbytes, gheader->type)[path->frames[parent_i - 1u].child] = make_link(sys, parent);
    }
    U32 child = path->frames[parent_i].child;
    U8* pbytes = text_rope_node_bytes(sys, parent);
    TextNodeHeader* pheader = (TextNodeHeader*)pbytes;
    U32 pcount = live_child_count(pbytes, pheader->type);
    TextLink* plinks = internal_links_of(pbytes, pheader->type);
    U32 left = child > 0 ? child - 1u : 0xffffffffu;
    U32 right = child + 1u < pcount ? child + 1u : 0xffffffffu;
    TextNodeHdl node = path->frames[depth - 1u].node;
    if (!writable_node(sys, rec, &node)) return false;
    path->frames[depth - 1u].node = node;
    plinks[child] = make_link(sys, node);
    if (left != 0xffffffffu) {
        TextNodeHdl sib = text_rope_hdl_from_v(sys, plinks[left].target);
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
            rec->units = node_units_of(sys, text_rope_hdl_from_v(sys, rec->root));
            return true;
        }
    }
    if (right != 0xffffffffu) {
        TextNodeHdl sib = text_rope_hdl_from_v(sys, plinks[right].target);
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
            rec->units = node_units_of(sys, text_rope_hdl_from_v(sys, rec->root));
            return true;
        }
    }
    U32 merge_sib = left != 0xffffffffu ? left : right;
    TextNodeHdl sib = text_rope_hdl_from_v(sys, plinks[merge_sib].target);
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
            kept[kn++] = i == merge_sib ? sib : text_rope_hdl_from_v(sys, plinks[i].target);
        }
        if (kn == 1) {
            if (parent_i == 0) {
                rec->root = kept[0].v;
                free_hdl(sys, rec, parent);
                rec->units = node_units_of(sys, kept[0]);
                return true;
            }
            path->frames[parent_i].node = parent;
            U8* pb = text_rope_node_bytes(sys, parent);
            TextNodeHeader* ph = (TextNodeHeader*)pb;
            ph->type = TextNode2;
            TextLink* ls = ((RopeNode2*)pb)->child;
            ls[0] = make_link(sys, kept[0]);
            pe::mem_set(&ls[1], 0, sizeof(TextLink));
            ((RopeNode2*)pb)->units = ls[0].units;
            ((RopeNode2*)pb)->height = node_height_of(sys, kept[0]) + 1u;
            return repair_underfull(sys, rec, path, parent_i + 1u);
        }
        if (!rewrite_internal(sys, rec, &parent, kept, kn)) return false;
        refresh_path(sys, path);
        rec->units = node_units_of(sys, text_rope_hdl_from_v(sys, rec->root));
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
        kept[kn++] = i == child ? node : text_rope_hdl_from_v(sys, plinks[i].target);
    }
    if (kn == 1) {
        if (parent_i == 0) {
            rec->root = kept[0].v;
            free_hdl(sys, rec, parent);
            rec->units = node_units_of(sys, kept[0]);
            return true;
        }
        U8* pb = text_rope_node_bytes(sys, parent);
        TextNodeHeader* ph = (TextNodeHeader*)pb;
        ph->type = TextNode2;
        TextLink* ls = ((RopeNode2*)pb)->child;
        ls[0] = make_link(sys, kept[0]);
        pe::mem_set(&ls[1], 0, sizeof(TextLink));
        ((RopeNode2*)pb)->units = ls[0].units;
        ((RopeNode2*)pb)->height = node_height_of(sys, kept[0]) + 1u;
        path->frames[parent_i].node = parent;
        return repair_underfull(sys, rec, path, parent_i + 1u);
    }
    if (!rewrite_internal(sys, rec, &parent, kept, kn)) return false;
    refresh_path(sys, path);
    rec->units = node_units_of(sys, text_rope_hdl_from_v(sys, rec->root));
    return true;
}

static bool rope_delete_leaf_index(TextSystem* sys, TextRopeRec* rec, U32 leaf_index) {
    if (rec->root == 0) return false;
    U32 leaves = node_leaves_of(sys, text_rope_hdl_from_v(sys, rec->root));
    if (leaf_index >= leaves) return false;
    TextNodeHdl root = text_rope_hdl_from_v(sys, rec->root);
    TextNodeHeader* header = text_rope_node_header(sys, root);
    if (header == nullptr) return false;
    if (is_leaf_type(header->type)) {
        free_hdl(sys, rec, root);
        rec->root = 0;
        rec->units = 0;
        return true;
    }
    TextRopePath path{};
    TextNodeHdl leaf{};
    if (!descend_leaf(sys, root, leaf_index, &path, &leaf)) return false;
    if (!path_make_writable(sys, rec, &path)) return false;
    U32 parent_i = path.depth - 1u;
    TextNodeHdl parent = path.frames[parent_i].node;
    U8* bytes = text_rope_node_bytes(sys, parent);
    TextNodeHeader* pheader = (TextNodeHeader*)bytes;
    U32 count = live_child_count(bytes, pheader->type);
    TextLink* links = internal_links_of(bytes, pheader->type);
    U32 child = path.frames[parent_i].child;
    TextNodeHdl kids[3];
    U32 n = 0;
    for (U32 i = 0; i < count; i++) {
        if (i == child) continue;
        kids[n++] = text_rope_hdl_from_v(sys, links[i].target);
    }
    free_hdl(sys, rec, leaf);
    if (n >= 2) {
        if (!rewrite_internal(sys, rec, &parent, kids, n)) return false;
        path.frames[parent_i].node = parent;
        refresh_path(sys, &path);
        rec->units = node_units_of(sys, text_rope_hdl_from_v(sys, rec->root));
        return true;
    }
    U8* pb = text_rope_node_bytes(sys, parent);
    TextNodeHeader* ph = (TextNodeHeader*)pb;
    ph->type = TextNode2;
    TextLink* ls = ((RopeNode2*)pb)->child;
    ls[0] = make_link(sys, kids[0]);
    pe::mem_set(&ls[1], 0, sizeof(TextLink));
    ((RopeNode2*)pb)->units = ls[0].units;
    ((RopeNode2*)pb)->height = node_height_of(sys, kids[0]) + 1u;
    path.frames[parent_i].node = parent;
    if (!repair_underfull(sys, rec, &path, path.depth)) return false;
    rec->units = rec->root == 0 ? 0 : node_units_of(sys, text_rope_hdl_from_v(sys, rec->root));
    return true;
}

static U32 leaf_read_bytes(TextSystem* sys, TextNodeHdl leaf, U32 off, U8* out, U32 cap) {
    U8* bytes = text_rope_node_bytes(sys, leaf);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr || off >= leaf_len(sys, bytes, header)) return 0;
    U32 len = leaf_len(sys, bytes, header) - off;
    if (len > cap) len = cap;
    if (header->type == TextNodeInline) {
        pe::mem_copy(out, ((TextInlineNode*)bytes)->bytes + off, len);
        return len;
    }
    TextSliceNode* slice = (TextSliceNode*)bytes;
    TextRecId id{};
    id.v = slice->rec_v;
    id.gen = slice->rec_gen;
    return (U32)text_system_rec_read(sys, id, slice->start + off, out, len);
}

static U32 root_read(TextSystem* sys, TextNodeHdl root, U32 off, void* out, U32 out_size) {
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
        TextRopePath path{};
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

static bool check_node(TextSystem* sys, TextNodeHdl node, U32 expect_height, U32* units, U32* leaves, char* err, U32 err_cap) {
    U8* bytes = text_rope_node_bytes(sys, node);
    TextNodeHeader* header = (TextNodeHeader*)bytes;
    if (header == nullptr) {
        err_set(err, err_cap, "node");
        return false;
    }
    if (is_leaf_type(header->type)) {
        if (expect_height != 0) {
            err_set(err, err_cap, "leaf height");
            return false;
        }
        U32 len = leaf_len(sys, bytes, header);
        if (len == 0 || (header->type == TextNodeInline && len > 16)) {
            err_set(err, err_cap, "leaf len");
            return false;
        }
        *units = len;
        *leaves = 1;
        return true;
    }
    if (!is_internal_type(header->type)) {
        err_set(err, err_cap, "kind");
        return false;
    }
    U32 count = live_child_count(bytes, header->type);
    if (count < 2 || count > 3) {
        err_set(err, err_cap, "count");
        return false;
    }
    U32 height = node_height_of(sys, node);
    if (height != expect_height) {
        err_set(err, err_cap, "height");
        return false;
    }
    TextLink* links = internal_links_of(bytes, header->type);
    U32 sum_u = 0;
    U32 sum_l = 0;
    for (U32 i = 0; i < count; i++) {
        U32 cu = 0;
        U32 cl = 0;
        TextNodeHdl child = text_rope_hdl_from_v(sys, links[i].target);
        if (!check_node(sys, child, expect_height - 1u, &cu, &cl, err, err_cap)) return false;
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

bool text_rope_check_root(TextSystem* sys, TextNodeHdl root, U32 units, char* err, U32 err_cap) {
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

static TextRopeVer* find_version(TextSystem* sys, TextRopeRec* rec, U32 version) {
    if (rec->versions == 0 || rec->ver_head == text_rope_none_index()) return nullptr;
    U32 id = rec->ver_head;
    for (U32 i = 0; i < rec->versions; i++) {
        TextRopeVer* ver = &rope_vers(&sys->rope_ver_table)[id];
        if (ver->live != 0 && ver->version == version) return ver;
        id = ver->next;
    }
    return nullptr;
}

static void free_versions(TextSystem* sys, TextRopeRec* rec) {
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

TextRopeId text_system_rope_create(TextSystem* sys) {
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

TextRopeId text_system_rope_from_bytes(TextSystem* sys, const void* bytes, U32 len) {
    TextRopeId id = text_system_rope_create(sys);
    if (text_system_rope_is_none(id) || bytes == nullptr || len == 0) return id;
    if (!text_system_rope_insert(sys, id, 0, bytes, len)) {
        text_system_rope_free(sys, id);
        return text_system_rope_none();
    }
    return id;
}

TextRopeId text_system_rope_from_slice(TextSystem* sys, TextRecId rec_id, U32 start, U32 len) {
    TextRopeId id = text_system_rope_create(sys);
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return text_system_rope_none();
    TextNodeHdl leaf = make_slice(sys, rec, rec_id, start, len);
    if (text_node_hdl_is_none(leaf)) {
        text_system_rope_free(sys, id);
        return text_system_rope_none();
    }
    rec->root = leaf.v;
    rec->units = len;
    return id;
}

bool text_system_rope_free(TextSystem* sys, TextRopeId id) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return false;
    free_versions(sys, rec);
    rope_slot_free(&sys->rope_table, id.v);
    sys->rope_table.used -= 1u;
    return true;
}

bool text_system_rope_live(TextSystem* sys, TextRopeId id) {
    return rope_live(sys, id) != nullptr;
}

U32 text_system_rope_units(TextSystem* sys, TextRopeId id) {
    TextRopeRec* rec = rope_live(sys, id);
    return rec == nullptr ? 0 : rec->units;
}

U32 text_system_rope_leaves(TextSystem* sys, TextRopeId id) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr || rec->root == 0) return 0;
    return node_leaves_of(sys, text_rope_hdl_from_v(sys, rec->root));
}

U32 text_system_rope_height(TextSystem* sys, TextRopeId id) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr || rec->root == 0) return 0;
    return node_height_of(sys, text_rope_hdl_from_v(sys, rec->root));
}

U32 text_system_rope_read(TextSystem* sys, TextRopeId id, U32 off, void* out, U32 out_size) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr || rec->root == 0) return 0;
    return root_read(sys, text_rope_hdl_from_v(sys, rec->root), off, out, out_size);
}

bool text_system_rope_insert_leaf(TextSystem* sys, TextRopeId id, U32 leaf_index, const void* bytes, U32 len) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return false;
    TextNodeHdl leaf = make_inline(sys, rec, (const U8*)bytes, len);
    if (text_node_hdl_is_none(leaf)) return false;
    if (!rope_insert_leaf_hdl(sys, rec, leaf_index, leaf)) {
        free_hdl(sys, rec, leaf);
        return false;
    }
    return true;
}

bool text_system_rope_delete_leaf(TextSystem* sys, TextRopeId id, U32 leaf_index) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return false;
    return rope_delete_leaf_index(sys, rec, leaf_index);
}

bool text_system_rope_insert(TextSystem* sys, TextRopeId id, U32 off, const void* bytes, U32 len) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr || (len != 0 && bytes == nullptr) || off > rec->units) return false;
    if (len == 0) return true;
    const U8* src = (const U8*)bytes;
    U32 leaf_index = 0;
    if (rec->root != 0) {
        U32 seen = 0;
        U32 leaves = node_leaves_of(sys, text_rope_hdl_from_v(sys, rec->root));
        leaf_index = leaves;
        for (U32 i = 0; i < leaves; i++) {
            TextRopePath path{};
            TextNodeHdl leaf{};
            if (!descend_leaf(sys, text_rope_hdl_from_v(sys, rec->root), i, &path, &leaf)) return false;
            U32 n = node_units_of(sys, leaf);
            if (off <= seen + n) {
                if (off > seen && off < seen + n) {
                    U8 tmp[16];
                    U32 left = off - seen;
                    U32 right = n - left;
                    leaf_read_bytes(sys, leaf, 0, tmp, left);
                    U8 tmp2[16];
                    leaf_read_bytes(sys, leaf, left, tmp2, right);
                    if (!rope_delete_leaf_index(sys, rec, i)) return false;
                    if (left != 0 && !text_system_rope_insert_leaf(sys, id, i, tmp, left)) return false;
                    leaf_index = i + (left != 0 ? 1u : 0u);
                    U32 inserted = 0;
                    while (inserted < len) {
                        U32 chunk = len - inserted;
                        if (chunk > 16) chunk = 16;
                        if (!text_system_rope_insert_leaf(sys, id, leaf_index, src + inserted, chunk)) return false;
                        inserted += chunk;
                        leaf_index += 1u;
                    }
                    if (right != 0 && !text_system_rope_insert_leaf(sys, id, leaf_index, tmp2, right)) return false;
                    return true;
                }
                leaf_index = off == seen ? i : i + 1u;
                break;
            }
            seen += n;
        }
    }
    U32 inserted = 0;
    while (inserted < len) {
        U32 chunk = len - inserted;
        if (chunk > 16) chunk = 16;
        if (!text_system_rope_insert_leaf(sys, id, leaf_index, src + inserted, chunk)) return false;
        inserted += chunk;
        leaf_index += 1u;
    }
    return true;
}

bool text_system_rope_delete(TextSystem* sys, TextRopeId id, U32 off, U32 len) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr || off > rec->units || len > rec->units - off) return false;
    if (len == 0) return true;
    U32 end = off + len;
    U8 saved[4096];
    U32 keep_n = rec->units - len;
    if (keep_n > 4096) return false;
    U32 n = 0;
    if (off != 0) n += text_system_rope_read(sys, id, 0, saved, off);
    if (end < rec->units) n += text_system_rope_read(sys, id, end, saved + n, rec->units - end);
    while (text_system_rope_leaves(sys, id) != 0) {
        if (!text_system_rope_delete_leaf(sys, id, 0)) return false;
    }
    if (n == 0) return true;
    return text_system_rope_insert(sys, id, 0, saved, n);
}

bool text_system_rope_check(TextSystem* sys, TextRopeId id, char* err, U32 err_cap) {
    if (err != nullptr && err_cap != 0) err[0] = 0;
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) {
        err_set(err, err_cap, "rope");
        return false;
    }
    TextNodeHdl root = text_rope_hdl_from_v(sys, rec->root);
    return text_rope_check_root(sys, root, rec->units, err, err_cap);
}

bool text_system_rope_set_persist(TextSystem* sys, TextRopeId id) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return false;
    rec->persist = 1;
    if (rec->write_version == 0) rec->write_version = 1;
    return true;
}

U32 text_system_rope_version(TextSystem* sys, TextRopeId id) {
    TextRopeRec* rec = rope_live(sys, id);
    return rec == nullptr ? 0 : rec->write_version;
}

U32 text_system_rope_versions(TextSystem* sys, TextRopeId id) {
    TextRopeRec* rec = rope_live(sys, id);
    return rec == nullptr ? 0 : rec->versions;
}

bool text_system_rope_publish(TextSystem* sys, TextRopeId id) {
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

U32 text_system_rope_version_units(TextSystem* sys, TextRopeId id, U32 version) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return 0;
    if (version == rec->write_version) return rec->units;
    TextRopeVer* ver = find_version(sys, rec, version);
    return ver == nullptr ? 0 : ver->units;
}

U32 text_system_rope_version_read(TextSystem* sys, TextRopeId id, U32 version, U32 off, void* out, U32 out_size) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return 0;
    U32 root_v = rec->root;
    if (version != rec->write_version) {
        TextRopeVer* ver = find_version(sys, rec, version);
        if (ver == nullptr) return 0;
        root_v = ver->root;
    }
    if (root_v == 0) return 0;
    return root_read(sys, text_rope_hdl_from_v(sys, root_v), off, out, out_size);
}

TextNodeHdl text_system_rope_root(TextSystem* sys, TextRopeId id) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return text_node_hdl_none();
    return text_rope_hdl_from_v(sys, rec->root);
}

TextNodeHdl text_system_rope_version_root(TextSystem* sys, TextRopeId id, U32 version) {
    TextRopeRec* rec = rope_live(sys, id);
    if (rec == nullptr) return text_node_hdl_none();
    if (version == rec->write_version) return text_rope_hdl_from_v(sys, rec->root);
    TextRopeVer* ver = find_version(sys, rec, version);
    if (ver == nullptr) return text_node_hdl_none();
    return text_rope_hdl_from_v(sys, ver->root);
}

}
