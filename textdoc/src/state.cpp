#include "textdoc/state.hpp"
#include "textdoc/store.hpp"

namespace textdoc {

struct ArcState {
    Arena* arena;
    Arena* scratch;
    Store* store;
};

ArcState* arc_state_create_cap(U64 cap) {
    Arena* arena = arena_create_cap(cap);
    Arena* scratch = arena_create_cap(cap);
    ArcState* state = (ArcState*)arena_alloc(arena, sizeof(ArcState), 16);
    state->arena = arena;
    state->scratch = scratch;
    state->store = store_create(state);
    return state;
}

ArcState* arc_state_create() {
    return arc_state_create_cap(64ull * 1024ull * 1024ull);
}

void arc_state_prefault(ArcState* state) {
    if (!state) return;
    arena_prefault(state->arena);
    arena_prefault(state->scratch);
}

void arc_state_destroy(ArcState* state) {
    if (!state) return;
    Arena* scratch = state->scratch;
    Arena* arena = state->arena;
    arena_destroy(scratch);
    arena_destroy(arena);
}

Arena* arc_state_arena(ArcState* state) { return state->arena; }
Arena* arc_state_scratch(ArcState* state) { return state->scratch; }
Store* arc_state_store(ArcState* state) { return state->store; }

void arc_state_reset_scratch(ArcState* state) {
    arena_reset(state->scratch);
}

}
