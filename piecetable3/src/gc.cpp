#include "piecetable3/document.hpp"
#include "line_node_store.hpp"
#include "line_node.hpp"
#include "segment_pool.hpp"
#include "text_node_hdl_pool.hpp"
#include "segment_pool_store.hpp"
#include "text_doc_store.hpp"
#include "text_node_hdl_pool_store.hpp"
#include "text_rec_store.hpp"
#include "text_document_system_store.hpp"

namespace piecetable3 {

enum GcPhase : U32 {
    GcIdle = 0,
    GcMark = 1,
    GcSweep = 2,
    GcCompact = 3,
};

static TextNodeHeader* header_of(ArcState* state, TextNodeHdl hdl) {
    if (state == nullptr || text_node_hdl_is_none(hdl)) return nullptr;
    U8* raw = segment_pool_at(state->text.segs, text_node_hdl_segment(state->text.hdls, hdl), text_node_hdl_offset(state->text.hdls, hdl));
    return (TextNodeHeader*)raw;
}

static void paint_all_white(ArcState* state) {
    U32 slots = text_node_hdl_pool_slots(state->text.hdls);
    for (U32 i = 1; i < slots; i++) {
        TextNodeHdl hdl = text_node_hdl_from_slot(state->text.hdls, i);
        if (!text_node_hdl_is_none(hdl)) text_node_hdl_set_color(state->text.hdls, hdl, TextNodeWhite);
    }
}

static void grey_push(ArcState* state, TextNodeHdl hdl) {
    TextNodeHeader* header = header_of(state, hdl);
    if (header == nullptr) return;
    text_node_header_set_gc_next(header, state->text.grey_head);
    state->text.grey_head = hdl.v;
    text_node_hdl_set_color(state->text.hdls, hdl, TextNodeGrey);
}

static TextNodeHdl grey_pop(ArcState* state) {
    TextNodeHdl none{};
    if (state->text.grey_head == 0) return none;
    TextNodeHdl hdl = text_node_hdl_from_slot(state->text.hdls, state->text.grey_head);
    TextNodeHeader* header = header_of(state, hdl);
    state->text.grey_head = header == nullptr ? 0 : text_node_header_gc_next(header);
    if (header != nullptr) text_node_header_set_gc_next(header, 0);
    return hdl;
}

static void shade(ArcState* state, U32 slot) {
    if (slot == 0) return;
    TextNodeHdl hdl = text_node_hdl_from_slot(state->text.hdls, slot);
    if (text_node_hdl_is_none(hdl)) return;
    if (text_node_hdl_color(state->text.hdls, hdl) != TextNodeWhite) return;
    grey_push(state, hdl);
}

static void shade_link(ArcState* state, LineLink link) {
    shade(state, link.target);
}

static void scan_node(ArcState* state, TextNodeHdl hdl) {
    TextNodeHeader* header = header_of(state, hdl);
    if (header == nullptr) return;
    U8* raw = (U8*)header;
    TextNodeType type = (TextNodeType)text_node_header_type(header);
    if (type == TextNodeSlice || type == TextNodeInline || type == TextNodeRecord) return;
    if (type == TextNode2 || type == TextNode3) {
        TextLeafNode* node = (TextLeafNode*)raw;
        U32 count = type == TextNode2 ? 2u : 3u;
        for (U32 i = 0; i < count; i++) shade_link(state, node->child[i]);
        return;
    }
    if (type == TextNodeLeaf4 || type == TextNodeLeaf8 || type == TextNodeLeaf16 || type == TextNodeInner4 || type == TextNodeInner8 || type == TextNodeInner16) {
        LineLink* links = (LineLink*)(raw + 28);
        U8 count = raw[13];
        U8 cls = raw[12];
        for (U8 i = 0; i < count && i < cls; i++) shade_link(state, links[i]);
    }
}

static bool next_root(ArcState* state, TextNodeHdl* out) {
    TextDocRootRec* docs = (TextDocRootRec*)state->text.docs.ptr;
    while (state->text.root_doc < state->text.doc_table.slots) {
        if (docs[state->text.root_doc].live == 0) {
            state->text.root_doc += 1u;
            state->text.root_walk = 0;
            state->text.root_left = 0;
            continue;
        }
        if (state->text.root_left == 0) {
            state->text.root_walk = docs[state->text.root_doc].root;
            state->text.root_left = docs[state->text.root_doc].versions;
        }
        if (state->text.root_left == 0) {
            state->text.root_doc += 1u;
            continue;
        }
        TextDocRoot* root = text_doc_root_ptr(&state->text.root_table, state->text.root_walk);
        state->text.root_walk = root == nullptr ? 0 : root->prev;
        state->text.root_left -= 1u;
        if (state->text.root_left == 0) state->text.root_doc += 1u;
        if (root != nullptr && root->tree != 0) {
            *out = text_node_hdl_from_slot(state->text.hdls, root->tree);
            if (!text_node_hdl_is_none(*out)) return true;
        }
    }
    return false;
}

void text_system_gc_begin(ArcState* state) {
    if (state == nullptr) return;
    paint_all_white(state);
    state->text.gc_phase = GcMark;
    state->text.grey_head = 0;
    state->text.root_doc = 1;
    state->text.root_walk = 0;
    state->text.root_left = 0;
    state->text.sweep_seg = 0;
    state->text.sweep_off = 0;
    state->text.compact_seg = 0;
    state->text.compact_off = 0;
}

static U32 mark_step(ArcState* state, U32 budget) {
    U32 spent = 0;
    while (budget > 0) {
        if (state->text.grey_head == 0) {
            TextNodeHdl root{};
            if (next_root(state, &root)) {
                shade(state, root.v);
                continue;
            }
            state->text.gc_phase = GcSweep;
            state->text.sweep_seg = 0;
            return spent;
        }
        TextNodeHdl hdl = grey_pop(state);
        if (!text_node_hdl_is_none(hdl)) {
            scan_node(state, hdl);
            text_node_hdl_set_color(state->text.hdls, hdl, TextNodeBlack);
        }
        budget -= 1u;
        spent += 1u;
    }
    return spent;
}

static SegmentHeader* seg_header(ArcState* state, U32 id) {
    if (id == 0 || id > segment_pool_count(state->text.segs)) return nullptr;
    SegmentId seg{};
    seg.v = id;
    return (SegmentHeader*)segment_pool_at(state->text.segs, seg, 0);
}

static U32 sweep_step(ArcState* state, U32 budget) {
    U32 spent = 0;
    while (budget > 0) {
        if (state->text.sweep_seg == 0) {
            state->text.sweep_seg = 1;
            state->text.sweep_off = kSegmentHeaderBytes;
            SegmentHeader* first = seg_header(state, 1);
            if (first != nullptr) {
                first->live_bytes = 0;
                first->live_nodes = 0;
                first->sweep_off = kSegmentHeaderBytes;
            }
        }
        if (state->text.sweep_seg > segment_pool_count(state->text.segs)) {
            state->text.gc_phase = GcCompact;
            state->text.compact_seg = 1;
            state->text.compact_off = kSegmentHeaderBytes;
            return spent;
        }
        SegmentHeader* header = seg_header(state, state->text.sweep_seg);
        if (header == nullptr || header->state != 1) {
            state->text.sweep_seg += 1u;
            state->text.sweep_off = kSegmentHeaderBytes;
            continue;
        }
        if (state->text.sweep_off >= header->used) {
            if (header->live_nodes == 0 && state->text.sweep_seg != segment_pool_current(state->text.segs).v) {
                SegmentId rel{};
                rel.v = state->text.sweep_seg;
                segment_pool_release(state->text.segs, rel);
            }
            state->text.sweep_seg += 1u;
            state->text.sweep_off = kSegmentHeaderBytes;
            SegmentHeader* next = seg_header(state, state->text.sweep_seg);
            if (next != nullptr && next->state == 1) {
                next->live_bytes = 0;
                next->live_nodes = 0;
            }
            continue;
        }
        SegmentId seg{};
        seg.v = state->text.sweep_seg;
        U8* raw = segment_pool_at(state->text.segs, seg, state->text.sweep_off);
        if (raw == nullptr) {
            state->text.sweep_off = header->used;
            continue;
        }
        TextNodeHeader* node = (TextNodeHeader*)raw;
        U32 bytes = text_node_header_bytes(node);
        if (bytes < 16u) bytes = 16u;
        TextNodeHdl hdl = text_node_hdl_from_slot(state->text.hdls, text_node_header_self(node));
        if (!text_node_hdl_is_none(hdl) && text_node_hdl_color(state->text.hdls, hdl) == TextNodeBlack) {
            header->live_bytes += bytes;
            header->live_nodes += 1u;
        } else if (!text_node_hdl_is_none(hdl) && text_node_hdl_color(state->text.hdls, hdl) == TextNodeWhite) {
            text_node_hdl_free(state->text.hdls, hdl);
        }
        state->text.sweep_off += bytes;
        header->sweep_off = state->text.sweep_off;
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
    U32 current = segment_pool_current(state->text.segs).v;
    while (budget > 0) {
        if (state->text.compact_seg == 0 || state->text.compact_seg > segment_pool_count(state->text.segs)) {
            state->text.gc_phase = GcIdle;
            return spent;
        }
        SegmentHeader* header = seg_header(state, state->text.compact_seg);
        if (!segment_sparse(header, current)) {
            state->text.compact_seg += 1u;
            state->text.compact_off = kSegmentHeaderBytes;
            continue;
        }
        if (state->text.compact_off >= header->used) {
            SegmentId rel{};
            rel.v = state->text.compact_seg;
            segment_pool_release(state->text.segs, rel);
            state->text.compact_seg += 1u;
            state->text.compact_off = kSegmentHeaderBytes;
            continue;
        }
        SegmentId seg{};
        seg.v = state->text.compact_seg;
        U8* raw = segment_pool_at(state->text.segs, seg, state->text.compact_off);
        if (raw == nullptr) {
            state->text.compact_off = header->used;
            continue;
        }
        TextNodeHeader* node = (TextNodeHeader*)raw;
        U32 bytes = text_node_header_bytes(node) < 16u ? 16u : text_node_header_bytes(node);
        TextNodeHdl hdl = text_node_hdl_from_slot(state->text.hdls, text_node_header_self(node));
        state->text.compact_off += bytes;
        if (text_node_hdl_is_none(hdl)) {
            budget -= 1u;
            spent += 1u;
            continue;
        }
        SegmentId dest{};
        U32 off = 0;
        if (!segment_pool_alloc_node(state->text.segs, bytes, &dest, &off)) {
            state->text.gc_phase = GcIdle;
            return spent;
        }
        U8* out = segment_pool_at(state->text.segs, dest, off);
        if (out != nullptr) {
            for (U32 i = 0; i < bytes; i++) out[i] = raw[i];
            text_node_hdl_move(state->text.hdls, hdl, dest, off);
        }
        budget -= 1u;
        spent += 1u;
    }
    return spent;
}

U32 text_system_gc_step(ArcState* state, U32 budget) {
    if (state == nullptr || budget == 0) return 0;
    if (state->text.gc_phase == GcIdle) text_system_gc_begin(state);
    if (state->text.gc_phase == GcMark) return mark_step(state, budget);
    if (state->text.gc_phase == GcSweep) return sweep_step(state, budget);
    if (state->text.gc_phase == GcCompact) return compact_step(state, budget);
    return 0;
}

bool text_system_gc_pending(ArcState* state) {
    return state != nullptr && state->text.gc_phase != GcIdle;
}

void text_system_collect(ArcState* state) {
    if (state == nullptr) return;
    text_system_gc_begin(state);
    while (text_system_gc_pending(state)) text_system_gc_step(state, 32);
}

}
