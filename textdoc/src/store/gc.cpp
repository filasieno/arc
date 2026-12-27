#include "store/gc.hpp"
#include "textdoc/store.hpp"
#include "textdoc/utf8.hpp"
#include "store/types.hpp"
#include "store/support.hpp"
#include "store/piece_tree.hpp"
#include "store/line_tree.hpp"

#include <string.h>

namespace textdoc {

static void mark_reachable(Store* store, NodeId id, U8* seen) {
    if (id.v >= store->node_count || seen[id.v]) return;
    seen[id.v] = 1;
    U8* n = node_bytes(store, id);
    if (n[0] == 2) {
        for (U32 i = 0; i < n[1]; i++) mark_reachable(store, NodeId{get_u32(n + 16 + i * 12)}, seen);
    } else if (n[0] == 4) {
        for (U32 i = 0; i < n[1]; i++) mark_reachable(store, NodeId{get_u32(n + 16 + i * 16)}, seen);
    }
}

static void refresh_mutable_nodes(Store* store) {
    ensure_node_gc(store, store->node_count ? store->node_count : 1);
    U8* current_seen = (U8*)arena_alloc(temp_arena(store), store->node_count + 1, 1);
    U8* old_seen = (U8*)arena_alloc(temp_arena(store), store->node_count + 1, 1);
    memset(current_seen, 0, store->node_count + 1);
    memset(old_seen, 0, store->node_count + 1);
    memset(store->node_mutable, 0, store->node_count);
    for (U32 d = 0; d < store->doc_count; d++) {
        Doc* doc = &store->docs[d];
        if (!doc_current_is_last(doc)) {
            for (Root* r = doc_head(doc); r; r = r->next == &doc->sentinel ? nullptr : r->next) {
                if (!r->ver.live || r->ver.form != DocForm::Tree) continue;
                mark_reachable(store, r->ver.piece_root, old_seen);
                mark_reachable(store, r->ver.line_root, old_seen);
            }
            continue;
        }
        DocVer* cur = current(doc);
        if (cur->form == DocForm::Tree) {
            mark_reachable(store, cur->piece_root, current_seen);
            mark_reachable(store, cur->line_root, current_seen);
        }
    }
    for (U32 i = 0; i < store->node_count; i++) {
        store->node_mutable[i] = (current_seen[i] && !old_seen[i]) ? 1 : 0;
    }
}

static void gc_push_roots(Store* store) {
    for (U32 d = 0; d < store->doc_count; d++) {
        Doc* doc = &store->docs[d];
        for (Root* r = doc_head(doc); r; r = r->next == &doc->sentinel ? nullptr : r->next) {
            if (!r->ver.live || r->ver.form != DocForm::Tree) continue;
            shade_node(store, r->ver.piece_root);
            shade_node(store, r->ver.line_root);
        }
    }
}

static void gc_begin(Store* store) {
    ensure_node_gc(store, store->node_count ? store->node_count : 1);
    for (U32 i = 0; i < store->node_count; i++) store->node_color[i] = (U8)GcColor::White;
    store->grey_count = 0;
    store->gc_phase = GcPhase::Mark;
    store->sweep_node = 0;
    store->sweep_record = 0;
    store->sweep_segment = 0;
    gc_push_roots(store);
}

static void gc_scan_black(Store* store, NodeId id) {
    U8* n = node_bytes(store, id);
    if (n[0] == 2) {
        for (U32 i = 0; i < n[1]; i++) shade_node(store, NodeId{get_u32(n + 16 + i * 12)});
    } else if (n[0] == 4) {
        for (U32 i = 0; i < n[1]; i++) shade_node(store, NodeId{get_u32(n + 16 + i * 16)});
    }
    store->node_color[id.v] = (U8)GcColor::Black;
}

static void node_free_push(Store* store, U32 id) {
    if (store->node_free_count == store->node_free_cap) {
        U32 cap = store->node_free_cap ? store->node_free_cap * 2 : 64;
        U32* next = (U32*)arena_alloc(store->arena, sizeof(U32) * cap, 4);
        if (store->node_free) memcpy(next, store->node_free, sizeof(U32) * store->node_free_count);
        store->node_free = next;
        store->node_free_cap = cap;
    }
    store->node_free[store->node_free_count++] = id;
}

static U32 gc_mark_budget(Store* store, U32 budget) {
    U32 done = 0;
    while (done < budget && store->grey_count > 0) {
        NodeId id{store->grey[--store->grey_count]};
        if (id.v >= store->node_count) continue;
        if (store->node_color[id.v] == (U8)GcColor::Black) continue;
        gc_scan_black(store, id);
        done++;
    }
    if (store->grey_count == 0) {
        store->gc_phase = GcPhase::SweepNodes;
        store->sweep_node = 0;
        store->node_free_count = 0;
    }
    return done;
}

static U32 gc_sweep_nodes_budget(Store* store, U32 budget) {
    U32 done = 0;
    while (done < budget && store->sweep_node < store->node_count) {
        U32 id = store->sweep_node++;
        if (store->node_color[id] == (U8)GcColor::White) {
            node_free_push(store, id);
        }
        done++;
    }
    if (store->sweep_node >= store->node_count) {
        store->gc_phase = GcPhase::SweepRecords;
        store->sweep_record = 0;
    }
    return done;
}

static U32 gc_sweep_records_budget(Store* store, U32 budget) {
    U32 done = 0;
    while (done < budget && store->sweep_record < store->record_count) {
        store->sweep_record++;
        done++;
    }
    if (store->sweep_record >= store->record_count) {
        store->sweep_segment = 0;
        while (store->sweep_segment < store->segment_count) {
            Segment* seg = &store->segments[store->sweep_segment];
            if (seg->live_records == 0 && !seg->free) {
                seg->free = 1;
                seg->used = 0;
                if (store->segment_free_count == store->segment_cap) {
                    U32 cap = store->segment_cap ? store->segment_cap * 2 : 8;
                    U32* next = (U32*)arena_alloc(store->arena, sizeof(U32) * cap, 4);
                    if (store->segment_free) memcpy(next, store->segment_free, sizeof(U32) * store->segment_free_count);
                    store->segment_free = next;
                }
                store->segment_free[store->segment_free_count++] = store->sweep_segment;
            }
            store->sweep_segment++;
        }
        refresh_mutable_nodes(store);
        store->gc_phase = GcPhase::Idle;
    }
    return done;
}

void store_gc_begin(ArcState* state) { gc_begin(S(state)); }

U32 store_gc_step(ArcState* state, U32 budget) {
    Store* store = S(state);
    if (budget == 0) budget = 1;
    if (store->gc_phase == GcPhase::Idle) return 0;
    if (store->gc_phase == GcPhase::Mark) return gc_mark_budget(store, budget);
    if (store->gc_phase == GcPhase::SweepNodes) return gc_sweep_nodes_budget(store, budget);
    return gc_sweep_records_budget(store, budget);
}

bool store_gc_pending(ArcState* state) { return S(state)->gc_phase != GcPhase::Idle; }

void store_collect(ArcState* state, TextDocId id, Version version) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc || doc->ver_count == 0) return;
    DocVer* cur = current(doc);
    Version current_ver = cur->version;
    I32 limit = version.v;
    if (limit >= current_ver.v) limit = current_ver.v - 1;
    Root* r = doc_head(doc);
    while (r && r != doc_tail(doc)) {
        Root* next = r->next == &doc->sentinel ? nullptr : r->next;
        if (r->ver.live && r->ver.version.v <= limit) {
            r->ver.live = 0;
            if (r->ver.form == DocForm::Tree) release_tree_records(store, r->ver.piece_root);
            if (r->ver.form == DocForm::Page) release_page(store, r->ver.page);
            r->prev->next = r->next;
            r->next->prev = r->prev;
            doc->ver_count--;
            free_root(store, r);
        }
        r = next;
    }
    for (U32 i = 0; i < store->record_count; i++) store->records[i].refs = 0;
    U8* seen = (U8*)arena_alloc(temp_arena(store), store->node_count + 1, 1);
    memset(seen, 0, store->node_count + 1);
    for (U32 d = 0; d < store->doc_count; d++) {
        Doc* live_doc = &store->docs[d];
        for (Root* live = doc_head(live_doc); live; live = live->next == &live_doc->sentinel ? nullptr : live->next) {
            if (!live->ver.live) continue;
            if (live->ver.form == DocForm::Tree) retain_tree_records_unique(store, live->ver.piece_root, seen);
            if (live->ver.form == DocForm::Page) retain_page(store, live->ver.page);
        }
    }
    for (U32 s = 0; s < store->segment_count; s++) {
        store->segments[s].live_records = 0;
        store->segments[s].free = 0;
    }
    store->segment_free_count = 0;
    store->record_free_count = 0;
    for (U32 i = 0; i < store->record_count; i++) {
        Record* rec = &store->records[i];
        if (rec->refs == 0) {
            if (store->record_free_count == store->record_free_cap) {
                U32 cap = store->record_free_cap ? store->record_free_cap * 2 : 64;
                U32* next = (U32*)arena_alloc(store->arena, sizeof(U32) * cap, 4);
                if (store->record_free) memcpy(next, store->record_free, sizeof(U32) * store->record_free_count);
                store->record_free = next;
                store->record_free_cap = cap;
            }
            store->record_free[store->record_free_count++] = i;
            continue;
        }
        if (rec->segment.v >= store->segment_count) continue;
        store->segments[rec->segment.v].live_records++;
    }
    gc_begin(store);
    while (store->gc_phase != GcPhase::Idle) store_gc_step(state, 64);
}

bool store_current_nodes_mutable(ArcState* state, TextDocId id) {
    Store* store = S(state);
    Doc* doc = find_doc(store, id);
    if (!doc_current_is_last(doc)) return false;
    refresh_mutable_nodes(store);
    DocVer* cur = current(doc);
    if (!cur || cur->form != DocForm::Tree) return doc_current_is_last(doc);
    return store->node_mutable[cur->piece_root.v] && store->node_mutable[cur->line_root.v];
}

void store_collect_all(ArcState* state, TextDocId id) {
    Doc* doc = find_doc(S(state), id);
    if (!doc || doc->ver_count == 0) return;
    store_collect(state, id, current(doc)->version);
}

}
