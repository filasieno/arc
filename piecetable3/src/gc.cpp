#include "piecetable3/document.hpp"
#include "line_node_store.hpp"
#include "piecetable3/line_node.hpp"
#include "segment_pool_store.hpp"
#include "text_doc_store.hpp"
#include "text_node_hdl_pool_store.hpp"
#include "text_rec_store.hpp"

namespace piecetable3 {

enum GcPhase : U32 {
    GcIdle = 0,
    GcMark = 1,
    GcSweep = 2,
    GcCompact = 3,
};

static TextNodeHeader* header_of(ArcState* state, TextNodeHdl hdl) {
    if (state == nullptr || text_node_hdl_is_none(hdl)) return nullptr;
    U8* raw = segment_pool_at(state->segs, text_node_hdl_segment(state->hdls, hdl), text_node_hdl_offset(state->hdls, hdl));
    return (TextNodeHeader*)raw;
}

static void paint_all_white(ArcState* state) {
    U32 slots = text_node_hdl_pool_slots(state->hdls);
    for (U32 i = 1; i < slots; i++) {
        TextNodeHdl hdl = text_node_hdl_from_slot(state->hdls, i);
        if (!text_node_hdl_is_none(hdl)) text_node_hdl_set_color(state->hdls, hdl, TextNodeWhite);
    }
}

static void grey_push(ArcState* state, TextNodeHdl hdl) {
    TextNodeHeader* header = header_of(state, hdl);
    if (header == nullptr) return;
    header->gc_next = state->grey_head;
    state->grey_head = hdl.v;
    text_node_hdl_set_color(state->hdls, hdl, TextNodeGrey);
}

static TextNodeHdl grey_pop(ArcState* state) {
    TextNodeHdl none{};
    if (state->grey_head == 0) return none;
    TextNodeHdl hdl = text_node_hdl_from_slot(state->hdls, state->grey_head);
    TextNodeHeader* header = header_of(state, hdl);
    state->grey_head = header == nullptr ? 0 : header->gc_next;
    if (header != nullptr) header->gc_next = 0;
    return hdl;
}

static void shade(ArcState* state, U32 slot) {
    if (slot == 0) return;
    TextNodeHdl hdl = text_node_hdl_from_slot(state->hdls, slot);
    if (text_node_hdl_is_none(hdl)) return;
    if (text_node_hdl_color(state->hdls, hdl) != TextNodeWhite) return;
    grey_push(state, hdl);
}

static void shade_link(ArcState* state, LineLink link) {
    shade(state, link.target);
}

static void scan_node(ArcState* state, TextNodeHdl hdl) {
    TextNodeHeader* header = header_of(state, hdl);
    if (header == nullptr) return;
    U8* raw = (U8*)header;
    TextNodeType type = (TextNodeType)header->type;
    if (type == TextNodeSlice || type == TextNodeInline || type == TextNodeRecord) return;
    if (type == TextNode2 || type == TextNode3) {
        TextLeafNode* node = (TextLeafNode*)raw;
        U32 count = type == TextNode2 ? 2u : 3u;
        for (U32 i = 0; i < count; i++) shade_link(state, node->child[i]);
        return;
    }
    if (type == TextNodeLeaf4 || type == TextNodeLeaf8 || type == TextNodeLeaf16 || type == TextNodeInner4 || type == TextNodeInner8 || type == TextNodeInner16) {
        LineLink* links = (LineLink*)(raw + 32);
        U8 count = raw[17];
        U8 cls = raw[16];
        for (U8 i = 0; i < count && i < cls; i++) shade_link(state, links[i]);
    }
}

static bool next_root(ArcState* state, TextNodeHdl* out) {
    TextDocRootRec* docs = (TextDocRootRec*)state->docs.ptr;
    while (state->root_doc < state->doc_table.slots) {
        if (docs[state->root_doc].live == 0) {
            state->root_doc += 1u;
            state->root_walk = 0;
            state->root_left = 0;
            continue;
        }
        if (state->root_left == 0) {
            state->root_walk = docs[state->root_doc].root;
            state->root_left = docs[state->root_doc].versions;
        }
        if (state->root_left == 0) {
            state->root_doc += 1u;
            continue;
        }
        TextDocRoot* root = text_doc_root_ptr(&state->root_table, state->root_walk);
        state->root_walk = root == nullptr ? 0 : root->prev;
        state->root_left -= 1u;
        if (state->root_left == 0) state->root_doc += 1u;
        if (root != nullptr && root->tree != 0) {
            *out = text_node_hdl_from_slot(state->hdls, root->tree);
            if (!text_node_hdl_is_none(*out)) return true;
        }
    }
    return false;
}

void text_doc_gc_begin(ArcState* state) {
    if (state == nullptr) return;
    paint_all_white(state);
    state->gc_phase = GcMark;
    state->grey_head = 0;
    state->root_doc = 1;
    state->root_walk = 0;
    state->root_left = 0;
    state->sweep_seg = 0;
    state->sweep_off = 0;
    state->compact_seg = 0;
    state->compact_off = 0;
}

static U32 mark_step(ArcState* state, U32 budget) {
    U32 spent = 0;
    while (budget > 0) {
        if (state->grey_head == 0) {
            TextNodeHdl root{};
            if (next_root(state, &root)) {
                shade(state, root.v);
                continue;
            }
            state->gc_phase = GcSweep;
            state->sweep_seg = 0;
            return spent;
        }
        TextNodeHdl hdl = grey_pop(state);
        if (!text_node_hdl_is_none(hdl)) {
            scan_node(state, hdl);
            text_node_hdl_set_color(state->hdls, hdl, TextNodeBlack);
        }
        budget -= 1u;
        spent += 1u;
    }
    return spent;
}

static SegmentHeader* seg_header(ArcState* state, U32 id) {
    if (id == 0 || id > segment_pool_count(state->segs)) return nullptr;
    SegmentId seg{};
    seg.v = id;
    return (SegmentHeader*)segment_pool_at(state->segs, seg, 0);
}

static U32 sweep_step(ArcState* state, U32 budget) {
    U32 spent = 0;
    while (budget > 0) {
        if (state->sweep_seg == 0) {
            state->sweep_seg = 1;
            state->sweep_off = kSegmentHeaderBytes;
            SegmentHeader* first = seg_header(state, 1);
            if (first != nullptr) {
                first->live_bytes = 0;
                first->live_nodes = 0;
                first->sweep_off = kSegmentHeaderBytes;
            }
        }
        if (state->sweep_seg > segment_pool_count(state->segs)) {
            state->gc_phase = GcCompact;
            state->compact_seg = 1;
            state->compact_off = kSegmentHeaderBytes;
            return spent;
        }
        SegmentHeader* header = seg_header(state, state->sweep_seg);
        if (header == nullptr || header->state != 1) {
            state->sweep_seg += 1u;
            state->sweep_off = kSegmentHeaderBytes;
            continue;
        }
        if (state->sweep_off >= header->used) {
            if (header->live_nodes == 0 && state->sweep_seg != segment_pool_current(state->segs).v) {
                SegmentId rel{};
                rel.v = state->sweep_seg;
                segment_pool_release(state->segs, rel);
            }
            state->sweep_seg += 1u;
            state->sweep_off = kSegmentHeaderBytes;
            SegmentHeader* next = seg_header(state, state->sweep_seg);
            if (next != nullptr && next->state == 1) {
                next->live_bytes = 0;
                next->live_nodes = 0;
            }
            continue;
        }
        SegmentId seg{};
        seg.v = state->sweep_seg;
        U8* raw = segment_pool_at(state->segs, seg, state->sweep_off);
        if (raw == nullptr) {
            state->sweep_off = header->used;
            continue;
        }
        TextNodeHeader* node = (TextNodeHeader*)raw;
        U32 bytes = node->bytes;
        if (bytes < 16u) bytes = 16u;
        TextNodeHdl hdl = text_node_hdl_from_slot(state->hdls, node->self);
        if (!text_node_hdl_is_none(hdl) && text_node_hdl_color(state->hdls, hdl) == TextNodeBlack) {
            header->live_bytes += bytes;
            header->live_nodes += 1u;
        } else if (!text_node_hdl_is_none(hdl) && text_node_hdl_color(state->hdls, hdl) == TextNodeWhite) {
            text_node_hdl_free(state->hdls, hdl);
        }
        state->sweep_off += bytes;
        header->sweep_off = state->sweep_off;
        budget -= 1u;
        spent += 1u;
    }
    return spent;
}

static bool segment_sparse(SegmentHeader* header, U32 current) {
    if (header == nullptr || header->state != 1) return false;
    if (header->segment == current) return false;
    if (header->live_nodes == 0) return false;
    U32 payload = kSegmentBytes - kSegmentHeaderBytes;
    return header->live_bytes <= payload / 4u;
}

static U32 compact_step(ArcState* state, U32 budget) {
    U32 spent = 0;
    U32 current = segment_pool_current(state->segs).v;
    while (budget > 0) {
        if (state->compact_seg == 0 || state->compact_seg > segment_pool_count(state->segs)) {
            state->gc_phase = GcIdle;
            return spent;
        }
        SegmentHeader* header = seg_header(state, state->compact_seg);
        if (!segment_sparse(header, current)) {
            state->compact_seg += 1u;
            state->compact_off = kSegmentHeaderBytes;
            continue;
        }
        if (state->compact_off >= header->used) {
            SegmentId rel{};
            rel.v = state->compact_seg;
            segment_pool_release(state->segs, rel);
            state->compact_seg += 1u;
            state->compact_off = kSegmentHeaderBytes;
            continue;
        }
        SegmentId seg{};
        seg.v = state->compact_seg;
        U8* raw = segment_pool_at(state->segs, seg, state->compact_off);
        if (raw == nullptr) {
            state->compact_off = header->used;
            continue;
        }
        TextNodeHeader* node = (TextNodeHeader*)raw;
        U32 bytes = node->bytes < 16u ? 16u : node->bytes;
        TextNodeHdl hdl = text_node_hdl_from_slot(state->hdls, node->self);
        state->compact_off += bytes;
        if (text_node_hdl_is_none(hdl)) {
            budget -= 1u;
            spent += 1u;
            continue;
        }
        SegmentId dest{};
        U32 off = 0;
        if (!segment_pool_alloc_node(state->segs, bytes, &dest, &off)) {
            state->gc_phase = GcIdle;
            return spent;
        }
        U8* out = segment_pool_at(state->segs, dest, off);
        if (out != nullptr) {
            for (U32 i = 0; i < bytes; i++) out[i] = raw[i];
            text_node_hdl_move(state->hdls, hdl, dest, off);
        }
        budget -= 1u;
        spent += 1u;
    }
    return spent;
}

U32 text_doc_gc_step(ArcState* state, U32 budget) {
    if (state == nullptr || budget == 0) return 0;
    if (state->gc_phase == GcIdle) text_doc_gc_begin(state);
    if (state->gc_phase == GcMark) return mark_step(state, budget);
    if (state->gc_phase == GcSweep) return sweep_step(state, budget);
    if (state->gc_phase == GcCompact) return compact_step(state, budget);
    return 0;
}

bool text_doc_gc_pending(ArcState* state) {
    return state != nullptr && state->gc_phase != GcIdle;
}

void text_doc_collect(ArcState* state) {
    if (state == nullptr) return;
    text_doc_gc_begin(state);
    while (text_doc_gc_pending(state)) text_doc_gc_step(state, 32);
}

}
