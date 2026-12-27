#include "piecetable3/state.hpp"
#include "text_rec_store.hpp"

#include <sys/mman.h>

namespace piecetable3 {

static U64 store_round(U64 size) {
    if (size < pe::ecs_arena_min()) size = pe::ecs_arena_min();
    return pe::ecs_arena_align(size, pe::ecs_arena_min());
}

static ArcState* state_map() {
    void* ptr = mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (ptr == MAP_FAILED) return nullptr;
    return (ArcState*)ptr;
}

static void state_unmap(ArcState* state) {
    if (state == nullptr) return;
    munmap(state, 4096);
}

ArcState* arc_state_create() {
    return arc_state_create_cap(pe::ecs_arena_min());
}

ArcState* arc_state_create_cap(U64 cap) {
    ArcState* state = state_map();
    if (state == nullptr) return nullptr;
    U64 rounded = store_round(cap);
    if (pe::ecs_arena_create(&state->bytes, rounded) != pe::Status::Ok) {
        state_unmap(state);
        return nullptr;
    }
    state->bytes.used = state->bytes.cap;
    state->size = state->bytes.cap;
    if (pe::ecs_arena_create(&state->recs, sizeof(TextRec) * 8u) != pe::Status::Ok) {
        pe::ecs_arena_destroy(&state->bytes);
        state_unmap(state);
        return nullptr;
    }
    state->recs.used = state->recs.cap;
    if (!text_rec_table_init(&state->table, &state->recs, state->size)) {
        pe::ecs_arena_destroy(&state->recs);
        pe::ecs_arena_destroy(&state->bytes);
        state_unmap(state);
        return nullptr;
    }
    return state;
}

void arc_state_destroy(ArcState* state) {
    if (state == nullptr) return;
    pe::ecs_arena_destroy(&state->recs);
    pe::ecs_arena_destroy(&state->bytes);
    state_unmap(state);
}

}
