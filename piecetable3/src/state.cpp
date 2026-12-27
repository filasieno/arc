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
    if (!text_store_probe_alloc(size) || pe::ecs_arena_create(&state->bytes, size) != pe::Status::Ok) {
        state_unmap(state);
        return nullptr;
    }
    state->bytes.used = state->bytes.cap;
    state->size = state->bytes.cap;
    state->extent = extent;
    if (!text_store_commit_pages(state->bytes.ptr, 0, state->size)) {
        pe::ecs_arena_destroy(&state->bytes);
        state_unmap(state);
        return nullptr;
    }
#if defined(TEXTDOC_DEBUG_SLOW)
    if (piecetable3_test_fail_recs_create != 0) pe::ecs_test_fail_map = 2;
#endif
    if (!text_store_probe_alloc(text_rec_default_extent()) || pe::ecs_arena_create(&state->recs, text_rec_default_extent()) != pe::Status::Ok) {
#if defined(TEXTDOC_DEBUG_SLOW)
        pe::ecs_test_fail_map = 0;
#endif
        pe::ecs_arena_destroy(&state->bytes);
        state_unmap(state);
        return nullptr;
    }
    state->recs.used = state->recs.cap;
    if (!text_store_commit_pages(state->recs.ptr, 0, state->recs.cap)) {
        pe::ecs_arena_destroy(&state->recs);
        pe::ecs_arena_destroy(&state->bytes);
        state_unmap(state);
        return nullptr;
    }
#if defined(TEXTDOC_DEBUG_SLOW)
    if (piecetable3_test_fail_table_init != 0) state->size = 0;
#endif
    if (!text_rec_table_init(&state->table, &state->recs, state->size)) {
        pe::ecs_arena_destroy(&state->recs);
        pe::ecs_arena_destroy(&state->bytes);
        state_unmap(state);
        return nullptr;
    }
    if (!text_store_probe_alloc(text_doc_default_extent()) || pe::ecs_arena_create(&state->docs, text_doc_default_extent()) != pe::Status::Ok) {
        pe::ecs_arena_destroy(&state->recs);
        pe::ecs_arena_destroy(&state->bytes);
        state_unmap(state);
        return nullptr;
    }
    state->docs.used = state->docs.cap;
    if (!text_store_commit_pages(state->docs.ptr, 0, state->docs.cap)) {
        pe::ecs_arena_destroy(&state->docs);
        pe::ecs_arena_destroy(&state->recs);
        pe::ecs_arena_destroy(&state->bytes);
        state_unmap(state);
        return nullptr;
    }
    if (!text_doc_table_init(&state->doc_table, &state->docs)) {
        pe::ecs_arena_destroy(&state->docs);
        pe::ecs_arena_destroy(&state->recs);
        pe::ecs_arena_destroy(&state->bytes);
        state_unmap(state);
        return nullptr;
    }
    if (!text_store_probe_alloc(text_doc_root_default_extent()) || pe::ecs_arena_create(&state->roots, text_doc_root_default_extent()) != pe::Status::Ok) {
        pe::ecs_arena_destroy(&state->docs);
        pe::ecs_arena_destroy(&state->recs);
        pe::ecs_arena_destroy(&state->bytes);
        state_unmap(state);
        return nullptr;
    }
    state->roots.used = state->roots.cap;
    if (!text_store_commit_pages(state->roots.ptr, 0, state->roots.cap)) {
        pe::ecs_arena_destroy(&state->roots);
        pe::ecs_arena_destroy(&state->docs);
        pe::ecs_arena_destroy(&state->recs);
        pe::ecs_arena_destroy(&state->bytes);
        state_unmap(state);
        return nullptr;
    }
    if (!text_doc_root_table_init(&state->root_table, &state->roots)) {
        pe::ecs_arena_destroy(&state->roots);
        pe::ecs_arena_destroy(&state->docs);
        pe::ecs_arena_destroy(&state->recs);
        pe::ecs_arena_destroy(&state->bytes);
        state_unmap(state);
        return nullptr;
    }
    if (pe::ecs_arena_create(&state->scratch, 4096) != pe::Status::Ok) {
        pe::ecs_arena_destroy(&state->roots);
        pe::ecs_arena_destroy(&state->docs);
        pe::ecs_arena_destroy(&state->recs);
        pe::ecs_arena_destroy(&state->bytes);
        state_unmap(state);
        return nullptr;
    }
    state->scratch.used = 0;
    state->segs = segment_pool_create();
    state->hdls = text_node_hdl_pool_create();
    if (state->segs == nullptr || state->hdls == nullptr) {
        text_node_hdl_pool_destroy(state->hdls);
        segment_pool_destroy(state->segs);
        pe::ecs_arena_destroy(&state->scratch);
        pe::ecs_arena_destroy(&state->roots);
        pe::ecs_arena_destroy(&state->docs);
        pe::ecs_arena_destroy(&state->recs);
        pe::ecs_arena_destroy(&state->bytes);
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
    text_node_hdl_pool_destroy(state->hdls);
    segment_pool_destroy(state->segs);
    pe::ecs_arena_destroy(&state->scratch);
    pe::ecs_arena_destroy(&state->roots);
    pe::ecs_arena_destroy(&state->docs);
    pe::ecs_arena_destroy(&state->recs);
    pe::ecs_arena_destroy(&state->bytes);
    state_unmap(state);
}

}
