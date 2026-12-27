#include "piecetable3/segment_pool.hpp"
#include "piecetable3/text_document_system.hpp"
#include "piecetable3/text_node_hdl_pool.hpp"
#include "text_doc_store.hpp"
#include "text_document_system_store.hpp"
#include "text_rec_store.hpp"

#include "ecs/arena.hpp"

namespace piecetable3 {

#if defined(TEXTDOC_DEBUG_SLOW)
extern U32 piecetable3_test_fail_recs_create;
extern U32 piecetable3_test_fail_table_init;
#endif


bool text_document_system_init(TextDocumentSystem* sys) {
    if (sys == nullptr) return false;
    sys->gc_phase = 0;
    sys->grey_head = 0;
    sys->root_doc = 0;
    sys->root_walk = 0;
    sys->root_left = 0;
    sys->sweep_seg = 0;
    sys->sweep_off = 0;
    sys->compact_seg = 0;
    sys->compact_off = 0;
    sys->write_version = 0;
    sys->ready = 0;
    return true;
}

bool text_system_init_store(ArcState* state, U64 size, U64 extent) {
    if (state == nullptr || state->text.ready != 0) return false;
    if (!text_store_probe_alloc(size) || pe::ecs_arena_create(&state->text.bytes, size) != pe::Status::Ok) return false;
    state->text.bytes.used = state->text.bytes.cap;
    state->text.size = state->text.bytes.cap;
    state->text.extent = extent;
    if (!text_store_commit_pages(state->text.bytes.ptr, 0, state->text.size)) {
        pe::ecs_arena_destroy(&state->text.bytes);
        return false;
    }
#if defined(TEXTDOC_DEBUG_SLOW)
    if (piecetable3_test_fail_recs_create != 0) pe::ecs_test_fail_map = 2;
#endif
    if (!text_store_probe_alloc(text_rec_default_extent()) || pe::ecs_arena_create(&state->text.recs, text_rec_default_extent()) != pe::Status::Ok) {
#if defined(TEXTDOC_DEBUG_SLOW)
        pe::ecs_test_fail_map = 0;
#endif
        pe::ecs_arena_destroy(&state->text.bytes);
        return false;
    }
    state->text.recs.used = state->text.recs.cap;
    if (!text_store_commit_pages(state->text.recs.ptr, 0, state->text.recs.cap)) {
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        return false;
    }
#if defined(TEXTDOC_DEBUG_SLOW)
    if (piecetable3_test_fail_table_init != 0) state->text.size = 0;
#endif
    if (!text_rec_table_init(&state->text.table, &state->text.recs, state->text.size)) {
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        return false;
    }
    if (!text_store_probe_alloc(text_doc_default_extent()) || pe::ecs_arena_create(&state->text.docs, text_doc_default_extent()) != pe::Status::Ok) {
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        return false;
    }
    state->text.docs.used = state->text.docs.cap;
    if (!text_store_commit_pages(state->text.docs.ptr, 0, state->text.docs.cap)) {
        pe::ecs_arena_destroy(&state->text.docs);
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        return false;
    }
    if (!text_doc_table_init(&state->text.doc_table, &state->text.docs)) {
        pe::ecs_arena_destroy(&state->text.docs);
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        return false;
    }
    if (!text_store_probe_alloc(text_doc_root_default_extent()) || pe::ecs_arena_create(&state->text.roots, text_doc_root_default_extent()) != pe::Status::Ok) {
        pe::ecs_arena_destroy(&state->text.docs);
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        return false;
    }
    state->text.roots.used = state->text.roots.cap;
    if (!text_store_commit_pages(state->text.roots.ptr, 0, state->text.roots.cap)) {
        pe::ecs_arena_destroy(&state->text.roots);
        pe::ecs_arena_destroy(&state->text.docs);
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        return false;
    }
    if (!text_doc_root_table_init(&state->text.root_table, &state->text.roots)) {
        pe::ecs_arena_destroy(&state->text.roots);
        pe::ecs_arena_destroy(&state->text.docs);
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        return false;
    }
    if (pe::ecs_arena_create(&state->text.scratch, 4096) != pe::Status::Ok) {
        pe::ecs_arena_destroy(&state->text.roots);
        pe::ecs_arena_destroy(&state->text.docs);
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        return false;
    }
    state->text.scratch.used = 0;
    text_document_system_init(&state->text);
    state->text.segs = segment_pool_create();
    state->text.hdls = text_node_hdl_pool_create();
    if (state->text.segs == nullptr || state->text.hdls == nullptr) {
        text_node_hdl_pool_destroy(state->text.hdls);
        segment_pool_destroy(state->text.segs);
        pe::ecs_arena_destroy(&state->text.scratch);
        pe::ecs_arena_destroy(&state->text.roots);
        pe::ecs_arena_destroy(&state->text.docs);
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        state->text.segs = nullptr;
        state->text.hdls = nullptr;
        return false;
    }
    state->text.ready = 1;
    text_rec_debug_check(state, "after");
    text_doc_debug_check(state, "after");
    return true;
}

bool text_system_init(ArcState* state) {
    return text_system_init_store(state, pe::ecs_arena_min(), text_store_default_extent());
}

void text_system_fini(ArcState* state) {
    if (state == nullptr || state->text.ready == 0) return;
    text_rec_debug_check(state, "before");
    text_doc_debug_check(state, "before");
    text_node_hdl_pool_destroy(state->text.hdls);
    segment_pool_destroy(state->text.segs);
    pe::ecs_arena_destroy(&state->text.scratch);
    pe::ecs_arena_destroy(&state->text.roots);
    pe::ecs_arena_destroy(&state->text.docs);
    pe::ecs_arena_destroy(&state->text.recs);
    pe::ecs_arena_destroy(&state->text.bytes);
    state->text.segs = nullptr;
    state->text.hdls = nullptr;
    state->text.ready = 0;
}

}
