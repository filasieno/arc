#include "piecetable3/state.hpp"
#include "piecetable3/segment_pool.hpp"
#include "piecetable3/text_node_hdl_pool.hpp"
#include "text_doc_store.hpp"
#include "text_rec_store.hpp"
#include "text_rope_store.hpp"

#include "pe/mem.hpp"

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
    pe::mem_set(state, 0, sizeof(ArcState));
    if (!text_store_probe_alloc(size) || pe::ecs_arena_create(&state->sys.bytes, size) != pe::Status::Ok) {
        state_unmap(state);
        return nullptr;
    }
    state->sys.bytes.used = state->sys.bytes.cap;
    state->sys.size = state->sys.bytes.cap;
    state->sys.extent = extent;
    if (!text_store_commit_pages(state->sys.bytes.ptr, 0, state->sys.size)) {
        pe::ecs_arena_destroy(&state->sys.bytes);
        state_unmap(state);
        return nullptr;
    }
#if defined(TEXTDOC_DEBUG_SLOW)
    if (piecetable3_test_fail_recs_create != 0) pe::ecs_test_fail_map = 2;
#endif
    if (!text_store_probe_alloc(text_rec_default_extent()) || pe::ecs_arena_create(&state->sys.recs, text_rec_default_extent()) != pe::Status::Ok) {
#if defined(TEXTDOC_DEBUG_SLOW)
        pe::ecs_test_fail_map = 0;
#endif
        pe::ecs_arena_destroy(&state->sys.bytes);
        state_unmap(state);
        return nullptr;
    }
    state->sys.recs.used = state->sys.recs.cap;
    if (!text_store_commit_pages(state->sys.recs.ptr, 0, state->sys.recs.cap)) {
        pe::ecs_arena_destroy(&state->sys.recs);
        pe::ecs_arena_destroy(&state->sys.bytes);
        state_unmap(state);
        return nullptr;
    }
#if defined(TEXTDOC_DEBUG_SLOW)
    if (piecetable3_test_fail_table_init != 0) state->sys.size = 0;
#endif
    if (!text_rec_table_init(&state->sys.table, &state->sys.recs, state->sys.size)) {
        pe::ecs_arena_destroy(&state->sys.recs);
        pe::ecs_arena_destroy(&state->sys.bytes);
        state_unmap(state);
        return nullptr;
    }
    if (!text_store_probe_alloc(text_doc_default_extent()) || pe::ecs_arena_create(&state->sys.docs, text_doc_default_extent()) != pe::Status::Ok) {
        pe::ecs_arena_destroy(&state->sys.recs);
        pe::ecs_arena_destroy(&state->sys.bytes);
        state_unmap(state);
        return nullptr;
    }
    state->sys.docs.used = state->sys.docs.cap;
    if (!text_store_commit_pages(state->sys.docs.ptr, 0, state->sys.docs.cap)) {
        pe::ecs_arena_destroy(&state->sys.docs);
        pe::ecs_arena_destroy(&state->sys.recs);
        pe::ecs_arena_destroy(&state->sys.bytes);
        state_unmap(state);
        return nullptr;
    }
    if (!text_doc_table_init(&state->sys.doc_table, &state->sys.docs)) {
        pe::ecs_arena_destroy(&state->sys.docs);
        pe::ecs_arena_destroy(&state->sys.recs);
        pe::ecs_arena_destroy(&state->sys.bytes);
        state_unmap(state);
        return nullptr;
    }
    if (!text_store_probe_alloc(text_doc_root_default_extent()) || pe::ecs_arena_create(&state->sys.roots, text_doc_root_default_extent()) != pe::Status::Ok) {
        pe::ecs_arena_destroy(&state->sys.docs);
        pe::ecs_arena_destroy(&state->sys.recs);
        pe::ecs_arena_destroy(&state->sys.bytes);
        state_unmap(state);
        return nullptr;
    }
    state->sys.roots.used = state->sys.roots.cap;
    if (!text_store_commit_pages(state->sys.roots.ptr, 0, state->sys.roots.cap)) {
        pe::ecs_arena_destroy(&state->sys.roots);
        pe::ecs_arena_destroy(&state->sys.docs);
        pe::ecs_arena_destroy(&state->sys.recs);
        pe::ecs_arena_destroy(&state->sys.bytes);
        state_unmap(state);
        return nullptr;
    }
    if (!text_doc_root_table_init(&state->sys.root_table, &state->sys.roots)) {
        pe::ecs_arena_destroy(&state->sys.roots);
        pe::ecs_arena_destroy(&state->sys.docs);
        pe::ecs_arena_destroy(&state->sys.recs);
        pe::ecs_arena_destroy(&state->sys.bytes);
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

static void text_system_clear(TextSystem* sys) {
    pe::mem_set(sys, 0, sizeof(TextSystem));
}

bool text_system_init(TextSystem* sys) {
    if (sys == nullptr) return false;
    text_system_clear(sys);
    U64 size = pe::ecs_arena_min();
    if (!text_store_probe_alloc(size) || pe::ecs_arena_create(&sys->bytes, size) != pe::Status::Ok) {
        text_system_fini(sys);
        return false;
    }
    sys->bytes.used = sys->bytes.cap;
    sys->size = sys->bytes.cap;
    sys->extent = text_store_default_extent();
    if (!text_store_commit_pages(sys->bytes.ptr, 0, sys->size)) {
        text_system_fini(sys);
        return false;
    }
    if (!text_store_probe_alloc(text_rec_default_extent()) || pe::ecs_arena_create(&sys->recs, text_rec_default_extent()) != pe::Status::Ok) {
        text_system_fini(sys);
        return false;
    }
    sys->recs.used = sys->recs.cap;
    if (!text_store_commit_pages(sys->recs.ptr, 0, sys->recs.cap) || !text_rec_table_init(&sys->table, &sys->recs, sys->size)) {
        text_system_fini(sys);
        return false;
    }
    if (!text_store_probe_alloc(text_doc_default_extent()) || pe::ecs_arena_create(&sys->docs, text_doc_default_extent()) != pe::Status::Ok) {
        text_system_fini(sys);
        return false;
    }
    sys->docs.used = sys->docs.cap;
    if (!text_store_commit_pages(sys->docs.ptr, 0, sys->docs.cap) || !text_doc_table_init(&sys->doc_table, &sys->docs)) {
        text_system_fini(sys);
        return false;
    }
    if (!text_store_probe_alloc(text_doc_root_default_extent()) || pe::ecs_arena_create(&sys->roots, text_doc_root_default_extent()) != pe::Status::Ok) {
        text_system_fini(sys);
        return false;
    }
    sys->roots.used = sys->roots.cap;
    if (!text_store_commit_pages(sys->roots.ptr, 0, sys->roots.cap) || !text_doc_root_table_init(&sys->root_table, &sys->roots)) {
        text_system_fini(sys);
        return false;
    }
    if (!text_store_probe_alloc(text_rope_default_extent()) || pe::ecs_arena_create(&sys->ropes, text_rope_default_extent()) != pe::Status::Ok) {
        text_system_fini(sys);
        return false;
    }
    sys->ropes.used = sys->ropes.cap;
    if (!text_store_commit_pages(sys->ropes.ptr, 0, sys->ropes.cap) || !text_rope_table_init(&sys->rope_table, &sys->ropes)) {
        text_system_fini(sys);
        return false;
    }
    if (!text_store_probe_alloc(text_rope_ver_default_extent()) || pe::ecs_arena_create(&sys->rope_vers, text_rope_ver_default_extent()) != pe::Status::Ok) {
        text_system_fini(sys);
        return false;
    }
    sys->rope_vers.used = sys->rope_vers.cap;
    if (!text_store_commit_pages(sys->rope_vers.ptr, 0, sys->rope_vers.cap) || !text_rope_ver_table_init(&sys->rope_ver_table, &sys->rope_vers)) {
        text_system_fini(sys);
        return false;
    }
    sys->segs = segment_pool_create();
    sys->hdls = text_node_hdl_pool_create();
    if (sys->segs == nullptr || sys->hdls == nullptr) {
        text_system_fini(sys);
        return false;
    }
    return true;
}

void text_system_fini(TextSystem* sys) {
    if (sys == nullptr) return;
    text_node_hdl_pool_destroy(sys->hdls);
    segment_pool_destroy(sys->segs);
    sys->hdls = nullptr;
    sys->segs = nullptr;
    if (sys->rope_vers.ptr != nullptr) pe::ecs_arena_destroy(&sys->rope_vers);
    if (sys->ropes.ptr != nullptr) pe::ecs_arena_destroy(&sys->ropes);
    if (sys->roots.ptr != nullptr) pe::ecs_arena_destroy(&sys->roots);
    if (sys->docs.ptr != nullptr) pe::ecs_arena_destroy(&sys->docs);
    if (sys->recs.ptr != nullptr) pe::ecs_arena_destroy(&sys->recs);
    if (sys->bytes.ptr != nullptr) pe::ecs_arena_destroy(&sys->bytes);
    text_system_clear(sys);
}

void arc_state_destroy(ArcState* state) {
    if (state == nullptr) return;
    text_rec_debug_check(state, "before");
    text_doc_debug_check(state, "before");
    pe::ecs_arena_destroy(&state->sys.roots);
    pe::ecs_arena_destroy(&state->sys.docs);
    pe::ecs_arena_destroy(&state->sys.recs);
    pe::ecs_arena_destroy(&state->sys.bytes);
    state_unmap(state);
}

}
