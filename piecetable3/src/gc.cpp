#include "piecetable3/document.hpp"
#include "line_node.hpp"
#include "segment_pool.hpp"
#include "segment_pool_store.hpp"
#include "segment_record.hpp"
#include "segment_record_store.hpp"
#include "text_node_hdl_pool.hpp"
#include "text_doc_store.hpp"
#include "text_node_hdl_pool_store.hpp"
#include "text_rec_store.hpp"
#include "text_document_system_store.hpp"

#include "pe/mem.hpp"

namespace piecetable3 {

enum GcPhase : U32 {
    GcIdle = 0,
    GcMark = 1,
    GcSweep = 2,
    GcCompact = 3,
    GcPaint = 4,
};

static void keep_live_tree(TextDocumentSystem* sys, U32 self);

static void shade_grey(TextDocumentSystem* sys, TextNodeHdl hdl) {
    if (sys == nullptr || text_node_hdl_is_none(hdl)) return;
    if (text_node_hdl_color(sys->hdls, hdl) != TextNodeWhite) return;
    text_node_hdl_set_gc_next(sys->hdls, hdl, sys->grey_head);
    sys->grey_head = hdl.v;
    text_node_hdl_set_color(sys->hdls, hdl, TextNodeGrey);
}

static void keep_black(TextDocumentSystem* sys, TextNodeHdl hdl) {
    if (sys == nullptr || text_node_hdl_is_none(hdl)) return;
    if (text_node_hdl_color(sys->hdls, hdl) == TextNodeBlack) return;
    text_node_hdl_set_color(sys->hdls, hdl, TextNodeBlack);
}

void text_gc_on_free(TextDocumentSystem* sys, U32 self) {
    if (sys == nullptr || self == 0 || sys->grey_head == 0) return;
    TextNodeHdl hdl = text_node_hdl_from_slot(sys->hdls, self);
    if (text_node_hdl_is_none(hdl)) return;
    U32 next = text_node_hdl_gc_next(sys->hdls, hdl);
    if (sys->grey_head == self) {
        sys->grey_head = next;
        text_node_hdl_set_gc_next(sys->hdls, hdl, 0);
        return;
    }
    U32 walk = sys->grey_head;
    for (U32 n = 0; n < text_node_hdl_pool_slots(sys->hdls) && walk != 0; n++) {
        TextNodeHdl cur = text_node_hdl_from_slot(sys->hdls, walk);
        if (text_node_hdl_is_none(cur)) return;
        U32 cur_next = text_node_hdl_gc_next(sys->hdls, cur);
        if (cur_next == self) {
            text_node_hdl_set_gc_next(sys->hdls, cur, next);
            text_node_hdl_set_gc_next(sys->hdls, hdl, 0);
            return;
        }
        walk = cur_next;
    }
}

void text_gc_on_alloc(TextDocumentSystem* sys, U32 self) {
    if (sys == nullptr || self == 0) return;
    TextNodeHdl hdl = text_node_hdl_from_slot(sys->hdls, self);
    if (text_node_hdl_is_none(hdl)) return;
    if (sys->gc_phase == GcMark) shade_grey(sys, hdl);
    else if (sys->gc_phase == GcSweep || sys->gc_phase == GcCompact) keep_black(sys, hdl);
}

void text_gc_write_barrier(TextDocumentSystem* sys, U32 parent, U32 child) {
    if (sys == nullptr || parent == 0 || child == 0) return;
    TextNodeHdl from = text_node_hdl_from_slot(sys->hdls, parent);
    TextNodeHdl to = text_node_hdl_from_slot(sys->hdls, child);
    if (text_node_hdl_is_none(from) || text_node_hdl_is_none(to)) return;
    if (sys->gc_phase == GcMark) {
        if (text_node_hdl_color(sys->hdls, from) != TextNodeBlack) return;
        shade_grey(sys, to);
        return;
    }
    if (sys->gc_phase == GcSweep || sys->gc_phase == GcCompact) keep_live_tree(sys, child);
}

void text_gc_root_store(TextDocumentSystem* sys, U32 child) {
    if (sys == nullptr || child == 0) return;
    TextNodeHdl hdl = text_node_hdl_from_slot(sys->hdls, child);
    if (text_node_hdl_is_none(hdl)) return;
    if (sys->gc_phase == GcMark || sys->gc_phase == GcPaint) shade_grey(sys, hdl);
    else if (sys->gc_phase == GcSweep || sys->gc_phase == GcCompact) keep_live_tree(sys, child);
}

static U32 paint_step(ArcState* state, U32 budget) {
    U32 spent = 0;
    U32 slots = text_node_hdl_pool_slots(state->text.hdls);
    if (state->text.paint_slot == 0) state->text.paint_slot = 1;
    while (budget > 0 && state->text.paint_slot < slots) {
        TextNodeHdl hdl = text_node_hdl_from_slot(state->text.hdls, state->text.paint_slot);
        if (!text_node_hdl_is_none(hdl) && text_node_hdl_color(state->text.hdls, hdl) != TextNodeGrey) {
            text_node_hdl_set_color(state->text.hdls, hdl, TextNodeWhite);
        }
        state->text.paint_slot += 1u;
        budget -= 1u;
        spent += 1u;
    }
    if (state->text.paint_slot >= slots) state->text.gc_phase = GcMark;
    return spent;
}

static void grey_push(ArcState* state, TextNodeHdl hdl) {
    if (text_node_hdl_is_none(hdl)) return;
    text_node_hdl_set_gc_next(state->text.hdls, hdl, state->text.grey_head);
    state->text.grey_head = hdl.v;
    text_node_hdl_set_color(state->text.hdls, hdl, TextNodeGrey);
}

static TextNodeHdl grey_pop(ArcState* state) {
    TextNodeHdl none{};
    if (state->text.grey_head == 0) return none;
    TextNodeHdl hdl = text_node_hdl_from_slot(state->text.hdls, state->text.grey_head);
    U32 next = text_node_hdl_is_none(hdl) ? 0 : text_node_hdl_gc_next(state->text.hdls, hdl);
    state->text.grey_head = next;
    if (!text_node_hdl_is_none(hdl)) text_node_hdl_set_gc_next(state->text.hdls, hdl, 0);
    return hdl;
}

static void shade(ArcState* state, U32 slot) {
    if (slot == 0) return;
    TextNodeHdl hdl = text_node_hdl_from_slot(state->text.hdls, slot);
    if (text_node_hdl_is_none(hdl)) return;
    if (text_node_hdl_color(state->text.hdls, hdl) != TextNodeWhite) return;
    grey_push(state, hdl);
}

static void scan_node(ArcState* state, TextNodeHdl hdl) {
    U8* body = segment_record_body(&state->text, hdl.v);
    if (body == nullptr) return;
    SegmentRecord kind = segment_record_kind(body);
    if (kind >= SegmentRecordLineVecLeaf2 && kind <= SegmentRecordLineVecLeaf16) {
        U32 count = segment_node_count(body);
        const LineLink* links = segment_line_vec_leaf_links_c(body);
        for (U32 i = 0; i < count; i++) shade(state, line_link_rope(links[i]).v);
        return;
    }
    if (kind >= SegmentRecordLineVecInner2 && kind <= SegmentRecordLineVecInner16) {
        U32 count = segment_node_count(body);
        const U32* kids = segment_line_vec_inner_kids_c(body);
        for (U32 i = 0; i < count; i++) shade(state, kids[i]);
        return;
    }
    if (kind == SegmentRecordLineRopeInner2 || kind == SegmentRecordLineRopeInner3) {
        U32 count = segment_node_count(body);
        const U32* kids = segment_line_rope_inner_kids_c(body);
        for (U32 i = 0; i < count; i++) shade(state, kids[i]);
    }
}

static void keep_live_tree(TextDocumentSystem* sys, U32 self) {
    if (sys == nullptr || self == 0) return;
    TextNodeHdl root = text_node_hdl_from_slot(sys->hdls, self);
    if (text_node_hdl_is_none(root)) return;
    if (text_node_hdl_color(sys->hdls, root) == TextNodeBlack) return;
    shade_grey(sys, root);
    while (sys->grey_head != 0) {
        TextNodeHdl hdl = text_node_hdl_from_slot(sys->hdls, sys->grey_head);
        U32 next = text_node_hdl_is_none(hdl) ? 0 : text_node_hdl_gc_next(sys->hdls, hdl);
        sys->grey_head = next;
        if (text_node_hdl_is_none(hdl)) continue;
        text_node_hdl_set_gc_next(sys->hdls, hdl, 0);
        U8* body = segment_record_body(sys, hdl.v);
        if (body != nullptr) {
            SegmentRecord kind = segment_record_kind(body);
            if (kind >= SegmentRecordLineVecLeaf2 && kind <= SegmentRecordLineVecLeaf16) {
                U32 count = segment_node_count(body);
                const LineLink* links = segment_line_vec_leaf_links_c(body);
                for (U32 i = 0; i < count; i++) {
                    U32 rope = line_link_rope(links[i]).v;
                    if (rope == 0) continue;
                    TextNodeHdl child = text_node_hdl_from_slot(sys->hdls, rope);
                    if (!text_node_hdl_is_none(child) && text_node_hdl_color(sys->hdls, child) != TextNodeBlack) shade_grey(sys, child);
                }
            } else if (kind >= SegmentRecordLineVecInner2 && kind <= SegmentRecordLineVecInner16) {
                U32 count = segment_node_count(body);
                const U32* kids = segment_line_vec_inner_kids_c(body);
                for (U32 i = 0; i < count; i++) {
                    if (kids[i] == 0) continue;
                    TextNodeHdl child = text_node_hdl_from_slot(sys->hdls, kids[i]);
                    if (!text_node_hdl_is_none(child) && text_node_hdl_color(sys->hdls, child) != TextNodeBlack) shade_grey(sys, child);
                }
            } else if (kind == SegmentRecordLineRopeInner2 || kind == SegmentRecordLineRopeInner3) {
                U32 count = segment_node_count(body);
                const U32* kids = segment_line_rope_inner_kids_c(body);
                for (U32 i = 0; i < count; i++) {
                    if (kids[i] == 0) continue;
                    TextNodeHdl child = text_node_hdl_from_slot(sys->hdls, kids[i]);
                    if (!text_node_hdl_is_none(child) && text_node_hdl_color(sys->hdls, child) != TextNodeBlack) shade_grey(sys, child);
                }
            }
        }
        text_node_hdl_set_color(sys->hdls, hdl, TextNodeBlack);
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
    text_system_debug_check(state, "before");
    if (state == nullptr) return;
    state->text.gc_phase = GcPaint;
    state->text.grey_head = 0;
    state->text.paint_slot = 1;
    state->text.root_doc = 1;
    state->text.root_walk = 0;
    state->text.root_left = 0;
    state->text.sweep_seg = 0;
    state->text.sweep_off = 0;
    state->text.compact_seg = 0;
    state->text.compact_off = 0;
    text_system_debug_check(state, "after");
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
    if (id == 0 || id > segment_count(&state->text)) return nullptr;
    SegmentId seg{};
    seg.v = id;
    return (SegmentHeader*)segment_at(&state->text, seg, 0);
}

static U32 rec_bytes_from_header(U8* rec) {
    return segment_header_bytes(rec);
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
        if (state->text.sweep_seg > segment_count(&state->text)) {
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
        if (state->text.sweep_off + kMinWildBytes > kSegmentBytes) {
            if (header->live_nodes == 0 && state->text.sweep_seg != segment_current(&state->text).v) {
                SegmentId rel{};
                rel.v = state->text.sweep_seg;
                segment_free(&state->text, rel);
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
        U8* rec = segment_at(&state->text, seg, state->text.sweep_off);
        if (rec == nullptr) {
            state->text.sweep_off = kSegmentBytes;
            continue;
        }
        U8 kind = (U8)segment_header_kind(rec);
        U32 bytes = rec_bytes_from_header(rec);
        U32 min_bytes = segment_header_is_wild(rec) ? kMinWildBytes : kMinRecordBytes;
        if (bytes < min_bytes) {
            state->text.sweep_off = kSegmentBytes;
            continue;
        }
        U32 start = state->text.sweep_off;
        if (segment_record_is_live((SegmentRecord)kind)) {
            U32 self = ((U32)rec[1] | ((U32)rec[2] << 8) | ((U32)rec[3] << 16)) & 0x00ffffffu;
            TextNodeHdl hdl = text_node_hdl_from_slot(state->text.hdls, self);
            if (!text_node_hdl_is_none(hdl) && text_node_hdl_color(state->text.hdls, hdl) == TextNodeBlack) {
                header->live_bytes += bytes;
                header->live_nodes += 1u;
            } else {
                segment_live_delete(&state->text, self);
            }
        }
        state->text.sweep_off = segment_record_end(&state->text, seg, start);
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
    U32 current = segment_current(&state->text).v;
    while (budget > 0) {
        if (state->text.compact_seg == 0 || state->text.compact_seg > segment_count(&state->text)) {
            state->text.gc_phase = GcIdle;
            return spent;
        }
        SegmentHeader* header = seg_header(state, state->text.compact_seg);
        if (!segment_sparse(header, current)) {
            state->text.compact_seg += 1u;
            state->text.compact_off = kSegmentHeaderBytes;
            continue;
        }
        if (state->text.compact_off + kMinWildBytes > kSegmentBytes) {
            SegmentId rel{};
            rel.v = state->text.compact_seg;
            segment_free(&state->text, rel);
            state->text.compact_seg += 1u;
            state->text.compact_off = kSegmentHeaderBytes;
            continue;
        }
        SegmentId seg{};
        seg.v = state->text.compact_seg;
        U8* rec = segment_at(&state->text, seg, state->text.compact_off);
        if (rec == nullptr) {
            state->text.compact_off = kSegmentBytes;
            continue;
        }
        U8 kind = (U8)segment_header_kind(rec);
        U32 bytes = rec_bytes_from_header(rec);
        U32 min_bytes = segment_header_is_wild(rec) ? kMinWildBytes : kMinRecordBytes;
        if (bytes < min_bytes) {
            state->text.compact_off = kSegmentBytes;
            continue;
        }
        U32 start = state->text.compact_off;
        U32 old_body = start + kRecordHeaderBytes;
        state->text.compact_off += bytes;
        if (!segment_record_is_live((SegmentRecord)kind)) {
            budget -= 1u;
            spent += 1u;
            continue;
        }
        U32 self = ((U32)rec[1] | ((U32)rec[2] << 8) | ((U32)rec[3] << 16)) & 0x00ffffffu;
        TextNodeHdl hdl = text_node_hdl_from_slot(state->text.hdls, self);
        if (text_node_hdl_is_none(hdl)) {
            budget -= 1u;
            spent += 1u;
            continue;
        }
        SegmentId dest{};
        U32 off = 0;
        if (!segment_alloc_record_except(&state->text, bytes, seg, &dest, &off)) {
            state->text.gc_phase = GcIdle;
            return spent;
        }
        U8* out = segment_at(&state->text, dest, off);
        if (out != nullptr) {
            pe::mem_copy(out - kRecordHeaderBytes, rec, bytes);
            text_node_hdl_move(state->text.hdls, hdl, dest, off);
            segment_release_record(&state->text, seg, old_body);
            state->text.compact_off = segment_record_end(&state->text, seg, start);
        }
        budget -= 1u;
        spent += 1u;
    }
    return spent;
}

U32 text_system_gc_step(ArcState* state, U32 budget) {
    text_system_debug_check(state, "before");
    U32 spent = 0;
    if (state != nullptr && budget != 0) {
        if (state->text.gc_phase == GcIdle) text_system_gc_begin(state);
        if (state->text.gc_phase == GcPaint) spent = paint_step(state, budget);
        else if (state->text.gc_phase == GcMark) spent = mark_step(state, budget);
        else if (state->text.gc_phase == GcSweep) spent = sweep_step(state, budget);
        else if (state->text.gc_phase == GcCompact) spent = compact_step(state, budget);
    }
    text_system_debug_check(state, "after");
    return spent;
}

bool text_system_gc_pending(ArcState* state) {
    text_system_debug_check(state, "before");
    bool pending = state != nullptr && state->text.gc_phase != GcIdle;
    text_system_debug_check(state, "after");
    return pending;
}

void text_system_collect(ArcState* state) {
    text_system_debug_check(state, "before");
    if (state != nullptr) {
        text_system_gc_begin(state);
        while (text_system_gc_pending(state)) text_system_gc_step(state, 32);
    }
    text_system_debug_check(state, "after");
}

}
