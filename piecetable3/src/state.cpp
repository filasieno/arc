#include "piecetable3/segment_pool.hpp"
#include "piecetable3/state.hpp"
#include "piecetable3/text_node_hdl_pool.hpp"
#include "text_doc_store.hpp"
#include "text_rec_store.hpp"

#include <sys/mman.h>

namespace piecetable3 {

#if defined(TEXTDOC_DEBUG_SLOW)
U32 piecetable3_test_fail_map = 0;
U32 piecetable3_test_fail_recs_create = 0;
U32 piecetable3_test_fail_table_init = 0;
U32 piecetable3_test_fail_cover_grow = 0;
U32 piecetable3_test_fail_commit = 0;
U32 piecetable3_test_fail_meminfo = 0;
U32 piecetable3_test_fail_grow_target = 0;
U32 piecetable3_test_fail_doc_init = 0;
U32 piecetable3_test_fail_root_init = 0;
U32 piecetable3_test_skip_doc_check = 0;
#endif

static ArcState* state_map() {
    void* ptr = MAP_FAILED;
#if defined(TEXTDOC_DEBUG_SLOW)
    if (piecetable3_test_fail_map == 0) ptr = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
#else
    ptr = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
#endif
    if (ptr == MAP_FAILED) return nullptr;
    return (ArcState*)ptr;
}

static void state_unmap(ArcState* state) {
    munmap(state, 4096);
}

static ArcState* state_create(U64 size, U64 extent) {
    ArcState* state = state_map();
    if (state == nullptr) return nullptr;
    if (!text_store_probe_alloc(size) || pe::ecs_arena_create(&state->text.bytes, size) != pe::Status::Ok) {
        state_unmap(state);
        return nullptr;
    }
    state->text.bytes.used = state->text.bytes.cap;
    state->text.size = state->text.bytes.cap;
    state->text.extent = extent;
    if (!text_store_commit_pages(state->text.bytes.ptr, 0, state->text.size)) {
        pe::ecs_arena_destroy(&state->text.bytes);
        state_unmap(state);
        return nullptr;
    }
#if defined(TEXTDOC_DEBUG_SLOW)
    if (piecetable3_test_fail_recs_create != 0) pe::ecs_test_fail_map = 2;
#endif
    if (!text_store_probe_alloc(text_rec_default_extent()) || pe::ecs_arena_create(&state->text.recs, text_rec_default_extent()) != pe::Status::Ok) {
#if defined(TEXTDOC_DEBUG_SLOW)
        pe::ecs_test_fail_map = 0;
#endif
        pe::ecs_arena_destroy(&state->text.bytes);
        state_unmap(state);
        return nullptr;
    }
    state->text.recs.used = state->text.recs.cap;
    if (!text_store_commit_pages(state->text.recs.ptr, 0, state->text.recs.cap)) {
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        state_unmap(state);
        return nullptr;
    }
#if defined(TEXTDOC_DEBUG_SLOW)
    if (piecetable3_test_fail_table_init != 0) state->text.size = 0;
#endif
    if (!text_rec_table_init(&state->text.table, &state->text.recs, state->text.size)) {
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        state_unmap(state);
        return nullptr;
    }
    if (!text_store_probe_alloc(text_doc_default_extent()) || pe::ecs_arena_create(&state->text.docs, text_doc_default_extent()) != pe::Status::Ok) {
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        state_unmap(state);
        return nullptr;
    }
    state->text.docs.used = state->text.docs.cap;
    if (!text_store_commit_pages(state->text.docs.ptr, 0, state->text.docs.cap)) {
        pe::ecs_arena_destroy(&state->text.docs);
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        state_unmap(state);
        return nullptr;
    }
    if (!text_doc_table_init(&state->text.doc_table, &state->text.docs)) {
        pe::ecs_arena_destroy(&state->text.docs);
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        state_unmap(state);
        return nullptr;
    }
    if (!text_store_probe_alloc(text_doc_root_default_extent()) || pe::ecs_arena_create(&state->text.roots, text_doc_root_default_extent()) != pe::Status::Ok) {
        pe::ecs_arena_destroy(&state->text.docs);
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        state_unmap(state);
        return nullptr;
    }
    state->text.roots.used = state->text.roots.cap;
    if (!text_store_commit_pages(state->text.roots.ptr, 0, state->text.roots.cap)) {
        pe::ecs_arena_destroy(&state->text.roots);
        pe::ecs_arena_destroy(&state->text.docs);
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        state_unmap(state);
        return nullptr;
    }
    if (!text_doc_root_table_init(&state->text.root_table, &state->text.roots)) {
        pe::ecs_arena_destroy(&state->text.roots);
        pe::ecs_arena_destroy(&state->text.docs);
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        state_unmap(state);
        return nullptr;
    }
    if (pe::ecs_arena_create(&state->text.scratch, 4096) != pe::Status::Ok) {
        pe::ecs_arena_destroy(&state->text.roots);
        pe::ecs_arena_destroy(&state->text.docs);
        pe::ecs_arena_destroy(&state->text.recs);
        pe::ecs_arena_destroy(&state->text.bytes);
        state_unmap(state);
        return nullptr;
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
        state_unmap(state);
        return nullptr;
    }
    text_rec_debug_check(state, "after");
    text_doc_debug_check(state, "after");
    return state;
}

ArcState* arc_state_create() {
    return state_create(pe::ecs_arena_min(), text_store_default_extent());
}

ArcState* arc_state_create_cap(U64 cap) {
    U64 rounded = 0;
    if (!text_store_round(cap, &rounded)) return nullptr;
    return state_create(rounded, rounded);
}

void arc_state_destroy(ArcState* state) {
    if (state == nullptr) return;
    text_rec_debug_check(state, "before");
    text_doc_debug_check(state, "before");
    text_node_hdl_pool_destroy(state->text.hdls);
    segment_pool_destroy(state->text.segs);
    pe::ecs_arena_destroy(&state->text.scratch);
    pe::ecs_arena_destroy(&state->text.roots);
    pe::ecs_arena_destroy(&state->text.docs);
    pe::ecs_arena_destroy(&state->text.recs);
    pe::ecs_arena_destroy(&state->text.bytes);
    state_unmap(state);
}

}
